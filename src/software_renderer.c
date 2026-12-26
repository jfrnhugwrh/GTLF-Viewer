#include "software_renderer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int w;
    int h;
    uint8_t *rgb; /* w * h * 3, RGB top-to-bottom */
    float *zbuf;  /* w * h depth in [0, 1] */
} Framebuffer;

typedef struct {
    float sx, sy, sz; /* screen x, y, ndc z [0..1] */
    float inv_w;
    Vec3 world_pos;
    Vec3 normal;
    Vec4 color;
} ClipVert;

static inline float edge_fn(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static inline uint8_t to_u8(float v) {
    v = clampf(v, 0.0f, 1.0f);
    return (uint8_t)(v * 255.0f + 0.5f);
}

static void put_pixel_depth(Framebuffer *fb, int x, int y, float z, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || x >= fb->w || y < 0 || y >= fb->h) return;
    if (z < 0.0f || z > 1.0f) return;
    size_t idx = (size_t)y * (size_t)fb->w + (size_t)x;
    if (z < fb->zbuf[idx]) {
        fb->zbuf[idx] = z;
        fb->rgb[idx * 3 + 0] = r;
        fb->rgb[idx * 3 + 1] = g;
        fb->rgb[idx * 3 + 2] = b;
    }
}

static void draw_line_3d(Framebuffer *fb, Mat4 vp, Vec3 a, Vec3 b, uint8_t r, uint8_t g, uint8_t bl, float bias) {
    Vec4 ca = mat4_mul_vec4(vp, (Vec4){a.x, a.y, a.z, 1.0f});
    Vec4 cb = mat4_mul_vec4(vp, (Vec4){b.x, b.y, b.z, 1.0f});
    if (ca.w <= 0.05f || cb.w <= 0.05f) return;

    float x0 = (ca.x / ca.w * 0.5f + 0.5f) * (float)(fb->w - 1);
    float y0 = (0.5f - ca.y / ca.w * 0.5f) * (float)(fb->h - 1);
    float z0 = ca.z / ca.w * 0.5f + 0.5f + bias;

    float x1 = (cb.x / cb.w * 0.5f + 0.5f) * (float)(fb->w - 1);
    float y1 = (0.5f - cb.y / cb.w * 0.5f) * (float)(fb->h - 1);
    float z1 = cb.z / cb.w * 0.5f + 0.5f + bias;

    float dx = x1 - x0;
    float dy = y1 - y0;
    float steps = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    if (steps < 1.0f) steps = 1.0f;
    if (steps > 4000.0f) return;
    int nsteps = (int)steps;
    for (int i = 0; i <= nsteps; ++i) {
        float t = (float)i / (float)nsteps;
        int px = (int)(x0 + dx * t + 0.5f);
        int py = (int)(y0 + dy * t + 0.5f);
        float pz = z0 + (z1 - z0) * t;
        put_pixel_depth(fb, px, py, pz, r, g, bl);
    }
}

static void draw_line_2d_depth(Framebuffer *fb, ClipVert a, ClipVert b, uint8_t r, uint8_t g, uint8_t bl) {
    float dx = b.sx - a.sx;
    float dy = b.sy - a.sy;
    float steps = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    if (steps < 1.0f) steps = 1.0f;
    if (steps > 4000.0f) return;
    int nsteps = (int)steps;
    for (int i = 0; i <= nsteps; ++i) {
        float t = (float)i / (float)nsteps;
        int px = (int)(a.sx + dx * t + 0.5f);
        int py = (int)(a.sy + dy * t + 0.5f);
        float pz = a.sz + (b.sz - a.sz) * t - 0.0005f;
        put_pixel_depth(fb, px, py, pz, r, g, bl);
    }
}

static Vec3 aces_tonemap(Vec3 c) {
    float r = (c.x * (2.51f * c.x + 0.03f)) / (c.x * (2.43f * c.x + 0.59f) + 0.14f);
    float g = (c.y * (2.51f * c.y + 0.03f)) / (c.y * (2.43f * c.y + 0.59f) + 0.14f);
    float b = (c.z * (2.51f * c.z + 0.03f)) / (c.z * (2.43f * c.z + 0.59f) + 0.14f);
    return vec3_make(
        powf(clampf(r, 0.0f, 1.0f), 1.0f / 2.2f),
        powf(clampf(g, 0.0f, 1.0f), 1.0f / 2.2f),
        powf(clampf(b, 0.0f, 1.0f), 1.0f / 2.2f)
    );
}

static float ggx_ndf(float NdotH, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / (float)(M_PI * d * d + 1e-5);
}

static float schlick_g(float NdotV, float rough) {
    float k = ((rough + 1.0f) * (rough + 1.0f)) * 0.125f;
    return NdotV / (NdotV * (1.0f - k) + k + 1e-5f);
}

static Vec3 shade_pbr(Vec3 N, Vec3 V, Vec3 albedo, Vec3 emissive, float metal, float rough) {
    const Vec3 l_dirs[3] = {
        {0.54f, 0.71f, 0.45f},
        {-0.77f, 0.39f, -0.50f},
        {0.10f, 0.31f, -0.94f}
    };
    const Vec3 l_cols[3] = {
        {3.1f, 2.95f, 2.75f},
        {0.85f, 1.05f, 1.35f},
        {0.95f, 1.05f, 1.25f}
    };

    float NdotV = clampf(vec3_dot(N, V), 0.0f, 1.0f);
    Vec3 f0 = vec3_make(
        0.04f + (albedo.x - 0.04f) * metal,
        0.04f + (albedo.y - 0.04f) * metal,
        0.04f + (albedo.z - 0.04f) * metal
    );
    Vec3 color = vec3_make(0.0f, 0.0f, 0.0f);

    for (int i = 0; i < 3; ++i) {
        Vec3 L = l_dirs[i];
        float NdotL = clampf(vec3_dot(N, L), 0.0f, 1.0f);
        if (NdotL <= 0.0f) continue;
        Vec3 H = vec3_normalize(vec3_add(V, L));
        float NdotH = clampf(vec3_dot(N, H), 0.0f, 1.0f);
        float HdotV = clampf(vec3_dot(H, V), 0.0f, 1.0f);

        float D = ggx_ndf(NdotH, rough);
        float G = schlick_g(NdotV, rough) * schlick_g(NdotL, rough);
        float fres = powf(clampf(1.0f - HdotV, 0.0f, 1.0f), 5.0f);
        Vec3 F = vec3_make(
            f0.x + (1.0f - f0.x) * fres,
            f0.y + (1.0f - f0.y) * fres,
            f0.z + (1.0f - f0.z) * fres
        );
        float denom = 4.0f * NdotV * NdotL + 1e-4f;
        Vec3 spec = vec3_scale(F, (D * G) / denom);
        Vec3 kd = vec3_make(
            (1.0f - F.x) * (1.0f - metal),
            (1.0f - F.y) * (1.0f - metal),
            (1.0f - F.z) * (1.0f - metal)
        );
        float inv_pi = (float)(1.0 / M_PI);
        color.x += (kd.x * albedo.x * inv_pi + spec.x) * l_cols[i].x * NdotL;
        color.y += (kd.y * albedo.y * inv_pi + spec.y) * l_cols[i].y * NdotL;
        color.z += (kd.z * albedo.z * inv_pi + spec.z) * l_cols[i].z * NdotL;
    }

    float hemi = N.y * 0.5f + 0.5f;
    float amb_scale = 1.0f - metal * 0.45f;
    color.x += (0.07f + (0.24f - 0.07f) * hemi) * albedo.x * amb_scale + emissive.x;
    color.y += (0.08f + (0.28f - 0.08f) * hemi) * albedo.y * amb_scale + emissive.y;
    color.z += (0.11f + (0.36f - 0.11f) * hemi) * albedo.z * amb_scale + emissive.z;

    /* Simple studio reflection cue for glossy metals */
    if (metal > 0.2f) {
        Vec3 R = vec3_sub(vec3_scale(N, 2.0f * vec3_dot(N, V)), V);
        float sky = clampf(R.y * 0.5f + 0.5f, 0.0f, 1.0f);
        float gloss = (1.0f - rough) * metal * 0.45f;
        color.x += (0.12f + sky * 0.55f) * f0.x * gloss;
        color.y += (0.14f + sky * 0.62f) * f0.y * gloss;
        color.z += (0.18f + sky * 0.78f) * f0.z * gloss;
    }

    return aces_tonemap(color);
}

static void raster_tri(
    Framebuffer *fb,
    ClipVert v0, ClipVert v1, ClipVert v2,
    Vec3 cam_pos,
    Vec3 base_color,
    Vec3 emissive,
    float metal,
    float rough,
    SwRenderMode mode
) {
    if (mode == SW_MODE_WIREFRAME) {
        draw_line_2d_depth(fb, v0, v1, 56, 189, 248);
        draw_line_2d_depth(fb, v1, v2, 56, 189, 248);
        draw_line_2d_depth(fb, v2, v0, 56, 189, 248);
        return;
    }

    float area = edge_fn(v0.sx, v0.sy, v1.sx, v1.sy, v2.sx, v2.sy);
    if (fabsf(area) < 0.01f) return;
    /* Normalize winding so double-sided glTF geometry renders consistently */
    if (area < 0.0f) {
        ClipVert tmp = v1; v1 = v2; v2 = tmp;
        area = -area;
    }
    float inv_area = 1.0f / area;

    int min_x = (int)floorf(fminf(v0.sx, fminf(v1.sx, v2.sx)));
    int max_x = (int)ceilf(fmaxf(v0.sx, fmaxf(v1.sx, v2.sx)));
    int min_y = (int)floorf(fminf(v0.sy, fminf(v1.sy, v2.sy)));
    int max_y = (int)ceilf(fmaxf(v0.sy, fmaxf(v1.sy, v2.sy)));

    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= fb->w) max_x = fb->w - 1;
    if (max_y >= fb->h) max_y = fb->h - 1;

    Vec3 flat_n = vec3_normalize(vec3_cross(
        vec3_sub(v1.world_pos, v0.world_pos),
        vec3_sub(v2.world_pos, v0.world_pos)
    ));

    for (int y = min_y; y <= max_y; ++y) {
        float py = (float)y + 0.5f;
        for (int x = min_x; x <= max_x; ++x) {
            float px = (float)x + 0.5f;
            float w0 = edge_fn(v1.sx, v1.sy, v2.sx, v2.sy, px, py);
            float w1 = edge_fn(v2.sx, v2.sy, v0.sx, v0.sy, px, py);
            float w2 = edge_fn(v0.sx, v0.sy, v1.sx, v1.sy, px, py);
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

            float b0 = w0 * inv_area;
            float b1 = w1 * inv_area;
            float b2 = w2 * inv_area;

            float z = b0 * v0.sz + b1 * v1.sz + b2 * v2.sz;
            if (z < 0.0f || z > 1.0f) continue;
            size_t idx = (size_t)y * (size_t)fb->w + (size_t)x;
            if (z >= fb->zbuf[idx]) continue;
            fb->zbuf[idx] = z;

            float inv_w = b0 * v0.inv_w + b1 * v1.inv_w + b2 * v2.inv_w;
            float w_corr = (inv_w > 1e-8f) ? (1.0f / inv_w) : 1.0f;

            Vec3 wp = vec3_make(
                (b0 * v0.world_pos.x * v0.inv_w + b1 * v1.world_pos.x * v1.inv_w + b2 * v2.world_pos.x * v2.inv_w) * w_corr,
                (b0 * v0.world_pos.y * v0.inv_w + b1 * v1.world_pos.y * v1.inv_w + b2 * v2.world_pos.y * v2.inv_w) * w_corr,
                (b0 * v0.world_pos.z * v0.inv_w + b1 * v1.world_pos.z * v1.inv_w + b2 * v2.world_pos.z * v2.inv_w) * w_corr
            );
            Vec3 V = vec3_normalize(vec3_sub(cam_pos, wp));
            Vec3 N;
            if (mode == SW_MODE_FLAT) {
                N = flat_n;
            } else {
                N = vec3_normalize(vec3_make(
                    (b0 * v0.normal.x * v0.inv_w + b1 * v1.normal.x * v1.inv_w + b2 * v2.normal.x * v2.inv_w) * w_corr,
                    (b0 * v0.normal.y * v0.inv_w + b1 * v1.normal.y * v1.inv_w + b2 * v2.normal.y * v2.inv_w) * w_corr,
                    (b0 * v0.normal.z * v0.inv_w + b1 * v1.normal.z * v1.inv_w + b2 * v2.normal.z * v2.inv_w) * w_corr
                ));
            }
            if (vec3_dot(N, V) < 0.0f) N = vec3_scale(N, -1.0f);

            Vec3 col;
            if (mode == SW_MODE_NORMALS) {
                col = vec3_make(N.x * 0.5f + 0.5f, N.y * 0.5f + 0.5f, N.z * 0.5f + 0.5f);
            } else {
                Vec3 vc = vec3_make(
                    (b0 * v0.color.x * v0.inv_w + b1 * v1.color.x * v1.inv_w + b2 * v2.color.x * v2.inv_w) * w_corr,
                    (b0 * v0.color.y * v0.inv_w + b1 * v1.color.y * v1.inv_w + b2 * v2.color.y * v2.inv_w) * w_corr,
                    (b0 * v0.color.z * v0.inv_w + b1 * v1.color.z * v1.inv_w + b2 * v2.color.z * v2.inv_w) * w_corr
                );
                Vec3 alb = vec3_make(base_color.x * vc.x, base_color.y * vc.y, base_color.z * vc.z);
                col = shade_pbr(N, V, alb, emissive, metal, rough);
            }

            fb->rgb[idx * 3 + 0] = to_u8(col.x);
            fb->rgb[idx * 3 + 1] = to_u8(col.y);
            fb->rgb[idx * 3 + 2] = to_u8(col.z);
        }
    }
}

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

int sw_render_scene_bmp(
    const GltfScene *scene,
    const OrbitCamera *cam,
    int width,
    int height,
    SwRenderMode mode,
    int show_grid,
    uint8_t **out_bmp,
    size_t *out_bmp_size
) {
    if (!scene || !cam || !out_bmp || !out_bmp_size) return -1;
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (width > 1280) width = 1280;
    if (height > 960) height = 960;

    size_t npix = (size_t)width * (size_t)height;
    Framebuffer fb;
    fb.w = width;
    fb.h = height;
    fb.rgb = (uint8_t *)malloc(npix * 3);
    fb.zbuf = (float *)malloc(npix * sizeof(float));
    if (!fb.rgb || !fb.zbuf) {
        free(fb.rgb);
        free(fb.zbuf);
        return -1;
    }

    /* Subtle dark studio vignette backdrop */
    for (int y = 0; y < height; ++y) {
        float fy = ((float)y / (float)(height - 1)) - 0.45f;
        for (int x = 0; x < width; ++x) {
            float fx = ((float)x / (float)(width - 1)) - 0.5f;
            float d = sqrtf(fx * fx * 1.4f + fy * fy * 1.6f);
            float t = clampf(1.0f - d * 1.15f, 0.0f, 1.0f);
            size_t idx = (size_t)y * (size_t)width + (size_t)x;
            fb.zbuf[idx] = 1.0f;
            fb.rgb[idx * 3 + 0] = (uint8_t)(10 + t * 14);
            fb.rgb[idx * 3 + 1] = (uint8_t)(12 + t * 17);
            fb.rgb[idx * 3 + 2] = (uint8_t)(17 + t * 24);
        }
    }

    Mat4 view = camera_view_matrix(cam);
    Mat4 proj = camera_proj_matrix(cam, (float)width / (float)height);
    Mat4 vp = mat4_mul(proj, view);
    Vec3 eye = camera_eye(cam);

    if (show_grid) {
        float gy = scene->bounds_min.y;
        float step = scene->radius * 0.45f;
        if (step < 0.2f) step = 0.2f;
        int half = 6;
        float extent = (float)half * step;
        for (int i = -half; i <= half; ++i) {
            float p = (float)i * step;
            uint8_t r = (i == 0) ? 45 : 32;
            uint8_t g = (i == 0) ? 62 : 38;
            uint8_t b = (i == 0) ? 105 : 49;
            draw_line_3d(&fb, vp,
                         vec3_make(scene->center.x + p, gy, scene->center.z - extent),
                         vec3_make(scene->center.x + p, gy, scene->center.z + extent),
                         r, g, b, 0.0f);
            uint8_t xr = (i == 0) ? 98 : 32;
            uint8_t xg = (i == 0) ? 46 : 38;
            uint8_t xb = (i == 0) ? 48 : 49;
            draw_line_3d(&fb, vp,
                         vec3_make(scene->center.x - extent, gy, scene->center.z + p),
                         vec3_make(scene->center.x + extent, gy, scene->center.z + p),
                         xr, xg, xb, 0.0f);
        }
    }

    for (size_t ni = 0; ni < scene->node_count; ++ni) {
        const GltfNode *node = &scene->nodes[ni];
        if (node->mesh_index < 0 || (size_t)node->mesh_index >= scene->mesh_count) continue;
        const GltfMesh *mesh = &scene->meshes[node->mesh_index];
        Mat4 norm_mat = mat4_normal_matrix(node->world_matrix);
        Mat4 mvp = mat4_mul(vp, node->world_matrix);

        for (size_t pi = 0; pi < mesh->primitive_count; ++pi) {
            const GltfPrimitive *prim = &mesh->primitives[pi];
            if (!prim->vertices || !prim->indices || prim->index_count < 3) continue;

            Vec3 base_col = vec3_make(0.78f, 0.82f, 0.88f);
            Vec3 emissive = vec3_make(0.0f, 0.0f, 0.0f);
            float metal = 0.1f, rough = 0.5f;
            if (prim->material_index >= 0 && (size_t)prim->material_index < scene->material_count) {
                const GltfMaterial *m = &scene->materials[prim->material_index];
                base_col = vec3_make(m->base_color[0], m->base_color[1], m->base_color[2]);
                emissive = vec3_make(m->emissive[0], m->emissive[1], m->emissive[2]);
                metal = m->metallic;
                rough = m->roughness;
            }

            for (size_t ii = 0; ii + 2 < prim->index_count; ii += 3) {
                uint32_t ids[3] = {prim->indices[ii], prim->indices[ii + 1], prim->indices[ii + 2]};
                if (ids[0] >= prim->vertex_count || ids[1] >= prim->vertex_count || ids[2] >= prim->vertex_count) {
                    continue;
                }
                ClipVert cv[3];
                int clipped = 0;
                for (int k = 0; k < 3; ++k) {
                    const GltfVertex *v = &prim->vertices[ids[k]];
                    Vec4 clip = mat4_mul_vec4(mvp, (Vec4){v->pos[0], v->pos[1], v->pos[2], 1.0f});
                    if (clip.w <= 0.05f) { clipped = 1; break; }
                    float inv_w = 1.0f / clip.w;
                    cv[k].inv_w = inv_w;
                    cv[k].sx = (clip.x * inv_w * 0.5f + 0.5f) * (float)(width - 1);
                    cv[k].sy = (0.5f - clip.y * inv_w * 0.5f) * (float)(height - 1);
                    cv[k].sz = clip.z * inv_w * 0.5f + 0.5f;
                    cv[k].world_pos = mat4_transform_point(node->world_matrix, vec3_make(v->pos[0], v->pos[1], v->pos[2]));
                    cv[k].normal = vec3_normalize(mat4_transform_dir(norm_mat, vec3_make(v->normal[0], v->normal[1], v->normal[2])));
                    cv[k].color = (Vec4){v->color[0], v->color[1], v->color[2], v->color[3]};
                }
                if (!clipped) {
                    raster_tri(&fb, cv[0], cv[1], cv[2], eye, base_col, emissive, metal, rough, mode);
                }
            }
        }
    }

    /* Encode 24-bit uncompressed BMP (universally supported by browsers with zero dependencies) */
    size_t row_stride = ((size_t)width * 3 + 3) & ~(size_t)3;
    size_t pixel_bytes = row_stride * (size_t)height;
    size_t total = 54 + pixel_bytes;
    uint8_t *bmp = (uint8_t *)calloc(1, total);
    if (!bmp) {
        free(fb.rgb);
        free(fb.zbuf);
        return -1;
    }

    bmp[0] = 'B';
    bmp[1] = 'M';
    write_u32_le(bmp + 2, (uint32_t)total);
    write_u32_le(bmp + 10, 54);
    write_u32_le(bmp + 14, 40);
    write_u32_le(bmp + 18, (uint32_t)width);
    write_u32_le(bmp + 22, (uint32_t)height);
    write_u16_le(bmp + 26, 1);
    write_u16_le(bmp + 28, 24);
    write_u32_le(bmp + 34, (uint32_t)pixel_bytes);

    for (int y = 0; y < height; ++y) {
        const uint8_t *src_row = fb.rgb + (size_t)(height - 1 - y) * (size_t)width * 3;
        uint8_t *dst_row = bmp + 54 + (size_t)y * row_stride;
        for (int x = 0; x < width; ++x) {
            dst_row[x * 3 + 0] = src_row[x * 3 + 2]; /* B */
            dst_row[x * 3 + 1] = src_row[x * 3 + 1]; /* G */
            dst_row[x * 3 + 2] = src_row[x * 3 + 0]; /* R */
        }
    }

    free(fb.rgb);
    free(fb.zbuf);
    *out_bmp = bmp;
    *out_bmp_size = total;
    return 0;
}
