#include "gltf.h"

#include "base64.h"
#include "json.h"
#include "stb_image.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLB_MAGIC      0x46546C67U /* "glTF" */
#define GLB_CHUNK_JSON 0x4E4F534AU /* "JSON" */
#define GLB_CHUNK_BIN  0x004E4942U /* "BIN\0" */

#define GLTF_COMP_BYTE   5120
#define GLTF_COMP_UBYTE  5121
#define GLTF_COMP_SHORT  5122
#define GLTF_COMP_USHORT 5123
#define GLTF_COMP_UINT   5125
#define GLTF_COMP_FLOAT  5126

#define GLTF_MODE_TRIANGLES      4
#define GLTF_MODE_TRIANGLE_STRIP 5
#define GLTF_MODE_TRIANGLE_FAN   6

#define GLTF_WRAP_REPEAT 10497

typedef struct {
    uint8_t *data;
    size_t size;
} RawBuffer;

typedef struct {
    int buffer;
    size_t byte_offset;
    size_t byte_length;
    size_t byte_stride;
} BufferView;

typedef struct {
    int buffer_view;
    size_t byte_offset;
    int component_type;
    int normalized;
    size_t count;
    int num_components;
} Accessor;

typedef struct {
    char name[128];
    char mime_type[32];
    int width;
    int height;
    int channels;
    int is_embedded;
    uint8_t *rgba;
} DecodedImage;

typedef struct {
    int wrap_s;
    int wrap_t;
} SamplerInfo;

static void set_err(char *buf, size_t cap, const char *msg) {
    if (buf && cap > 0) snprintf(buf, cap, "%s", msg);
}

static void copy_name(char *dst, size_t cap, const char *src, const char *fallback, size_t idx) {
    if (src && src[0] != '\0') {
        snprintf(dst, cap, "%s", src);
    } else {
        snprintf(dst, cap, "%s_%zu", fallback, idx);
    }
}

static void decode_uri_path(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < cap; ++i) {
        if (src[i] == '%' && isxdigit((unsigned char)src[i + 1]) && isxdigit((unsigned char)src[i + 2])) {
            char hex[3] = {src[i + 1], src[i + 2], '\0'};
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else if (src[i] == '\\') {
            dst[j++] = '/';
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static int has_parent_traversal(const char *path) {
    if (!path || path[0] == '/') return 1;
    const char *p = path;
    while (*p) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0')) return 1;
        const char *slash = strchr(p, '/');
        if (!slash) break;
        p = slash + 1;
    }
    return 0;
}

static uint8_t *read_entire_file(const char *path, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    size_t n = (size_t)sz;
    uint8_t *data = (uint8_t *)malloc(n + 1);
    if (!data) { fclose(fp); return NULL; }
    size_t got = fread(data, 1, n, fp);
    fclose(fp);
    if (got != n) { free(data); return NULL; }
    data[n] = '\0';
    *out_size = n;
    return data;
}

static void get_dirname(const char *path, char *out_dir, size_t cap) {
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *sep = slash > bslash ? slash : bslash;
    if (!sep) {
        snprintf(out_dir, cap, ".");
        return;
    }
    size_t len = (size_t)(sep - path);
    if (len >= cap) len = cap - 1;
    memcpy(out_dir, path, len);
    out_dir[len] = '\0';
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int component_size(int comp_type) {
    switch (comp_type) {
        case GLTF_COMP_BYTE:
        case GLTF_COMP_UBYTE:  return 1;
        case GLTF_COMP_SHORT:
        case GLTF_COMP_USHORT: return 2;
        case GLTF_COMP_UINT:
        case GLTF_COMP_FLOAT:  return 4;
        default:               return 0;
    }
}

static int accessor_type_count(const char *t) {
    if (!t) return 0;
    if (strcmp(t, "SCALAR") == 0) return 1;
    if (strcmp(t, "VEC2") == 0)   return 2;
    if (strcmp(t, "VEC3") == 0)   return 3;
    if (strcmp(t, "VEC4") == 0)   return 4;
    if (strcmp(t, "MAT2") == 0)   return 4;
    if (strcmp(t, "MAT3") == 0)   return 9;
    if (strcmp(t, "MAT4") == 0)   return 16;
    return 0;
}

static const uint8_t *accessor_elem_ptr(
    const Accessor *acc,
    size_t index,
    const BufferView *views, size_t view_count,
    const RawBuffer *bufs, size_t buf_count
) {
    if (!acc || acc->buffer_view < 0 || (size_t)acc->buffer_view >= view_count) return NULL;
    if (index >= acc->count) return NULL;
    const BufferView *bv = &views[acc->buffer_view];
    if (bv->buffer < 0 || (size_t)bv->buffer >= buf_count) return NULL;
    const RawBuffer *rb = &bufs[bv->buffer];
    if (!rb->data) return NULL;

    int csz = component_size(acc->component_type);
    if (csz <= 0 || acc->num_components <= 0) return NULL;
    size_t elem_size = (size_t)csz * (size_t)acc->num_components;
    size_t stride = bv->byte_stride ? bv->byte_stride : elem_size;
    size_t offset = bv->byte_offset + acc->byte_offset + index * stride;
    if (offset > rb->size || elem_size > rb->size - offset) return NULL;
    return rb->data + offset;
}

static int read_accessor_float(
    const Accessor *acc, size_t idx, float *out, int max_comps,
    const BufferView *views, size_t view_count,
    const RawBuffer *bufs, size_t buf_count
) {
    const uint8_t *ptr = accessor_elem_ptr(acc, idx, views, view_count, bufs, buf_count);
    if (!ptr) return -1;
    int n = acc->num_components < max_comps ? acc->num_components : max_comps;
    if (acc->component_type == GLTF_COMP_FLOAT) {
        memcpy(out, ptr, (size_t)n * sizeof(float));
        return 0;
    }
    if (acc->component_type == GLTF_COMP_BYTE) {
        const int8_t *sp = (const int8_t *)ptr;
        for (int i = 0; i < n; ++i) {
            float v = (float)sp[i];
            out[i] = acc->normalized ? clampf(v / 127.0f, -1.0f, 1.0f) : v;
        }
        return 0;
    }
    if (acc->component_type == GLTF_COMP_UBYTE) {
        for (int i = 0; i < n; ++i) {
            float v = (float)ptr[i];
            out[i] = acc->normalized ? (v / 255.0f) : v;
        }
        return 0;
    }
    if (acc->component_type == GLTF_COMP_SHORT) {
        for (int i = 0; i < n; ++i) {
            int16_t sv = (int16_t)((uint16_t)ptr[i * 2] | ((uint16_t)ptr[i * 2 + 1] << 8));
            out[i] = acc->normalized ? clampf((float)sv / 32767.0f, -1.0f, 1.0f) : (float)sv;
        }
        return 0;
    }
    if (acc->component_type == GLTF_COMP_USHORT) {
        for (int i = 0; i < n; ++i) {
            uint16_t uv = (uint16_t)(ptr[i * 2] | (ptr[i * 2 + 1] << 8));
            out[i] = acc->normalized ? ((float)uv / 65535.0f) : (float)uv;
        }
        return 0;
    }
    return -1;
}

static int read_accessor_index(
    const Accessor *acc, size_t idx, uint32_t *out,
    const BufferView *views, size_t view_count,
    const RawBuffer *bufs, size_t buf_count
) {
    const uint8_t *ptr = accessor_elem_ptr(acc, idx, views, view_count, bufs, buf_count);
    if (!ptr) return -1;
    switch (acc->component_type) {
        case GLTF_COMP_UBYTE:
            *out = (uint32_t)ptr[0];
            return 0;
        case GLTF_COMP_USHORT:
            *out = (uint32_t)(ptr[0] | (ptr[1] << 8));
            return 0;
        case GLTF_COMP_UINT:
            *out = read_u32_le(ptr);
            return 0;
        default:
            return -1;
    }
}

static void detect_mime_from_bytes(const uint8_t *data, size_t len, char *out, size_t cap) {
    if (len >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        snprintf(out, cap, "image/png");
    } else if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
        snprintf(out, cap, "image/jpeg");
    } else if (len >= 2 && data[0] == 'B' && data[1] == 'M') {
        snprintf(out, cap, "image/bmp");
    } else {
        snprintf(out, cap, "image/unknown");
    }
}

static void compute_flat_normals(GltfPrimitive *prim) {
    for (size_t i = 0; i + 2 < prim->index_count; i += 3) {
        uint32_t i0 = prim->indices[i];
        uint32_t i1 = prim->indices[i + 1];
        uint32_t i2 = prim->indices[i + 2];
        if (i0 >= prim->vertex_count || i1 >= prim->vertex_count || i2 >= prim->vertex_count) continue;
        Vec3 p0 = vec3_make(prim->vertices[i0].pos[0], prim->vertices[i0].pos[1], prim->vertices[i0].pos[2]);
        Vec3 p1 = vec3_make(prim->vertices[i1].pos[0], prim->vertices[i1].pos[1], prim->vertices[i1].pos[2]);
        Vec3 p2 = vec3_make(prim->vertices[i2].pos[0], prim->vertices[i2].pos[1], prim->vertices[i2].pos[2]);
        Vec3 n = vec3_cross(vec3_sub(p1, p0), vec3_sub(p2, p0));
        uint32_t ids[3] = {i0, i1, i2};
        for (int k = 0; k < 3; ++k) {
            prim->vertices[ids[k]].normal[0] += n.x;
            prim->vertices[ids[k]].normal[1] += n.y;
            prim->vertices[ids[k]].normal[2] += n.z;
        }
    }
    for (size_t i = 0; i < prim->vertex_count; ++i) {
        Vec3 n = vec3_normalize(vec3_make(
            prim->vertices[i].normal[0],
            prim->vertices[i].normal[1],
            prim->vertices[i].normal[2]
        ));
        prim->vertices[i].normal[0] = n.x;
        prim->vertices[i].normal[1] = n.y;
        prim->vertices[i].normal[2] = n.z;
    }
}

static void propagate_world_matrices(GltfScene *scene, int idx, Mat4 parent_world, uint8_t *visited, int depth) {
    if (depth > 64 || idx < 0 || (size_t)idx >= scene->node_count) return;
    if (visited[idx]) return;
    visited[idx] = 1;
    GltfNode *node = &scene->nodes[idx];
    node->world_matrix = mat4_mul(parent_world, node->local_matrix);
    for (size_t i = 0; i < node->child_count; ++i) {
        propagate_world_matrices(scene, node->children[i], node->world_matrix, visited, depth + 1);
    }
}

static void compute_bounds(GltfScene *scene) {
    int has_any = 0;
    Vec3 bmin = vec3_make(0, 0, 0);
    Vec3 bmax = vec3_make(0, 0, 0);

    size_t total_verts = 0;
    size_t total_tris = 0;
    size_t total_prims = 0;

    for (size_t ni = 0; ni < scene->node_count; ++ni) {
        const GltfNode *n = &scene->nodes[ni];
        if (n->mesh_index < 0 || (size_t)n->mesh_index >= scene->mesh_count) continue;
        const GltfMesh *mesh = &scene->meshes[n->mesh_index];
        for (size_t pi = 0; pi < mesh->primitive_count; ++pi) {
            const GltfPrimitive *prim = &mesh->primitives[pi];
            total_prims++;
            total_verts += prim->vertex_count;
            total_tris += prim->index_count / 3;
            for (size_t vi = 0; vi < prim->vertex_count; ++vi) {
                Vec3 wp = mat4_transform_point(
                    n->world_matrix,
                    vec3_make(prim->vertices[vi].pos[0], prim->vertices[vi].pos[1], prim->vertices[vi].pos[2])
                );
                if (!has_any) {
                    bmin = bmax = wp;
                    has_any = 1;
                } else {
                    bmin = vec3_min(bmin, wp);
                    bmax = vec3_max(bmax, wp);
                }
            }
        }
    }

    if (!has_any) {
        scene->bounds_min = vec3_make(-1, -1, -1);
        scene->bounds_max = vec3_make(1, 1, 1);
        scene->center = vec3_make(0, 0, 0);
        scene->radius = 1.0f;
    } else {
        scene->bounds_min = bmin;
        scene->bounds_max = bmax;
        scene->center = vec3_scale(vec3_add(bmin, bmax), 0.5f);
        float r = vec3_len(vec3_sub(bmax, scene->center));
        scene->radius = r < 1e-4f ? 1.0f : r;
    }
    scene->total_vertices = total_verts;
    scene->total_triangles = total_tris;
    scene->total_primitives = total_prims;
}

static uint32_t *convert_indices_to_triangles(const uint32_t *src, size_t count, int mode, size_t *out_count) {
    *out_count = 0;
    if (!src || count < 3) return NULL;
    if (mode == GLTF_MODE_TRIANGLES) {
        size_t n = (count / 3) * 3;
        uint32_t *out = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (!out) return NULL;
        memcpy(out, src, n * sizeof(uint32_t));
        *out_count = n;
        return out;
    }
    if (mode == GLTF_MODE_TRIANGLE_STRIP) {
        size_t tris = count - 2;
        uint32_t *out = (uint32_t *)malloc(tris * 3 * sizeof(uint32_t));
        if (!out) return NULL;
        for (size_t i = 0; i < tris; ++i) {
            if (i % 2 == 0) {
                out[i * 3 + 0] = src[i];
                out[i * 3 + 1] = src[i + 1];
                out[i * 3 + 2] = src[i + 2];
            } else {
                out[i * 3 + 0] = src[i + 1];
                out[i * 3 + 1] = src[i];
                out[i * 3 + 2] = src[i + 2];
            }
        }
        *out_count = tris * 3;
        return out;
    }
    if (mode == GLTF_MODE_TRIANGLE_FAN) {
        size_t tris = count - 2;
        uint32_t *out = (uint32_t *)malloc(tris * 3 * sizeof(uint32_t));
        if (!out) return NULL;
        for (size_t i = 0; i < tris; ++i) {
            out[i * 3 + 0] = src[0];
            out[i * 3 + 1] = src[i + 1];
            out[i * 3 + 2] = src[i + 2];
        }
        *out_count = tris * 3;
        return out;
    }
    return NULL;
}

static void record_missing_buffer(GltfScene *scene, const char *uri) {
    if (!uri || !uri[0]) return;
    scene->missing_buffer_count++;
    size_t cur = strlen(scene->missing_buffers);
    if (cur == 0) {
        snprintf(scene->missing_buffers, sizeof(scene->missing_buffers), "%s", uri);
    } else if (cur + strlen(uri) + 3 < sizeof(scene->missing_buffers)) {
        snprintf(scene->missing_buffers + cur, sizeof(scene->missing_buffers) - cur, ", %s", uri);
    }
}

int gltf_load_file(const char *path, GltfScene *out_scene, char *err_buf, size_t err_cap) {
    if (!path || !out_scene) {
        set_err(err_buf, err_cap, "invalid arguments");
        return -1;
    }
    memset(out_scene, 0, sizeof(*out_scene));
    if (err_buf && err_cap > 0) err_buf[0] = '\0';

    size_t file_size = 0;
    uint8_t *file_bytes = read_entire_file(path, &file_size);
    if (!file_bytes) {
        set_err(err_buf, err_cap, "failed to open or read model file");
        return -1;
    }

    const char *json_src = NULL;
    size_t json_len = 0;
    const uint8_t *glb_bin = NULL;
    size_t glb_bin_len = 0;

    if (file_size >= 12 && read_u32_le(file_bytes) == GLB_MAGIC) {
        uint32_t version = read_u32_le(file_bytes + 4);
        uint32_t total_len = read_u32_le(file_bytes + 8);
        if (version != 2 || total_len > file_size) {
            free(file_bytes);
            set_err(err_buf, err_cap, "unsupported or truncated GLB v2 header");
            return -1;
        }
        snprintf(out_scene->format, sizeof(out_scene->format), "GLB 2.0");
        size_t off = 12;
        while (off + 8 <= total_len) {
            uint32_t chunk_len = read_u32_le(file_bytes + off);
            uint32_t chunk_type = read_u32_le(file_bytes + off + 4);
            off += 8;
            if (chunk_len > total_len - off) break;
            if (chunk_type == GLB_CHUNK_JSON && !json_src) {
                json_src = (const char *)(file_bytes + off);
                json_len = chunk_len;
            } else if (chunk_type == GLB_CHUNK_BIN && !glb_bin) {
                glb_bin = file_bytes + off;
                glb_bin_len = chunk_len;
            }
            off += chunk_len;
        }
        if (!json_src) {
            free(file_bytes);
            set_err(err_buf, err_cap, "GLB missing JSON chunk");
            return -1;
        }
    } else {
        snprintf(out_scene->format, sizeof(out_scene->format), "glTF 2.0");
        json_src = (const char *)file_bytes;
        json_len = file_size;
    }

    char jerr[256];
    JsonValue *root = json_parse(json_src, json_len, jerr, sizeof(jerr));
    if (!root || root->type != JSON_OBJECT) {
        free(file_bytes);
        json_free(root);
        set_err(err_buf, err_cap, jerr[0] ? jerr : "glTF root must be a JSON object");
        return -1;
    }

    const JsonValue *asset = json_get(root, "asset");
    snprintf(out_scene->version, sizeof(out_scene->version), "%s",
             json_as_string(json_get(asset, "version"), "2.0"));
    snprintf(out_scene->generator, sizeof(out_scene->generator), "%s",
             json_as_string(json_get(asset, "generator"), "Unknown"));

    char base_dir[512];
    get_dirname(path, base_dir, sizeof(base_dir));

    /* Load buffers (external .bin, embedded base64 data: URI, or GLB BIN chunk) */
    RawBuffer *bufs = NULL;
    size_t buf_count = 0;
    const JsonValue *jbufs = json_get(root, "buffers");
    if (jbufs && jbufs->type == JSON_ARRAY) {
        buf_count = jbufs->as.array.count;
        bufs = (RawBuffer *)calloc(buf_count, sizeof(RawBuffer));
        for (size_t i = 0; i < buf_count; ++i) {
            const JsonValue *jb = jbufs->as.array.items[i];
            const char *uri = json_as_string(json_get(jb, "uri"), NULL);
            if (!uri || uri[0] == '\0') {
                if (i == 0 && glb_bin) {
                    bufs[i].data = (uint8_t *)malloc(glb_bin_len);
                    if (bufs[i].data) {
                        memcpy(bufs[i].data, glb_bin, glb_bin_len);
                        bufs[i].size = glb_bin_len;
                    }
                }
            } else if (strncmp(uri, "data:", 5) == 0) {
                const char *comma = strchr(uri, ',');
                if (comma) {
                    uint8_t *dec = NULL;
                    size_t dec_len = 0;
                    if (base64_decode(comma + 1, strlen(comma + 1), &dec, &dec_len) == 0) {
                        bufs[i].data = dec;
                        bufs[i].size = dec_len;
                    }
                }
            } else {
                char decoded_uri[512];
                decode_uri_path(uri, decoded_uri, sizeof(decoded_uri));
                if (!has_parent_traversal(decoded_uri)) {
                    char full_path[1024];
                    snprintf(full_path, sizeof(full_path), "%s/%s", base_dir, decoded_uri);
                    bufs[i].data = read_entire_file(full_path, &bufs[i].size);
                    if (!bufs[i].data) {
                        record_missing_buffer(out_scene, decoded_uri);
                    }
                } else {
                    record_missing_buffer(out_scene, decoded_uri);
                }
            }
        }
    } else if (glb_bin) {
        buf_count = 1;
        bufs = (RawBuffer *)calloc(1, sizeof(RawBuffer));
        bufs[0].data = (uint8_t *)malloc(glb_bin_len);
        if (bufs[0].data) {
            memcpy(bufs[0].data, glb_bin, glb_bin_len);
            bufs[0].size = glb_bin_len;
        }
    }

    /* Parse bufferViews */
    BufferView *views = NULL;
    size_t view_count = 0;
    const JsonValue *jviews = json_get(root, "bufferViews");
    if (jviews && jviews->type == JSON_ARRAY) {
        view_count = jviews->as.array.count;
        views = (BufferView *)calloc(view_count, sizeof(BufferView));
        for (size_t i = 0; i < view_count; ++i) {
            const JsonValue *jv = jviews->as.array.items[i];
            views[i].buffer = json_as_int(json_get(jv, "buffer"), -1);
            views[i].byte_offset = (size_t)json_as_number(json_get(jv, "byteOffset"), 0.0);
            views[i].byte_length = (size_t)json_as_number(json_get(jv, "byteLength"), 0.0);
            views[i].byte_stride = (size_t)json_as_number(json_get(jv, "byteStride"), 0.0);
        }
    }

    /* Parse accessors */
    Accessor *accs = NULL;
    size_t acc_count = 0;
    const JsonValue *jaccs = json_get(root, "accessors");
    if (jaccs && jaccs->type == JSON_ARRAY) {
        acc_count = jaccs->as.array.count;
        accs = (Accessor *)calloc(acc_count, sizeof(Accessor));
        for (size_t i = 0; i < acc_count; ++i) {
            const JsonValue *ja = jaccs->as.array.items[i];
            accs[i].buffer_view = json_as_int(json_get(ja, "bufferView"), -1);
            accs[i].byte_offset = (size_t)json_as_number(json_get(ja, "byteOffset"), 0.0);
            accs[i].component_type = json_as_int(json_get(ja, "componentType"), 0);
            accs[i].normalized = json_as_bool(json_get(ja, "normalized"), 0);
            accs[i].count = (size_t)json_as_number(json_get(ja, "count"), 0.0);
            accs[i].num_components = accessor_type_count(json_as_string(json_get(ja, "type"), NULL));
        }
    }

    /* Parse samplers */
    SamplerInfo *samplers = NULL;
    size_t sampler_count = 0;
    const JsonValue *jsamp = json_get(root, "samplers");
    if (jsamp && jsamp->type == JSON_ARRAY && jsamp->as.array.count > 0) {
        sampler_count = jsamp->as.array.count;
        samplers = (SamplerInfo *)calloc(sampler_count, sizeof(SamplerInfo));
        for (size_t i = 0; i < sampler_count; ++i) {
            const JsonValue *js = jsamp->as.array.items[i];
            samplers[i].wrap_s = json_as_int(json_get(js, "wrapS"), GLTF_WRAP_REPEAT);
            samplers[i].wrap_t = json_as_int(json_get(js, "wrapT"), GLTF_WRAP_REPEAT);
        }
    }

    /* Decode images (embedded GLB bufferView, base64 data URI, or external file) */
    DecodedImage *images = NULL;
    size_t image_count = 0;
    const JsonValue *jimgs = json_get(root, "images");
    if (jimgs && jimgs->type == JSON_ARRAY && jimgs->as.array.count > 0) {
        image_count = jimgs->as.array.count;
        images = (DecodedImage *)calloc(image_count, sizeof(DecodedImage));
        for (size_t i = 0; i < image_count; ++i) {
            const JsonValue *ji = jimgs->as.array.items[i];
            DecodedImage *img = &images[i];
            copy_name(img->name, sizeof(img->name), json_as_string(json_get(ji, "name"), NULL), "Image", i);
            const char *mime = json_as_string(json_get(ji, "mimeType"), NULL);
            if (mime) snprintf(img->mime_type, sizeof(img->mime_type), "%s", mime);

            const uint8_t *raw_ptr = NULL;
            size_t raw_len = 0;
            uint8_t *owned_raw = NULL;

            int bv_idx = json_as_int(json_get(ji, "bufferView"), -1);
            const char *uri = json_as_string(json_get(ji, "uri"), NULL);

            if (bv_idx >= 0 && (size_t)bv_idx < view_count) {
                const BufferView *bv = &views[bv_idx];
                if (bv->buffer >= 0 && (size_t)bv->buffer < buf_count && bufs[bv->buffer].data) {
                    const RawBuffer *rb = &bufs[bv->buffer];
                    if (bv->byte_offset <= rb->size && bv->byte_length <= rb->size - bv->byte_offset) {
                        raw_ptr = rb->data + bv->byte_offset;
                        raw_len = bv->byte_length;
                        img->is_embedded = 1;
                    }
                }
            } else if (uri && strncmp(uri, "data:", 5) == 0) {
                const char *comma = strchr(uri, ',');
                if (comma && base64_decode(comma + 1, strlen(comma + 1), &owned_raw, &raw_len) == 0) {
                    raw_ptr = owned_raw;
                    img->is_embedded = 1;
                }
            } else if (uri && uri[0] != '\0') {
                char decoded_uri[512];
                decode_uri_path(uri, decoded_uri, sizeof(decoded_uri));
                if (!has_parent_traversal(decoded_uri)) {
                    char full_path[1024];
                    snprintf(full_path, sizeof(full_path), "%s/%s", base_dir, decoded_uri);
                    owned_raw = read_entire_file(full_path, &raw_len);
                    raw_ptr = owned_raw;
                    img->is_embedded = 0;
                }
            }

            if (raw_ptr && raw_len > 0 && raw_len <= (size_t)0x7FFFFFFF) {
                if (img->mime_type[0] == '\0') {
                    detect_mime_from_bytes(raw_ptr, raw_len, img->mime_type, sizeof(img->mime_type));
                }
                int w = 0, h = 0, comp = 0;
                uint8_t *rgba = stbi_load_from_memory(raw_ptr, (int)raw_len, &w, &h, &comp, 4);
                if (rgba && w > 0 && h > 0) {
                    img->width = w;
                    img->height = h;
                    img->channels = comp;
                    img->rgba = rgba;
                }
            }
            free(owned_raw);
        }
    }

    /* Build textures[] referencing decoded images + samplers */
    const JsonValue *jtex = json_get(root, "textures");
    if (jtex && jtex->type == JSON_ARRAY && jtex->as.array.count > 0) {
        out_scene->texture_count = jtex->as.array.count;
        out_scene->textures = (GltfTexture *)calloc(out_scene->texture_count, sizeof(GltfTexture));
        for (size_t i = 0; i < out_scene->texture_count; ++i) {
            const JsonValue *jt = jtex->as.array.items[i];
            GltfTexture *tex = &out_scene->textures[i];
            tex->wrap_s = GLTF_WRAP_REPEAT;
            tex->wrap_t = GLTF_WRAP_REPEAT;
            int src_idx = json_as_int(json_get(jt, "source"), -1);
            int smp_idx = json_as_int(json_get(jt, "sampler"), -1);
            const char *tname = json_as_string(json_get(jt, "name"), NULL);

            if (smp_idx >= 0 && (size_t)smp_idx < sampler_count) {
                tex->wrap_s = samplers[smp_idx].wrap_s;
                tex->wrap_t = samplers[smp_idx].wrap_t;
            }
            if (src_idx >= 0 && (size_t)src_idx < image_count && images[src_idx].rgba) {
                const DecodedImage *im = &images[src_idx];
                copy_name(tex->name, sizeof(tex->name), tname ? tname : im->name, "Texture", i);
                snprintf(tex->mime_type, sizeof(tex->mime_type), "%s", im->mime_type);
                tex->width = im->width;
                tex->height = im->height;
                tex->channels = im->channels;
                tex->is_embedded = im->is_embedded;
                size_t bytes = (size_t)im->width * (size_t)im->height * 4;
                tex->rgba = (uint8_t *)malloc(bytes);
                if (tex->rgba) memcpy(tex->rgba, im->rgba, bytes);
            } else {
                copy_name(tex->name, sizeof(tex->name), tname, "Texture", i);
            }
        }
    }

    for (size_t i = 0; i < image_count; ++i) {
        if (images[i].rgba) stbi_image_free(images[i].rgba);
    }
    free(images);
    free(samplers);

    /* Parse materials */
    const JsonValue *jmats = json_get(root, "materials");
    if (jmats && jmats->type == JSON_ARRAY && jmats->as.array.count > 0) {
        out_scene->material_count = jmats->as.array.count;
        out_scene->materials = (GltfMaterial *)calloc(out_scene->material_count, sizeof(GltfMaterial));
        for (size_t i = 0; i < out_scene->material_count; ++i) {
            const JsonValue *jm = jmats->as.array.items[i];
            GltfMaterial *mat = &out_scene->materials[i];
            copy_name(mat->name, sizeof(mat->name), json_as_string(json_get(jm, "name"), NULL), "Material", i);
            mat->base_color[0] = 1.0f;
            mat->base_color[1] = 1.0f;
            mat->base_color[2] = 1.0f;
            mat->base_color[3] = 1.0f;
            mat->metallic = 0.0f;
            mat->roughness = 0.6f;
            mat->double_sided = json_as_bool(json_get(jm, "doubleSided"), 0);
            mat->alpha_cutoff = (float)json_as_number(json_get(jm, "alphaCutoff"), 0.5);
            const char *amode = json_as_string(json_get(jm, "alphaMode"), "OPAQUE");
            mat->alpha_mask = (strcmp(amode, "MASK") == 0) ? 1 : 0;
            mat->base_color_texture = -1;
            mat->metallic_roughness_texture = -1;
            mat->emissive_texture = -1;
            mat->normal_texture = -1;
            mat->uv_offset[0] = 0.0f;
            mat->uv_offset[1] = 0.0f;
            mat->uv_scale[0] = 1.0f;
            mat->uv_scale[1] = 1.0f;

            const JsonValue *pbr = json_get(jm, "pbrMetallicRoughness");
            if (pbr && pbr->type == JSON_OBJECT) {
                const JsonValue *bc = json_get(pbr, "baseColorFactor");
                if (bc && bc->type == JSON_ARRAY && bc->as.array.count >= 3) {
                    for (size_t k = 0; k < 4 && k < bc->as.array.count; ++k) {
                        mat->base_color[k] = (float)json_as_number(bc->as.array.items[k], 1.0);
                    }
                }
                mat->metallic = clampf((float)json_as_number(json_get(pbr, "metallicFactor"), 1.0), 0.0f, 1.0f);
                mat->roughness = clampf((float)json_as_number(json_get(pbr, "roughnessFactor"), 1.0), 0.04f, 1.0f);

                const JsonValue *bct = json_get(pbr, "baseColorTexture");
                if (bct && bct->type == JSON_OBJECT) {
                    int tidx = json_as_int(json_get(bct, "index"), -1);
                    if (tidx >= 0 && (size_t)tidx < out_scene->texture_count && out_scene->textures[tidx].rgba) {
                        mat->base_color_texture = tidx;
                    }
                    const JsonValue *ext = json_get(bct, "extensions");
                    const JsonValue *tt = json_get(ext, "KHR_texture_transform");
                    if (tt && tt->type == JSON_OBJECT) {
                        const JsonValue *off = json_get(tt, "offset");
                        const JsonValue *scl = json_get(tt, "scale");
                        if (off && off->type == JSON_ARRAY && off->as.array.count >= 2) {
                            mat->uv_offset[0] = (float)json_as_number(off->as.array.items[0], 0.0);
                            mat->uv_offset[1] = (float)json_as_number(off->as.array.items[1], 0.0);
                        }
                        if (scl && scl->type == JSON_ARRAY && scl->as.array.count >= 2) {
                            mat->uv_scale[0] = (float)json_as_number(scl->as.array.items[0], 1.0);
                            mat->uv_scale[1] = (float)json_as_number(scl->as.array.items[1], 1.0);
                        }
                    }
                }
                const JsonValue *mrt = json_get(pbr, "metallicRoughnessTexture");
                if (mrt && mrt->type == JSON_OBJECT) {
                    int tidx = json_as_int(json_get(mrt, "index"), -1);
                    if (tidx >= 0 && (size_t)tidx < out_scene->texture_count && out_scene->textures[tidx].rgba) {
                        mat->metallic_roughness_texture = tidx;
                    }
                }
            }
            const JsonValue *em = json_get(jm, "emissiveFactor");
            if (em && em->type == JSON_ARRAY && em->as.array.count >= 3) {
                for (int k = 0; k < 3; ++k) {
                    mat->emissive[k] = (float)json_as_number(em->as.array.items[k], 0.0);
                }
            }
            const JsonValue *emt = json_get(jm, "emissiveTexture");
            if (emt && emt->type == JSON_OBJECT) {
                int tidx = json_as_int(json_get(emt, "index"), -1);
                if (tidx >= 0 && (size_t)tidx < out_scene->texture_count && out_scene->textures[tidx].rgba) {
                    mat->emissive_texture = tidx;
                }
            }
            const JsonValue *nt = json_get(jm, "normalTexture");
            if (nt && nt->type == JSON_OBJECT) {
                int tidx = json_as_int(json_get(nt, "index"), -1);
                if (tidx >= 0 && (size_t)tidx < out_scene->texture_count && out_scene->textures[tidx].rgba) {
                    mat->normal_texture = tidx;
                }
            }
        }
    }

    /* Parse meshes */
    const JsonValue *jmeshes = json_get(root, "meshes");
    if (jmeshes && jmeshes->type == JSON_ARRAY && jmeshes->as.array.count > 0) {
        out_scene->mesh_count = jmeshes->as.array.count;
        out_scene->meshes = (GltfMesh *)calloc(out_scene->mesh_count, sizeof(GltfMesh));
        for (size_t mi = 0; mi < out_scene->mesh_count; ++mi) {
            const JsonValue *jm = jmeshes->as.array.items[mi];
            GltfMesh *mesh = &out_scene->meshes[mi];
            copy_name(mesh->name, sizeof(mesh->name), json_as_string(json_get(jm, "name"), NULL), "Mesh", mi);
            const JsonValue *jprims = json_get(jm, "primitives");
            if (!jprims || jprims->type != JSON_ARRAY) continue;

            mesh->primitive_count = jprims->as.array.count;
            mesh->primitives = (GltfPrimitive *)calloc(mesh->primitive_count, sizeof(GltfPrimitive));

            for (size_t pi = 0; pi < mesh->primitive_count; ++pi) {
                const JsonValue *jp = jprims->as.array.items[pi];
                GltfPrimitive *prim = &mesh->primitives[pi];
                prim->material_index = json_as_int(json_get(jp, "material"), -1);

                int pmode = json_as_int(json_get(jp, "mode"), GLTF_MODE_TRIANGLES);
                if (pmode != GLTF_MODE_TRIANGLES && pmode != GLTF_MODE_TRIANGLE_STRIP && pmode != GLTF_MODE_TRIANGLE_FAN) {
                    continue;
                }

                const JsonValue *attrs = json_get(jp, "attributes");
                if (!attrs || attrs->type != JSON_OBJECT) continue;

                int pos_idx = json_as_int(json_get(attrs, "POSITION"), -1);
                int nrm_idx = json_as_int(json_get(attrs, "NORMAL"), -1);
                int uv_idx  = json_as_int(json_get(attrs, "TEXCOORD_0"), -1);
                int col_idx = json_as_int(json_get(attrs, "COLOR_0"), -1);
                int ind_idx = json_as_int(json_get(jp, "indices"), -1);

                if (pos_idx < 0 || (size_t)pos_idx >= acc_count) continue;
                const Accessor *pos_acc = &accs[pos_idx];
                if (pos_acc->count == 0 || pos_acc->count > 2000000) continue;

                /* Ensure backing buffer actually exists before allocating vertices */
                if (!accessor_elem_ptr(pos_acc, 0, views, view_count, bufs, buf_count)) continue;

                prim->vertex_count = pos_acc->count;
                prim->vertices = (GltfVertex *)calloc(prim->vertex_count, sizeof(GltfVertex));
                if (!prim->vertices) continue;

                for (size_t vi = 0; vi < prim->vertex_count; ++vi) {
                    GltfVertex *v = &prim->vertices[vi];
                    read_accessor_float(pos_acc, vi, v->pos, 3, views, view_count, bufs, buf_count);
                    if (nrm_idx >= 0 && (size_t)nrm_idx < acc_count) {
                        read_accessor_float(&accs[nrm_idx], vi, v->normal, 3, views, view_count, bufs, buf_count);
                    }
                    if (uv_idx >= 0 && (size_t)uv_idx < acc_count) {
                        read_accessor_float(&accs[uv_idx], vi, v->uv, 2, views, view_count, bufs, buf_count);
                    }
                    v->color[0] = v->color[1] = v->color[2] = v->color[3] = 1.0f;
                    if (col_idx >= 0 && (size_t)col_idx < acc_count) {
                        read_accessor_float(&accs[col_idx], vi, v->color, 4, views, view_count, bufs, buf_count);
                    }
                }
                prim->has_normals = (nrm_idx >= 0 && (size_t)nrm_idx < acc_count);
                prim->has_colors  = (col_idx >= 0 && (size_t)col_idx < acc_count);
                prim->has_uvs     = (uv_idx >= 0 && (size_t)uv_idx < acc_count);

                uint32_t *raw_inds = NULL;
                size_t raw_cnt = 0;
                if (ind_idx >= 0 && (size_t)ind_idx < acc_count) {
                    const Accessor *ind_acc = &accs[ind_idx];
                    if (ind_acc->count >= 3 && ind_acc->count <= 6000000 &&
                        accessor_elem_ptr(ind_acc, 0, views, view_count, bufs, buf_count)) {
                        raw_cnt = ind_acc->count;
                        raw_inds = (uint32_t *)calloc(raw_cnt, sizeof(uint32_t));
                        for (size_t ii = 0; ii < raw_cnt; ++ii) {
                            read_accessor_index(ind_acc, ii, &raw_inds[ii], views, view_count, bufs, buf_count);
                        }
                    }
                } else {
                    raw_cnt = prim->vertex_count;
                    raw_inds = (uint32_t *)calloc(raw_cnt, sizeof(uint32_t));
                    for (size_t ii = 0; ii < raw_cnt; ++ii) raw_inds[ii] = (uint32_t)ii;
                }

                prim->indices = convert_indices_to_triangles(raw_inds, raw_cnt, pmode, &prim->index_count);
                free(raw_inds);

                if (!prim->has_normals && prim->indices && prim->index_count >= 3) {
                    compute_flat_normals(prim);
                    prim->has_normals = 1;
                }
            }
        }
    }

    /* Parse nodes */
    const JsonValue *jnodes = json_get(root, "nodes");
    if (jnodes && jnodes->type == JSON_ARRAY && jnodes->as.array.count > 0) {
        out_scene->node_count = jnodes->as.array.count;
        out_scene->nodes = (GltfNode *)calloc(out_scene->node_count, sizeof(GltfNode));
        for (size_t i = 0; i < out_scene->node_count; ++i) {
            out_scene->nodes[i].parent_index = -1;
            out_scene->nodes[i].mesh_index = -1;
            out_scene->nodes[i].local_matrix = mat4_identity();
            out_scene->nodes[i].world_matrix = mat4_identity();
        }
        for (size_t i = 0; i < out_scene->node_count; ++i) {
            const JsonValue *jn = jnodes->as.array.items[i];
            GltfNode *node = &out_scene->nodes[i];
            copy_name(node->name, sizeof(node->name), json_as_string(json_get(jn, "name"), NULL), "Node", i);
            node->mesh_index = json_as_int(json_get(jn, "mesh"), -1);

            const JsonValue *jmat = json_get(jn, "matrix");
            if (jmat && jmat->type == JSON_ARRAY && jmat->as.array.count == 16) {
                for (int k = 0; k < 16; ++k) {
                    node->local_matrix.m[k] = (float)json_as_number(jmat->as.array.items[k], 0.0);
                }
            } else {
                Vec3 t = vec3_make(0.0f, 0.0f, 0.0f);
                Vec4 r = {0.0f, 0.0f, 0.0f, 1.0f};
                Vec3 s = vec3_make(1.0f, 1.0f, 1.0f);
                const JsonValue *jt = json_get(jn, "translation");
                if (jt && jt->type == JSON_ARRAY && jt->as.array.count == 3) {
                    t.x = (float)json_as_number(jt->as.array.items[0], 0.0);
                    t.y = (float)json_as_number(jt->as.array.items[1], 0.0);
                    t.z = (float)json_as_number(jt->as.array.items[2], 0.0);
                }
                const JsonValue *jr = json_get(jn, "rotation");
                if (jr && jr->type == JSON_ARRAY && jr->as.array.count == 4) {
                    r.x = (float)json_as_number(jr->as.array.items[0], 0.0);
                    r.y = (float)json_as_number(jr->as.array.items[1], 0.0);
                    r.z = (float)json_as_number(jr->as.array.items[2], 0.0);
                    r.w = (float)json_as_number(jr->as.array.items[3], 1.0);
                }
                const JsonValue *js = json_get(jn, "scale");
                if (js && js->type == JSON_ARRAY && js->as.array.count == 3) {
                    s.x = (float)json_as_number(js->as.array.items[0], 1.0);
                    s.y = (float)json_as_number(js->as.array.items[1], 1.0);
                    s.z = (float)json_as_number(js->as.array.items[2], 1.0);
                }
                node->local_matrix = mat4_from_trs(t, r, s);
            }

            const JsonValue *jch = json_get(jn, "children");
            if (jch && jch->type == JSON_ARRAY && jch->as.array.count > 0) {
                node->child_count = jch->as.array.count;
                node->children = (int *)calloc(node->child_count, sizeof(int));
                for (size_t ci = 0; ci < node->child_count; ++ci) {
                    int child_idx = json_as_int(jch->as.array.items[ci], -1);
                    node->children[ci] = child_idx;
                    if (child_idx >= 0 && (size_t)child_idx < out_scene->node_count && child_idx != (int)i) {
                        out_scene->nodes[child_idx].parent_index = (int)i;
                    }
                }
            }
        }
    } else if (out_scene->mesh_count > 0) {
        out_scene->node_count = out_scene->mesh_count;
        out_scene->nodes = (GltfNode *)calloc(out_scene->node_count, sizeof(GltfNode));
        for (size_t i = 0; i < out_scene->node_count; ++i) {
            copy_name(out_scene->nodes[i].name, sizeof(out_scene->nodes[i].name), out_scene->meshes[i].name, "Node", i);
            out_scene->nodes[i].mesh_index = (int)i;
            out_scene->nodes[i].parent_index = -1;
            out_scene->nodes[i].local_matrix = mat4_identity();
            out_scene->nodes[i].world_matrix = mat4_identity();
        }
    }

    uint8_t *visited = out_scene->node_count ? (uint8_t *)calloc(out_scene->node_count, 1) : NULL;
    if (visited) {
        const JsonValue *jscenes = json_get(root, "scenes");
        int def_scene = json_as_int(json_get(root, "scene"), 0);
        if (jscenes && jscenes->type == JSON_ARRAY && def_scene >= 0 && (size_t)def_scene < jscenes->as.array.count) {
            const JsonValue *snodes = json_get(jscenes->as.array.items[def_scene], "nodes");
            if (snodes && snodes->type == JSON_ARRAY) {
                for (size_t i = 0; i < snodes->as.array.count; ++i) {
                    int nidx = json_as_int(snodes->as.array.items[i], -1);
                    propagate_world_matrices(out_scene, nidx, mat4_identity(), visited, 0);
                }
            }
        }
        /* Also traverse any remaining unvisited root or cyclic nodes */
        for (size_t i = 0; i < out_scene->node_count; ++i) {
            if (out_scene->nodes[i].parent_index == -1 && !visited[i]) {
                propagate_world_matrices(out_scene, (int)i, mat4_identity(), visited, 0);
            }
        }
        for (size_t i = 0; i < out_scene->node_count; ++i) {
            if (!visited[i]) {
                propagate_world_matrices(out_scene, (int)i, mat4_identity(), visited, 0);
            }
        }
        free(visited);
    }

    compute_bounds(out_scene);

    for (size_t i = 0; i < buf_count; ++i) free(bufs[i].data);
    free(bufs);
    free(views);
    free(accs);
    json_free(root);
    free(file_bytes);

    if (out_scene->total_vertices == 0) {
        char missing_msg[384];
        if (out_scene->missing_buffer_count > 0) {
            snprintf(missing_msg, sizeof(missing_msg),
                     "Missing external buffer (%s). Upload the .gltf together with its .bin and texture files, or use a self-contained .glb file.",
                     out_scene->missing_buffers);
        } else {
            snprintf(missing_msg, sizeof(missing_msg),
                     "glTF file contained no renderable triangle mesh vertices.");
        }
        gltf_free(out_scene);
        set_err(err_buf, err_cap, missing_msg);
        return -1;
    }
    return 0;
}

void gltf_free(GltfScene *scene) {
    if (!scene) return;
    for (size_t ti = 0; ti < scene->texture_count; ++ti) {
        free(scene->textures[ti].rgba);
    }
    free(scene->textures);
    free(scene->materials);
    for (size_t mi = 0; mi < scene->mesh_count; ++mi) {
        for (size_t pi = 0; pi < scene->meshes[mi].primitive_count; ++pi) {
            free(scene->meshes[mi].primitives[pi].vertices);
            free(scene->meshes[mi].primitives[pi].indices);
        }
        free(scene->meshes[mi].primitives);
    }
    free(scene->meshes);
    for (size_t ni = 0; ni < scene->node_count; ++ni) {
        free(scene->nodes[ni].children);
    }
    free(scene->nodes);
    memset(scene, 0, sizeof(*scene));
}

void gltf_dump_info(const GltfScene *scene) {
    if (!scene) return;
    printf("Format:     %s (v%s)\n", scene->format, scene->version);
    printf("Generator:  %s\n", scene->generator);
    printf("Nodes:      %zu\n", scene->node_count);
    printf("Meshes:     %zu (%zu primitives)\n", scene->mesh_count, scene->total_primitives);
    printf("Materials:  %zu\n", scene->material_count);
    printf("Textures:   %zu\n", scene->texture_count);
    printf("Geometry:   %zu vertices, %zu triangles\n", scene->total_vertices, scene->total_triangles);
    printf("Bounds:     center (%.2f, %.2f, %.2f), radius %.2f\n",
           scene->center.x, scene->center.y, scene->center.z, scene->radius);
}
