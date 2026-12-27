#include "camera.h"
#include "gltf.h"
#include "software_renderer.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#define ASSETS_DIR  "assets"
#define UPLOAD_DIR  "/tmp/gltf_uploads"
#define MAX_UPLOAD  (48 * 1024 * 1024)
#define MAX_HDR     16384

static volatile sig_atomic_t g_running = 1;

static void on_signal(int sig) {
    (void)sig;
    g_running = 0;
}

static const char *ALLOWED_SOURCES[] = {
    "src/main.c",
    "src/renderer_gl.h",
    "src/renderer_gl.c",
    "src/gl_loader.h",
    "src/gl_loader.c",
    "src/hud_gl.h",
    "src/hud_gl.c",
    "src/gltf.h",
    "src/gltf.c",
    "src/json.h",
    "src/json.c",
    "src/base64.h",
    "src/base64.c",
    "src/math3d.h",
    "src/math3d.c",
    "src/camera.h",
    "src/camera.c",
    "src/software_renderer.h",
    "src/software_renderer.c",
    "src/stb_image_impl.c",
    "src/preview_server.c",
    "src/gen_samples.c",
    "src/test_gltf.c",
    "Makefile",
    "CMakeLists.txt",
    ".github/workflows/windows-build.yml",
    NULL
};

typedef struct {
    char name[512];
    GltfScene scene;
    int valid;
} SceneCache;

static SceneCache g_cache;

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf *s) { s->data = NULL; s->len = 0; s->cap = 0; }
static void sb_free(StrBuf *s) { free(s->data); s->data = NULL; s->len = 0; s->cap = 0; }

static void sb_append(StrBuf *s, const char *str, size_t n) {
    if (s->len + n + 1 > s->cap) {
        size_t ncap = s->cap ? s->cap * 2 : 1024;
        while (ncap < s->len + n + 1) ncap *= 2;
        char *tmp = (char *)realloc(s->data, ncap);
        if (!tmp) return;
        s->data = tmp;
        s->cap = ncap;
    }
    memcpy(s->data + s->len, str, n);
    s->len += n;
    s->data[s->len] = '\0';
}

static void sb_puts(StrBuf *s, const char *str) { sb_append(s, str, strlen(str)); }

static void sb_json_str(StrBuf *s, const char *str) {
    sb_append(s, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)str; p && *p; ++p) {
        if (*p == '"') sb_puts(s, "\\\"");
        else if (*p == '\\') sb_puts(s, "\\\\");
        else if (*p == '\n') sb_puts(s, "\\n");
        else if (*p == '\r') sb_puts(s, "\\r");
        else if (*p == '\t') sb_puts(s, "\\t");
        else if (*p >= 0x20) sb_append(s, (const char *)p, 1);
    }
    sb_append(s, "\"", 1);
}

static int send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static void send_http(int fd, int code, const char *status, const char *ctype, const void *body, size_t body_len) {
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n",
        code, status, ctype, body_len);
    if (hlen > 0) {
        send_all(fd, hdr, (size_t)hlen);
        if (body && body_len > 0) send_all(fd, body, body_len);
    }
}

static void send_text(int fd, int code, const char *status, const char *msg) {
    send_http(fd, code, status, "text/plain; charset=utf-8", msg, strlen(msg));
}

static void url_decode(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; ++i) {
        if (src[i] == '%' && isxdigit((unsigned char)src[i + 1]) && isxdigit((unsigned char)src[i + 2])) {
            char hex[3] = {src[i + 1], src[i + 2], '\0'};
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else if (src[i] == '+') {
            dst[j++] = ' ';
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static int query_param(const char *query, const char *key, char *out, size_t cap) {
    if (!query || !key || !out || cap == 0) return -1;
    out[0] = '\0';
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
        if (seg_len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
            char enc[1024];
            size_t vlen = seg_len - klen - 1;
            if (vlen >= sizeof(enc)) vlen = sizeof(enc) - 1;
            memcpy(enc, p + klen + 1, vlen);
            enc[vlen] = '\0';
            url_decode(enc, out, cap);
            return 0;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return -1;
}

static int is_gltf_ext(const char *name) {
    size_t n = strlen(name);
    if (n >= 4 && strcasecmp(name + n - 4, ".glb") == 0) return 1;
    if (n >= 5 && strcasecmp(name + n - 5, ".gltf") == 0) return 1;
    return 0;
}

static int is_allowed_asset_ext(const char *name) {
    size_t n = strlen(name);
    if (is_gltf_ext(name)) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".bin") == 0) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".png") == 0) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".jpg") == 0) return 1;
    if (n >= 5 && strcasecmp(name + n - 5, ".jpeg") == 0) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".bmp") == 0) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".tga") == 0) return 1;
    return 0;
}

static void sanitize_token(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; ++i) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '_' || c == '-' || c == '.') out[j++] = (char)c;
        else if (c == ' ') out[j++] = '_';
    }
    out[j] = '\0';
}

/* Sanitizes a relative path like "textures/albedo.png" while forbidding traversal */
static int sanitize_relpath(const char *in, char *out, size_t cap) {
    if (!in || !in[0]) return -1;
    char tmp[512];
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < sizeof(tmp); ++i) {
        unsigned char c = (unsigned char)in[i];
        if (c == '\\') tmp[j++] = '/';
        else if (isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/') tmp[j++] = (char)c;
        else if (c == ' ') tmp[j++] = '_';
    }
    tmp[j] = '\0';

    /* Strip leading slashes */
    const char *p = tmp;
    while (*p == '/') p++;
    if (!*p) return -1;

    /* Reject ".." segments */
    const char *seg = p;
    while (*seg) {
        const char *slash = strchr(seg, '/');
        size_t slen = slash ? (size_t)(slash - seg) : strlen(seg);
        if (slen == 2 && seg[0] == '.' && seg[1] == '.') return -1;
        if (!slash) break;
        seg = slash + 1;
    }
    snprintf(out, cap, "%s", p);
    return 0;
}

static void mkdir_p(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    for (size_t i = 1; i < len; ++i) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void ensure_parent_dirs(const char *filepath) {
    char dir[512];
    snprintf(dir, sizeof(dir), "%s", filepath);
    char *slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = '\0';
        mkdir_p(dir);
    }
}

static int resolve_model_path(const char *name, char *out_path, size_t cap) {
    if (!name || !name[0] || strstr(name, "..") || name[0] == '/' || strchr(name, '\\')) return -1;
    if (!is_gltf_ext(name)) return -1;
    struct stat st;
    if (!strchr(name, '/')) {
        snprintf(out_path, cap, "%s/%s", ASSETS_DIR, name);
        if (stat(out_path, &st) == 0 && S_ISREG(st.st_mode)) return 0;
    }
    snprintf(out_path, cap, "%s/%s", UPLOAD_DIR, name);
    if (stat(out_path, &st) == 0 && S_ISREG(st.st_mode)) return 0;
    return -1;
}

static const GltfScene *get_cached_scene(const char *name, int force_reload, char *err, size_t err_cap) {
    if (!force_reload && g_cache.valid && strcmp(g_cache.name, name) == 0) {
        return &g_cache.scene;
    }
    char path[512];
    if (resolve_model_path(name, path, sizeof(path)) != 0) {
        snprintf(err, err_cap, "model not found");
        return NULL;
    }
    GltfScene next;
    if (gltf_load_file(path, &next, err, err_cap) != 0) {
        return NULL;
    }
    if (g_cache.valid) gltf_free(&g_cache.scene);
    g_cache.scene = next;
    snprintf(g_cache.name, sizeof(g_cache.name), "%s", name);
    g_cache.valid = 1;
    return &g_cache.scene;
}

static void append_dir_models(StrBuf *sb, const char *dir, const char *prefix, int depth, int *first) {
    if (depth > 2) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char fp[512], logical[512];
        snprintf(fp, sizeof(fp), "%s/%s", dir, ent->d_name);
        if (prefix[0]) snprintf(logical, sizeof(logical), "%s/%s", prefix, ent->d_name);
        else snprintf(logical, sizeof(logical), "%s", ent->d_name);
        struct stat st;
        if (stat(fp, &st) != 0) continue;
        if (S_ISDIR(st.st_mode) && depth < 2) {
            append_dir_models(sb, fp, logical, depth + 1, first);
            continue;
        }
        if (!S_ISREG(st.st_mode) || !is_gltf_ext(ent->d_name)) continue;
        if (!*first) sb_puts(sb, ",");
        *first = 0;
        sb_puts(sb, "{\"name\":");
        sb_json_str(sb, logical);
        char num[64];
        snprintf(num, sizeof(num), ",\"size\":%lld}", (long long)st.st_size);
        sb_puts(sb, num);
    }
    closedir(d);
}

static void handle_models(int fd) {
    StrBuf sb; sb_init(&sb);
    sb_puts(&sb, "[");
    int first = 1;
    append_dir_models(&sb, ASSETS_DIR, "", 2, &first);
    append_dir_models(&sb, UPLOAD_DIR, "", 0, &first);
    sb_puts(&sb, "]");
    send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
    sb_free(&sb);
}

static void emit_node_json(StrBuf *sb, const GltfScene *sc, int idx, int depth, uint8_t *visited, int *first) {
    if (depth > 32 || idx < 0 || (size_t)idx >= sc->node_count || visited[idx]) return;
    visited[idx] = 1;
    const GltfNode *n = &sc->nodes[idx];
    if (!*first) sb_puts(sb, ",");
    *first = 0;
    sb_puts(sb, "{\"name\":");
    sb_json_str(sb, n->name);
    char tail[64];
    snprintf(tail, sizeof(tail), ",\"mesh\":%d,\"depth\":%d}", n->mesh_index, depth);
    sb_puts(sb, tail);
    for (size_t i = 0; i < n->child_count; ++i) {
        emit_node_json(sb, sc, n->children[i], depth + 1, visited, first);
    }
}

static void handle_info_or_validate(int fd, const char *query, int force_reload) {
    char name[512];
    if (query_param(query, "model", name, sizeof(name)) != 0) {
        send_text(fd, 400, "Bad Request", "missing model parameter");
        return;
    }
    char err[384];
    const GltfScene *sc = get_cached_scene(name, force_reload, err, sizeof(err));
    if (!sc) {
        StrBuf sb; sb_init(&sb);
        sb_puts(&sb, "{\"status\":\"error\",\"message\":");
        sb_json_str(&sb, err);
        sb_puts(&sb, "}");
        send_http(fd, 400, "Bad Request", "application/json", sb.data, sb.len);
        sb_free(&sb);
        return;
    }

    StrBuf sb; sb_init(&sb);
    sb_puts(&sb, "{\"status\":\"ok\",\"name\":");
    sb_json_str(&sb, name);
    sb_puts(&sb, ",\"format\":");
    sb_json_str(&sb, sc->format);
    sb_puts(&sb, ",\"version\":");
    sb_json_str(&sb, sc->version);
    sb_puts(&sb, ",\"generator\":");
    sb_json_str(&sb, sc->generator);

    char stats[320];
    snprintf(stats, sizeof(stats),
             ",\"meshCount\":%zu,\"primitiveCount\":%zu,\"vertices\":%zu,\"triangles\":%zu,"
             "\"radius\":%.4f,\"center\":[%.4f,%.4f,%.4f]",
             sc->mesh_count, sc->total_primitives, sc->total_vertices, sc->total_triangles,
             sc->radius, sc->center.x, sc->center.y, sc->center.z);
    sb_puts(&sb, stats);

    sb_puts(&sb, ",\"textures\":[");
    for (size_t i = 0; i < sc->texture_count; ++i) {
        const GltfTexture *t = &sc->textures[i];
        if (i) sb_puts(&sb, ",");
        sb_puts(&sb, "{\"index\":");
        char tb[256];
        snprintf(tb, sizeof(tb), "%zu,\"name\":", i);
        sb_puts(&sb, tb);
        sb_json_str(&sb, t->name);
        sb_puts(&sb, ",\"mime\":");
        sb_json_str(&sb, t->mime_type[0] ? t->mime_type : "image/unknown");
        snprintf(tb, sizeof(tb), ",\"width\":%d,\"height\":%d,\"embedded\":%d,\"loaded\":%d}",
                 t->width, t->height, t->is_embedded, t->rgba ? 1 : 0);
        sb_puts(&sb, tb);
    }
    sb_puts(&sb, "],\"materials\":[");
    for (size_t i = 0; i < sc->material_count; ++i) {
        const GltfMaterial *m = &sc->materials[i];
        if (i) sb_puts(&sb, ",");
        sb_puts(&sb, "{\"name\":");
        sb_json_str(&sb, m->name);
        char mb[192];
        snprintf(mb, sizeof(mb),
                 ",\"color\":[%.3f,%.3f,%.3f,%.3f],\"metallic\":%.3f,\"roughness\":%.3f,\"baseColorTexture\":%d}",
                 m->base_color[0], m->base_color[1], m->base_color[2], m->base_color[3],
                 m->metallic, m->roughness, m->base_color_texture);
        sb_puts(&sb, mb);
    }
    sb_puts(&sb, "],\"nodes\":[");
    int first = 1;
    uint8_t *visited = sc->node_count ? (uint8_t *)calloc(sc->node_count, 1) : NULL;
    if (visited) {
        for (size_t i = 0; i < sc->node_count; ++i) {
            if (sc->nodes[i].parent_index == -1) emit_node_json(&sb, sc, (int)i, 0, visited, &first);
        }
        for (size_t i = 0; i < sc->node_count; ++i) {
            if (!visited[i]) emit_node_json(&sb, sc, (int)i, 0, visited, &first);
        }
        free(visited);
    }
    sb_puts(&sb, "]}");

    send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
    sb_free(&sb);
}

static void handle_texture(int fd, const char *query) {
    char name[512], idx_s[32];
    if (query_param(query, "model", name, sizeof(name)) != 0 ||
        query_param(query, "index", idx_s, sizeof(idx_s)) != 0) {
        send_text(fd, 400, "Bad Request", "missing model or index");
        return;
    }
    char err[256];
    const GltfScene *sc = get_cached_scene(name, 0, err, sizeof(err));
    if (!sc) {
        send_text(fd, 404, "Not Found", err);
        return;
    }
    int tidx = atoi(idx_s);
    if (tidx < 0 || (size_t)tidx >= sc->texture_count || !sc->textures[tidx].rgba) {
        send_text(fd, 404, "Not Found", "texture not found");
        return;
    }
    const GltfTexture *t = &sc->textures[tidx];
    uint8_t *bmp = NULL;
    size_t bmp_sz = 0;
    if (sw_encode_rgba_bmp(t->rgba, t->width, t->height, &bmp, &bmp_sz) != 0) {
        send_text(fd, 500, "Internal Server Error", "failed to encode texture BMP");
        return;
    }
    send_http(fd, 200, "OK", "image/bmp", bmp, bmp_sz);
    free(bmp);
}

static void handle_render(int fd, const char *query) {
    char name[512], tmp[64];
    if (query_param(query, "model", name, sizeof(name)) != 0) {
        send_text(fd, 400, "Bad Request", "missing model parameter");
        return;
    }
    char err[256];
    const GltfScene *sc = get_cached_scene(name, 0, err, sizeof(err));
    if (!sc) {
        send_text(fd, 404, "Not Found", err);
        return;
    }

    float yaw_deg = 35.0f, pitch_deg = 22.0f, zoom = 2.7f;
    int width = 720, height = 480, show_grid = 1;
    SwRenderMode mode = SW_MODE_PBR;
    ModelTransform xf = model_transform_identity();
    GizmoMode gizmo = GIZMO_NONE;
    GizmoAxis axis = GIZMO_AXIS_NONE;

    if (query_param(query, "yaw", tmp, sizeof(tmp)) == 0) yaw_deg = (float)atof(tmp);
    if (query_param(query, "pitch", tmp, sizeof(tmp)) == 0) pitch_deg = (float)atof(tmp);
    if (query_param(query, "zoom", tmp, sizeof(tmp)) == 0) zoom = (float)atof(tmp);
    if (query_param(query, "w", tmp, sizeof(tmp)) == 0) width = atoi(tmp);
    if (query_param(query, "h", tmp, sizeof(tmp)) == 0) height = atoi(tmp);
    if (query_param(query, "grid", tmp, sizeof(tmp)) == 0) show_grid = atoi(tmp) ? 1 : 0;

    if (query_param(query, "tx", tmp, sizeof(tmp)) == 0) xf.position.x = (float)atof(tmp);
    if (query_param(query, "ty", tmp, sizeof(tmp)) == 0) xf.position.y = (float)atof(tmp);
    if (query_param(query, "tz", tmp, sizeof(tmp)) == 0) xf.position.z = (float)atof(tmp);
    if (query_param(query, "rx", tmp, sizeof(tmp)) == 0) xf.rotation.x = (float)atof(tmp);
    if (query_param(query, "ry", tmp, sizeof(tmp)) == 0) xf.rotation.y = (float)atof(tmp);
    if (query_param(query, "rz", tmp, sizeof(tmp)) == 0) xf.rotation.z = (float)atof(tmp);
    if (query_param(query, "sx", tmp, sizeof(tmp)) == 0) xf.scale.x = (float)atof(tmp);
    if (query_param(query, "sy", tmp, sizeof(tmp)) == 0) xf.scale.y = (float)atof(tmp);
    if (query_param(query, "sz", tmp, sizeof(tmp)) == 0) xf.scale.z = (float)atof(tmp);

    if (query_param(query, "gizmo", tmp, sizeof(tmp)) == 0) {
        if (strcmp(tmp, "move") == 0) gizmo = GIZMO_MOVE;
        else if (strcmp(tmp, "rotate") == 0) gizmo = GIZMO_ROTATE;
        else if (strcmp(tmp, "scale") == 0) gizmo = GIZMO_SCALE;
    }
    if (query_param(query, "axis", tmp, sizeof(tmp)) == 0) {
        if (strcmp(tmp, "x") == 0) axis = GIZMO_AXIS_X;
        else if (strcmp(tmp, "y") == 0) axis = GIZMO_AXIS_Y;
        else if (strcmp(tmp, "z") == 0) axis = GIZMO_AXIS_Z;
        else if (strcmp(tmp, "all") == 0) axis = GIZMO_AXIS_ALL;
    }
    if (query_param(query, "mode", tmp, sizeof(tmp)) == 0) {
        if (strcmp(tmp, "wireframe") == 0) mode = SW_MODE_WIREFRAME;
        else if (strcmp(tmp, "normals") == 0) mode = SW_MODE_NORMALS;
        else if (strcmp(tmp, "flat") == 0) mode = SW_MODE_FLAT;
    }

    OrbitCamera cam;
    camera_fit_bounds(&cam, sc->center, sc->radius);
    cam.yaw = yaw_deg * (float)(M_PI / 180.0);
    cam.pitch = clampf(pitch_deg, -80.0f, 80.0f) * (float)(M_PI / 180.0);
    cam.distance = sc->radius * clampf(zoom, 0.9f, 7.0f);

    uint8_t *bmp = NULL;
    size_t bmp_sz = 0;
    if (sw_render_scene_bmp(sc, &cam, width, height, mode, show_grid, xf, gizmo, axis, &bmp, &bmp_sz) != 0) {
        send_text(fd, 500, "Internal Server Error", "software rasterizer failed");
        return;
    }
    send_http(fd, 200, "OK", "image/bmp", bmp, bmp_sz);
    free(bmp);
}

static void handle_sources(int fd) {
    StrBuf sb; sb_init(&sb);
    sb_puts(&sb, "[");
    for (int i = 0; ALLOWED_SOURCES[i]; ++i) {
        if (i) sb_puts(&sb, ",");
        sb_json_str(&sb, ALLOWED_SOURCES[i]);
    }
    sb_puts(&sb, "]");
    send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
    sb_free(&sb);
}

static void serve_disk_file(int fd, const char *path, const char *ctype) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        send_text(fd, 404, "Not Found", "file not found");
        return;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0) { fclose(fp); send_text(fd, 500, "Internal Server Error", "stat failed"); return; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); send_text(fd, 500, "Internal Server Error", "oom"); return; }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    send_http(fd, 200, "OK", ctype, buf, got);
    free(buf);
}

static void handle_source(int fd, const char *query) {
    char file[256];
    if (query_param(query, "file", file, sizeof(file)) != 0) {
        send_text(fd, 400, "Bad Request", "missing file parameter");
        return;
    }
    for (int i = 0; ALLOWED_SOURCES[i]; ++i) {
        if (strcmp(ALLOWED_SOURCES[i], file) == 0) {
            serve_disk_file(fd, file, "text/plain; charset=utf-8");
            return;
        }
    }
    send_text(fd, 403, "Forbidden", "file not in allow list");
}

static void handle_upload(int fd, const char *query, const uint8_t *body, size_t body_len) {
    if (!body || body_len == 0) {
        send_text(fd, 400, "Bad Request", "empty upload body");
        return;
    }

    char raw_group[128] = "";
    char raw_path[512] = "";
    char raw_name[256] = "uploaded.glb";
    char defer_s[16] = "";
    query_param(query, "group", raw_group, sizeof(raw_group));
    query_param(query, "path", raw_path, sizeof(raw_path));
    query_param(query, "name", raw_name, sizeof(raw_name));
    query_param(query, "defer", defer_s, sizeof(defer_s));

    int is_group = (raw_group[0] != '\0');
    int defer = (defer_s[0] == '1');

    char logical_name[512];
    char out_path[768];
    mkdir_p(UPLOAD_DIR);

    if (is_group) {
        char safe_group[128];
        sanitize_token(raw_group, safe_group, sizeof(safe_group));
        if (!safe_group[0]) snprintf(safe_group, sizeof(safe_group), "session");

        char safe_rel[384];
        if (sanitize_relpath(raw_path[0] ? raw_path : raw_name, safe_rel, sizeof(safe_rel)) != 0) {
            send_text(fd, 400, "Bad Request", "invalid relative upload path");
            return;
        }
        if (!is_allowed_asset_ext(safe_rel)) {
            send_text(fd, 400, "Bad Request", "unsupported file extension");
            return;
        }
        snprintf(logical_name, sizeof(logical_name), "%s/%s", safe_group, safe_rel);
        snprintf(out_path, sizeof(out_path), "%s/%s", UPLOAD_DIR, logical_name);
    } else {
        char safe[256];
        sanitize_token(raw_name, safe, sizeof(safe));
        if (!safe[0] || !is_allowed_asset_ext(safe)) {
            send_text(fd, 400, "Bad Request", "file must be .gltf, .glb, .bin, or image");
            return;
        }
        snprintf(logical_name, sizeof(logical_name), "%s", safe);
        snprintf(out_path, sizeof(out_path), "%s/%s", UPLOAD_DIR, logical_name);
    }

    ensure_parent_dirs(out_path);
    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        send_text(fd, 500, "Internal Server Error", "failed to save uploaded file");
        return;
    }
    fwrite(body, 1, body_len, fp);
    fclose(fp);

    /* Companion .bin/texture files or deferred multi-file batch uploads return immediately */
    if (defer || !is_gltf_ext(logical_name)) {
        if (g_cache.valid) {
            gltf_free(&g_cache.scene);
            g_cache.valid = 0;
        }
        StrBuf sb; sb_init(&sb);
        sb_puts(&sb, "{\"status\":\"staged\",\"name\":");
        sb_json_str(&sb, logical_name);
        sb_puts(&sb, "}");
        send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
        sb_free(&sb);
        return;
    }

    /* Validate immediately for standalone uploads; keep .gltf staged if companion .bin is missing */
    GltfScene test;
    char err[384];
    if (gltf_load_file(out_path, &test, err, sizeof(err)) != 0) {
        if (strstr(err, "Missing external buffer") != NULL) {
            StrBuf sb; sb_init(&sb);
            sb_puts(&sb, "{\"status\":\"incomplete\",\"name\":");
            sb_json_str(&sb, logical_name);
            sb_puts(&sb, ",\"message\":");
            sb_json_str(&sb, err);
            sb_puts(&sb, "}");
            send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
            sb_free(&sb);
            return;
        }
        unlink(out_path);
        send_text(fd, 400, "Bad Request", err[0] ? err : "invalid glTF/GLB file");
        return;
    }

    if (g_cache.valid) gltf_free(&g_cache.scene);
    g_cache.scene = test;
    snprintf(g_cache.name, sizeof(g_cache.name), "%s", logical_name);
    g_cache.valid = 1;

    StrBuf sb; sb_init(&sb);
    sb_puts(&sb, "{\"status\":\"ok\",\"name\":");
    sb_json_str(&sb, logical_name);
    sb_puts(&sb, "}");
    send_http(fd, 200, "OK", "application/json", sb.data, sb.len);
    sb_free(&sb);
}

static size_t parse_content_length(const char *headers) {
    const char *p = headers;
    while (*p) {
        if (strncasecmp(p, "Content-Length:", 15) == 0) {
            return (size_t)strtoull(p + 15, NULL, 10);
        }
        const char *nl = strstr(p, "\r\n");
        if (!nl) break;
        p = nl + 2;
    }
    return 0;
}

static void handle_client(int fd) {
    struct timeval tv = {8, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    char hdr_buf[MAX_HDR];
    size_t used = 0;
    char *hdr_end = NULL;

    while (used < sizeof(hdr_buf) - 1) {
        ssize_t n = recv(fd, hdr_buf + used, sizeof(hdr_buf) - 1 - used, 0);
        if (n <= 0) return;
        used += (size_t)n;
        hdr_buf[used] = '\0';
        hdr_end = strstr(hdr_buf, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) {
        send_text(fd, 400, "Bad Request", "malformed headers");
        return;
    }

    char method[16] = "", target[1024] = "";
    if (sscanf(hdr_buf, "%15s %1023s", method, target) != 2) {
        send_text(fd, 400, "Bad Request", "invalid request line");
        return;
    }

    char *qmark = strchr(target, '?');
    const char *query = "";
    if (qmark) {
        *qmark = '\0';
        query = qmark + 1;
    }

    size_t hdr_len = (size_t)((hdr_end + 4) - hdr_buf);
    size_t already = used - hdr_len;
    size_t content_len = parse_content_length(hdr_buf);
    if (content_len > MAX_UPLOAD) {
        send_text(fd, 413, "Payload Too Large", "file exceeds 48 MB limit");
        return;
    }

    uint8_t *body = NULL;
    if (strcmp(method, "POST") == 0 && content_len > 0) {
        body = (uint8_t *)malloc(content_len);
        if (!body) {
            send_text(fd, 500, "Internal Server Error", "out of memory");
            return;
        }
        size_t copy_n = already < content_len ? already : content_len;
        if (copy_n > 0) memcpy(body, hdr_end + 4, copy_n);
        size_t got = copy_n;
        while (got < content_len) {
            ssize_t n = recv(fd, body + got, content_len - got, 0);
            if (n <= 0) break;
            got += (size_t)n;
        }
        if (got != content_len) {
            free(body);
            send_text(fd, 400, "Bad Request", "truncated body");
            return;
        }
    }

    if (strcmp(method, "GET") == 0) {
        if (strcmp(target, "/") == 0 || strcmp(target, "/index.html") == 0) {
            serve_disk_file(fd, "index.html", "text/html; charset=utf-8");
        } else if (strcmp(target, "/api/models") == 0) {
            handle_models(fd);
        } else if (strcmp(target, "/api/info") == 0) {
            handle_info_or_validate(fd, query, 0);
        } else if (strcmp(target, "/api/validate") == 0) {
            handle_info_or_validate(fd, query, 1);
        } else if (strcmp(target, "/api/texture") == 0) {
            handle_texture(fd, query);
        } else if (strcmp(target, "/api/render") == 0) {
            handle_render(fd, query);
        } else if (strcmp(target, "/api/sources") == 0) {
            handle_sources(fd);
        } else if (strcmp(target, "/api/source") == 0) {
            handle_source(fd, query);
        } else {
            send_text(fd, 404, "Not Found", "route not found");
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/upload") == 0) {
        handle_upload(fd, query, body, content_len);
    } else {
        send_text(fd, 405, "Method Not Allowed", "unsupported method");
    }

    free(body);
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    mkdir_p(UPLOAD_DIR);

    const char *port_env = getenv("PORT");
    int port = port_env ? atoi(port_env) : 3000;
    if (port <= 0 || port > 65535) port = 3000;

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("bind");
        close(srv);
        return 1;
    }
    if (listen(srv, 32) != 0) {
        perror("listen");
        close(srv);
        return 1;
    }

    printf("Pure C glTF preview server listening on http://0.0.0.0:%d\n", port);
    fflush(stdout);

    while (g_running) {
        struct sockaddr_in cli;
        socklen_t clen = sizeof(cli);
        int fd = accept(srv, (struct sockaddr *)&cli, &clen);
        if (fd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        handle_client(fd);
        close(fd);
    }

    if (g_cache.valid) gltf_free(&g_cache.scene);
    close(srv);
    return 0;
}
