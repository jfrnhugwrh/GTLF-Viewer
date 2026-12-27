#include "renderer_gl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *PBR_VERT_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec3 aNormal;\n"
    "layout(location = 2) in vec2 aUV;\n"
    "layout(location = 3) in vec4 aColor;\n"
    "uniform mat4 uModel;\n"
    "uniform mat4 uNormalMat;\n"
    "uniform mat4 uViewProj;\n"
    "out vec3 vWorldPos;\n"
    "out vec3 vNormal;\n"
    "out vec2 vUV;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "    vWorldPos = wp.xyz;\n"
    "    vNormal = normalize(mat3(uNormalMat) * aNormal);\n"
    "    vUV = aUV;\n"
    "    vColor = aColor;\n"
    "    gl_Position = uViewProj * wp;\n"
    "}\n";

static const char *PBR_FRAG_SRC =
    "#version 330 core\n"
    "in vec3 vWorldPos;\n"
    "in vec3 vNormal;\n"
    "in vec2 vUV;\n"
    "in vec4 vColor;\n"
    "out vec4 FragColor;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec4 uBaseColor;\n"
    "uniform vec3 uEmissive;\n"
    "uniform float uMetallic;\n"
    "uniform float uRoughness;\n"
    "uniform int uAlphaMask;\n"
    "uniform float uAlphaCutoff;\n"
    "uniform vec2 uUvOffset;\n"
    "uniform vec2 uUvScale;\n"
    "uniform int uHasBaseColorTex;\n"
    "uniform sampler2D uBaseColorTex;\n"
    "uniform int uHasMRTex;\n"
    "uniform sampler2D uMRTex;\n"
    "uniform int uHasEmissiveTex;\n"
    "uniform sampler2D uEmissiveTex;\n"
    "uniform int uMode;\n"
    "const float PI = 3.14159265359;\n"
    "float distGGX(vec3 N, vec3 H, float r) {\n"
    "    float a = r * r; float a2 = a * a;\n"
    "    float NdotH = max(dot(N, H), 0.0);\n"
    "    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;\n"
    "    return a2 / max(PI * d * d, 0.0001);\n"
    "}\n"
    "float geomSchlick(float NdotV, float r) {\n"
    "    float k = ((r + 1.0) * (r + 1.0)) / 8.0;\n"
    "    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);\n"
    "}\n"
    "vec3 shadeDir(vec3 N, vec3 V, vec3 L, vec3 rad, vec3 albedo, float metal, float rough, vec3 F0) {\n"
    "    vec3 H = normalize(V + L);\n"
    "    float NdotL = max(dot(N, L), 0.0);\n"
    "    float NdotV = max(dot(N, V), 0.0);\n"
    "    float D = distGGX(N, H, rough);\n"
    "    float G = geomSchlick(NdotV, rough) * geomSchlick(NdotL, rough);\n"
    "    vec3 F = F0 + (1.0 - F0) * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);\n"
    "    vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.0001);\n"
    "    vec3 kD = (1.0 - F) * (1.0 - metal);\n"
    "    return (kD * albedo / PI + spec) * rad * NdotL;\n"
    "}\n"
    "void main() {\n"
    "    vec2 uv = vUV * uUvScale + uUvOffset;\n"
    "    vec4 texCol = vec4(1.0);\n"
    "    if (uHasBaseColorTex != 0) {\n"
    "        texCol = texture(uBaseColorTex, uv);\n"
    "        if (uAlphaMask != 0 && texCol.a < uAlphaCutoff) discard;\n"
    "        texCol.rgb = pow(texCol.rgb, vec3(2.2));\n"
    "    }\n"
    "    vec3 N = normalize(vNormal);\n"
    "    if (!gl_FrontFacing) N = -N;\n"
    "    if (uMode == 2) { FragColor = vec4(N * 0.5 + 0.5, 1.0); return; }\n"
    "    if (uMode == 1) { FragColor = vec4(0.22, 0.74, 0.97, 1.0); return; }\n"
    "    vec3 V = normalize(uCamPos - vWorldPos);\n"
    "    vec3 albedo = uBaseColor.rgb * texCol.rgb * vColor.rgb;\n"
    "    float metal = clamp(uMetallic, 0.0, 1.0);\n"
    "    float rough = clamp(uRoughness, 0.04, 1.0);\n"
    "    if (uHasMRTex != 0) {\n"
    "        vec4 mr = texture(uMRTex, uv);\n"
    "        rough = clamp(rough * mr.g, 0.04, 1.0);\n"
    "        metal = clamp(metal * mr.b, 0.0, 1.0);\n"
    "    }\n"
    "    vec3 em = uEmissive;\n"
    "    if (uHasEmissiveTex != 0) {\n"
    "        em *= pow(texture(uEmissiveTex, uv).rgb, vec3(2.2));\n"
    "    }\n"
    "    vec3 F0 = mix(vec3(0.04), albedo, metal);\n"
    "    vec3 color = vec3(0.0);\n"
    "    color += shadeDir(N, V, normalize(vec3(0.65, 0.85, 0.55)), vec3(3.1, 2.95, 2.75), albedo, metal, rough, F0);\n"
    "    color += shadeDir(N, V, normalize(vec3(-0.7, 0.35, -0.4)), vec3(0.85, 1.05, 1.35), albedo, metal, rough, F0);\n"
    "    color += shadeDir(N, V, normalize(vec3(0.1, 0.3, -0.9)), vec3(0.95, 1.05, 1.2), albedo, metal, rough, F0);\n"
    "    float hemi = N.y * 0.5 + 0.5;\n"
    "    vec3 ambient = mix(vec3(0.09, 0.10, 0.13), vec3(0.26, 0.30, 0.38), hemi) * albedo * (1.0 - metal * 0.45);\n"
    "    color += ambient + em;\n"
    "    color = (color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14);\n"
    "    color = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));\n"
    "    FragColor = vec4(color, 1.0);\n"
    "}\n";

static const char *LINE_VERT_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec3 aCol;\n"
    "uniform mat4 uViewProj;\n"
    "out vec3 vCol;\n"
    "void main() {\n"
    "    vCol = aCol;\n"
    "    gl_Position = uViewProj * vec4(aPos, 1.0);\n"
    "}\n";

static const char *LINE_FRAG_SRC =
    "#version 330 core\n"
    "in vec3 vCol;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    FragColor = vec4(vCol, 1.0);\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, (GLsizei)sizeof(log), NULL, log);
        fprintf(stderr, "Shader compile error: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint build_program(const char *vs, const char *fs) {
    GLuint v = compile_shader(GL_VERTEX_SHADER, vs);
    GLuint f = compile_shader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    glDeleteShader(v);
    glDeleteShader(f);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, (GLsizei)sizeof(log), NULL, log);
        fprintf(stderr, "Program link error: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static GLint gl_wrap_from_gltf(int wrap) {
    if (wrap == 33071) return GL_CLAMP_TO_EDGE;
    if (wrap == 33648) return GL_MIRRORED_REPEAT;
    return GL_REPEAT;
}

static void clear_uploaded_scene(GlRenderer *r) {
    for (size_t i = 0; i < r->mesh_count; ++i) {
        glDeleteVertexArrays(1, &r->meshes[i].vao);
        glDeleteBuffers(1, &r->meshes[i].vbo);
        glDeleteBuffers(1, &r->meshes[i].ebo);
    }
    free(r->meshes);
    r->meshes = NULL;
    r->mesh_count = 0;

    if (r->textures && r->texture_count > 0) {
        for (size_t i = 0; i < r->texture_count; ++i) {
            if (r->textures[i]) glDeleteTextures(1, &r->textures[i]);
        }
    }
    free(r->textures);
    r->textures = NULL;
    r->texture_count = 0;

    free(r->materials);
    r->materials = NULL;
    r->material_count = 0;
}

typedef struct {
    float *data; /* x, y, z, r, g, b */
    size_t count;
    size_t cap;
} GizmoBuf;

static void gb_push_vert(GizmoBuf *b, Vec3 p, float r, float g, float bl) {
    if (b->count + 1 > b->cap) {
        b->cap = b->cap ? b->cap * 2 : 4096;
        b->data = (float *)realloc(b->data, b->cap * 6 * sizeof(float));
    }
    float *o = b->data + b->count * 6;
    o[0] = p.x; o[1] = p.y; o[2] = p.z;
    o[3] = r;   o[4] = g;   o[5] = bl;
    b->count++;
}

static void gb_tri_shaded(GizmoBuf *b, Vec3 v0, Vec3 v1, Vec3 v2, float cr, float cg, float cb) {
    Vec3 e1 = vec3_sub(v1, v0);
    Vec3 e2 = vec3_sub(v2, v0);
    Vec3 n = vec3_cross(e1, e2);
    float len = vec3_len(n);
    float shade = 1.0f;
    if (len > 1e-7f) {
        n = vec3_scale(n, 1.0f / len);
        Vec3 light = vec3_normalize(vec3_make(0.55f, 0.80f, 0.45f));
        float d = fabsf(vec3_dot(n, light));
        shade = 0.72f + 0.36f * d;
    }
    float r = clampf(cr * shade, 0.0f, 1.0f);
    float g = clampf(cg * shade, 0.0f, 1.0f);
    float bl = clampf(cb * shade, 0.0f, 1.0f);
    gb_push_vert(b, v0, r, g, bl);
    gb_push_vert(b, v1, r, g, bl);
    gb_push_vert(b, v2, r, g, bl);
}

static void gb_quad_shaded(GizmoBuf *b, Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3, float cr, float cg, float cb) {
    gb_tri_shaded(b, v0, v1, v2, cr, cg, cb);
    gb_tri_shaded(b, v0, v2, v3, cr, cg, cb);
}

static void gb_cylinder(GizmoBuf *b, Vec3 a, Vec3 c, Vec3 u, Vec3 v, float rad, int segs,
                        float cr, float cg, float cb) {
    for (int i = 0; i < segs; ++i) {
        float t0 = (float)i / (float)segs * 2.0f * (float)M_PI;
        float t1 = (float)(i + 1) / (float)segs * 2.0f * (float)M_PI;
        Vec3 d0 = vec3_add(vec3_scale(u, cosf(t0) * rad), vec3_scale(v, sinf(t0) * rad));
        Vec3 d1 = vec3_add(vec3_scale(u, cosf(t1) * rad), vec3_scale(v, sinf(t1) * rad));
        gb_quad_shaded(b, vec3_add(a, d0), vec3_add(c, d0), vec3_add(c, d1), vec3_add(a, d1), cr, cg, cb);
    }
}

static void gb_cone(GizmoBuf *b, Vec3 base_center, Vec3 tip, Vec3 u, Vec3 v, float rad, int segs,
                    float cr, float cg, float cb) {
    for (int i = 0; i < segs; ++i) {
        float t0 = (float)i / (float)segs * 2.0f * (float)M_PI;
        float t1 = (float)(i + 1) / (float)segs * 2.0f * (float)M_PI;
        Vec3 p0 = vec3_add(base_center, vec3_add(vec3_scale(u, cosf(t0) * rad), vec3_scale(v, sinf(t0) * rad)));
        Vec3 p1 = vec3_add(base_center, vec3_add(vec3_scale(u, cosf(t1) * rad), vec3_scale(v, sinf(t1) * rad)));
        gb_tri_shaded(b, p0, tip, p1, cr, cg, cb);
        gb_tri_shaded(b, base_center, p1, p0, cr * 0.85f, cg * 0.85f, cb * 0.85f);
    }
}

static void gb_box(GizmoBuf *b, Vec3 center, float hs, float cr, float cg, float cb) {
    Vec3 c000 = vec3_add(center, vec3_make(-hs, -hs, -hs));
    Vec3 c100 = vec3_add(center, vec3_make( hs, -hs, -hs));
    Vec3 c110 = vec3_add(center, vec3_make( hs,  hs, -hs));
    Vec3 c010 = vec3_add(center, vec3_make(-hs,  hs, -hs));
    Vec3 c001 = vec3_add(center, vec3_make(-hs, -hs,  hs));
    Vec3 c101 = vec3_add(center, vec3_make( hs, -hs,  hs));
    Vec3 c111 = vec3_add(center, vec3_make( hs,  hs,  hs));
    Vec3 c011 = vec3_add(center, vec3_make(-hs,  hs,  hs));

    gb_quad_shaded(b, c001, c101, c111, c011, cr, cg, cb); /* +Z */
    gb_quad_shaded(b, c100, c000, c010, c110, cr, cg, cb); /* -Z */
    gb_quad_shaded(b, c101, c100, c110, c111, cr, cg, cb); /* +X */
    gb_quad_shaded(b, c000, c001, c011, c010, cr, cg, cb); /* -X */
    gb_quad_shaded(b, c011, c111, c110, c010, cr, cg, cb); /* +Y */
    gb_quad_shaded(b, c000, c100, c101, c001, cr, cg, cb); /* -Y */
}

static void gb_torus(GizmoBuf *b, Vec3 center, Vec3 axis, Vec3 u, Vec3 v,
                     float major_r, float minor_r, int maj_segs, int min_segs,
                     float cr, float cg, float cb) {
    for (int i = 0; i < maj_segs; ++i) {
        float a0 = (float)i / (float)maj_segs * 2.0f * (float)M_PI;
        float a1 = (float)(i + 1) / (float)maj_segs * 2.0f * (float)M_PI;
        Vec3 rdir0 = vec3_add(vec3_scale(u, cosf(a0)), vec3_scale(v, sinf(a0)));
        Vec3 rdir1 = vec3_add(vec3_scale(u, cosf(a1)), vec3_scale(v, sinf(a1)));
        Vec3 rc0 = vec3_add(center, vec3_scale(rdir0, major_r));
        Vec3 rc1 = vec3_add(center, vec3_scale(rdir1, major_r));
        for (int j = 0; j < min_segs; ++j) {
            float b0 = (float)j / (float)min_segs * 2.0f * (float)M_PI;
            float b1 = (float)(j + 1) / (float)min_segs * 2.0f * (float)M_PI;
            Vec3 o00 = vec3_add(vec3_scale(rdir0, cosf(b0) * minor_r), vec3_scale(axis, sinf(b0) * minor_r));
            Vec3 o01 = vec3_add(vec3_scale(rdir0, cosf(b1) * minor_r), vec3_scale(axis, sinf(b1) * minor_r));
            Vec3 o10 = vec3_add(vec3_scale(rdir1, cosf(b0) * minor_r), vec3_scale(axis, sinf(b0) * minor_r));
            Vec3 o11 = vec3_add(vec3_scale(rdir1, cosf(b1) * minor_r), vec3_scale(axis, sinf(b1) * minor_r));
            gb_quad_shaded(b, vec3_add(rc0, o00), vec3_add(rc1, o10),
                              vec3_add(rc1, o11), vec3_add(rc0, o01), cr, cg, cb);
        }
    }
}

float renderer_gl_gizmo_size(const OrbitCamera *cam) {
    float dist = cam ? cam->distance : 4.0f;
    return clampf(dist * 0.22f, 0.15f, 50.0f);
}

Vec3 renderer_gl_gizmo_origin(const GlRenderer *r) {
    return vec3_add(r->scene_center, r->transform.position);
}

static void draw_gizmo_gl(const GlRenderer *r, const OrbitCamera *cam, Mat4 vp) {
    if (r->gizmo_mode == GIZMO_NONE) return;
    Vec3 origin = renderer_gl_gizmo_origin(r);
    float s = renderer_gl_gizmo_size(cam);

    GizmoBuf gb;
    memset(&gb, 0, sizeof(gb));

    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Vec3 us[3]   = {{0, 1, 0}, {1, 0, 0}, {1, 0, 0}};
    const Vec3 vs[3]   = {{0, 0, 1}, {0, 0, 1}, {0, 1, 0}};
    const float cols[3][3] = {
        {0.96f, 0.26f, 0.36f}, /* X: red */
        {0.20f, 0.84f, 0.58f}, /* Y: green */
        {0.24f, 0.54f, 0.98f}  /* Z: blue */
    };

    if (r->gizmo_mode == GIZMO_MOVE) {
        for (int a = 0; a < 3; ++a) {
            int hi = ((int)r->active_axis == a + 1);
            float cr = hi ? 0.99f : cols[a][0];
            float cg = hi ? 0.84f : cols[a][1];
            float cb = hi ? 0.12f : cols[a][2];
            Vec3 shaft_a = vec3_add(origin, vec3_scale(axes[a], s * 0.08f));
            Vec3 shaft_b = vec3_add(origin, vec3_scale(axes[a], s * 0.78f));
            Vec3 cone_b  = vec3_add(origin, vec3_scale(axes[a], s * 0.76f));
            Vec3 tip     = vec3_add(origin, vec3_scale(axes[a], s * 1.02f));
            gb_cylinder(&gb, shaft_a, shaft_b, us[a], vs[a], s * 0.022f, 12, cr, cg, cb);
            gb_cone(&gb, cone_b, tip, us[a], vs[a], s * 0.072f, 12, cr, cg, cb);
        }
        gb_box(&gb, origin, s * 0.055f, 0.92f, 0.94f, 0.97f);
    } else if (r->gizmo_mode == GIZMO_ROTATE) {
        float major_r = s * 0.88f;
        float minor_r = s * 0.024f;
        for (int a = 0; a < 3; ++a) {
            int hi = ((int)r->active_axis == a + 1);
            float cr = hi ? 0.99f : cols[a][0];
            float cg = hi ? 0.84f : cols[a][1];
            float cb = hi ? 0.12f : cols[a][2];
            gb_torus(&gb, origin, axes[a], us[a], vs[a], major_r, minor_r, 48, 8, cr, cg, cb);
        }
        gb_box(&gb, origin, s * 0.038f, 0.92f, 0.94f, 0.97f);
    } else if (r->gizmo_mode == GIZMO_SCALE) {
        for (int a = 0; a < 3; ++a) {
            int hi = ((int)r->active_axis == a + 1);
            float cr = hi ? 0.99f : cols[a][0];
            float cg = hi ? 0.84f : cols[a][1];
            float cb = hi ? 0.12f : cols[a][2];
            Vec3 shaft_a = vec3_add(origin, vec3_scale(axes[a], s * 0.08f));
            Vec3 shaft_b = vec3_add(origin, vec3_scale(axes[a], s * 0.84f));
            Vec3 box_c   = vec3_add(origin, vec3_scale(axes[a], s * 0.90f));
            gb_cylinder(&gb, shaft_a, shaft_b, us[a], vs[a], s * 0.022f, 12, cr, cg, cb);
            gb_box(&gb, box_c, s * 0.068f, cr, cg, cb);
        }
        int hi_all = (r->active_axis == GIZMO_AXIS_ALL);
        if (hi_all) gb_box(&gb, origin, s * 0.085f, 0.99f, 0.84f, 0.12f);
        else        gb_box(&gb, origin, s * 0.082f, 0.92f, 0.94f, 0.97f);
    }

    if (gb.count > 0) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glUseProgram(r->line_program);
        glUniformMatrix4fv(glGetUniformLocation(r->line_program, "uViewProj"), 1, GL_FALSE, vp.m);
        glBindVertexArray(r->gizmo_vao);
        glBindBuffer(GL_ARRAY_BUFFER, r->gizmo_vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(gb.count * 6 * sizeof(float)), gb.data, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)gb.count);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
    }
    free(gb.data);
}

static void rebuild_grid(GlRenderer *r, Vec3 center, float radius, float min_y) {
    const int half = 6;
    float step = radius * 0.45f;
    if (step < 0.2f) step = 0.2f;
    float extent = (float)half * step;

    const int line_count = (half * 2 + 1) * 2;
    const int vert_count = line_count * 2;
    float *gv = (float *)malloc((size_t)vert_count * 6 * sizeof(float));
    if (!gv) return;

    int idx = 0;
    for (int i = -half; i <= half; ++i) {
        float off = (float)i * step;
        float c = (i == 0) ? 0.28f : 0.14f;
        float r_col = (i == 0) ? 0.56f : c;
        float b_col = (i == 0) ? 0.68f : c;

        /* Line parallel to Z (varies X) */
        gv[idx++] = center.x + off;    gv[idx++] = min_y; gv[idx++] = center.z - extent;
        gv[idx++] = c; gv[idx++] = c; gv[idx++] = b_col;
        gv[idx++] = center.x + off;    gv[idx++] = min_y; gv[idx++] = center.z + extent;
        gv[idx++] = c; gv[idx++] = c; gv[idx++] = b_col;

        /* Line parallel to X (varies Z) */
        gv[idx++] = center.x - extent; gv[idx++] = min_y; gv[idx++] = center.z + off;
        gv[idx++] = r_col; gv[idx++] = c; gv[idx++] = c;
        gv[idx++] = center.x + extent; gv[idx++] = min_y; gv[idx++] = center.z + off;
        gv[idx++] = r_col; gv[idx++] = c; gv[idx++] = c;
    }

    glBindVertexArray(r->grid_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->grid_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)vert_count * 6 * sizeof(float)), gv, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    free(gv);
    r->grid_vertex_count = vert_count;
}

int renderer_gl_init(GlRenderer *r) {
    memset(r, 0, sizeof(*r));
    r->show_grid = 1;
    r->transform = model_transform_identity();
    r->gizmo_mode = GIZMO_MOVE;
    r->scene_radius = 1.0f;

    r->pbr_program = build_program(PBR_VERT_SRC, PBR_FRAG_SRC);
    r->line_program = build_program(LINE_VERT_SRC, LINE_FRAG_SRC);
    if (!r->pbr_program || !r->line_program) return -1;

    glGenVertexArrays(1, &r->gizmo_vao);
    glGenBuffers(1, &r->gizmo_vbo);

    glGenVertexArrays(1, &r->grid_vao);
    glGenBuffers(1, &r->grid_vbo);
    rebuild_grid(r, vec3_make(0.0f, 0.0f, 0.0f), 2.0f, 0.0f);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    return 0;
}

int renderer_gl_upload_scene(GlRenderer *r, const GltfScene *scene) {
    clear_uploaded_scene(r);
    if (!scene || scene->total_primitives == 0) return -1;

    r->scene_center = scene->center;
    r->scene_bounds_min = scene->bounds_min;
    r->scene_radius = scene->radius;
    r->transform = model_transform_identity();
    rebuild_grid(r, scene->center, scene->radius, scene->bounds_min.y);

    /* Upload embedded/external glTF textures to GPU */
    if (scene->texture_count > 0) {
        r->texture_count = scene->texture_count;
        r->textures = (GLuint *)calloc(r->texture_count, sizeof(GLuint));
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (size_t i = 0; i < scene->texture_count; ++i) {
            const GltfTexture *tex = &scene->textures[i];
            if (!tex->rgba || tex->width <= 0 || tex->height <= 0) continue;
            GLuint id = 0;
            glGenTextures(1, &id);
            glBindTexture(GL_TEXTURE_2D, id);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex->width, tex->height, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, tex->rgba);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gl_wrap_from_gltf(tex->wrap_s));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gl_wrap_from_gltf(tex->wrap_t));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glGenerateMipmap(GL_TEXTURE_2D);
            r->textures[i] = id;
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    if (scene->material_count > 0) {
        r->material_count = scene->material_count;
        r->materials = (GltfMaterial *)malloc(r->material_count * sizeof(GltfMaterial));
        memcpy(r->materials, scene->materials, r->material_count * sizeof(GltfMaterial));
    }

    r->meshes = (GlDrawMesh *)calloc(scene->total_primitives, sizeof(GlDrawMesh));
    if (!r->meshes) return -1;

    size_t out_i = 0;
    for (size_t ni = 0; ni < scene->node_count; ++ni) {
        const GltfNode *node = &scene->nodes[ni];
        if (node->mesh_index < 0 || (size_t)node->mesh_index >= scene->mesh_count) continue;
        const GltfMesh *mesh = &scene->meshes[node->mesh_index];

        for (size_t pi = 0; pi < mesh->primitive_count; ++pi) {
            const GltfPrimitive *prim = &mesh->primitives[pi];
            if (!prim->vertices || !prim->indices || prim->index_count < 3) continue;

            GlDrawMesh *dm = &r->meshes[out_i++];
            dm->world_matrix = node->world_matrix;
            dm->material_index = prim->material_index;
            dm->index_count = (GLsizei)prim->index_count;

            glGenVertexArrays(1, &dm->vao);
            glGenBuffers(1, &dm->vbo);
            glGenBuffers(1, &dm->ebo);

            glBindVertexArray(dm->vao);
            glBindBuffer(GL_ARRAY_BUFFER, dm->vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(prim->vertex_count * sizeof(GltfVertex)),
                         prim->vertices, GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dm->ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(prim->index_count * sizeof(uint32_t)),
                         prim->indices, GL_STATIC_DRAW);

            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), (void *)offsetof(GltfVertex, pos));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), (void *)offsetof(GltfVertex, normal));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), (void *)offsetof(GltfVertex, uv));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), (void *)offsetof(GltfVertex, color));
            glEnableVertexAttribArray(3);
            glBindVertexArray(0);
        }
    }
    r->mesh_count = out_i;
    return 0;
}

void renderer_gl_draw(const GlRenderer *r, const OrbitCamera *cam, int width, int height) {
    if (width <= 0 || height <= 0) return;
    glViewport(0, 0, width, height);
    glClearColor(0.055f, 0.067f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Mat4 view = camera_view_matrix(cam);
    Mat4 proj = camera_proj_matrix(cam, (float)width / (float)height);
    Mat4 vp = mat4_mul(proj, view);
    Vec3 eye = camera_eye(cam);
    Mat4 model_xf = mat4_from_model_transform(r->transform, r->scene_center);

    if (r->show_grid) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glUseProgram(r->line_program);
        glUniformMatrix4fv(glGetUniformLocation(r->line_program, "uViewProj"), 1, GL_FALSE, vp.m);
        glBindVertexArray(r->grid_vao);
        glDrawArrays(GL_LINES, 0, r->grid_vertex_count);
    }

    glUseProgram(r->pbr_program);
    glUniformMatrix4fv(glGetUniformLocation(r->pbr_program, "uViewProj"), 1, GL_FALSE, vp.m);
    glUniform3f(glGetUniformLocation(r->pbr_program, "uCamPos"), eye.x, eye.y, eye.z);
    int mode = r->show_normals ? 2 : (r->wireframe ? 1 : 0);
    glUniform1i(glGetUniformLocation(r->pbr_program, "uMode"), mode);
    glUniform1i(glGetUniformLocation(r->pbr_program, "uBaseColorTex"), 0);
    glUniform1i(glGetUniformLocation(r->pbr_program, "uMRTex"), 1);
    glUniform1i(glGetUniformLocation(r->pbr_program, "uEmissiveTex"), 2);

    glPolygonMode(GL_FRONT_AND_BACK, r->wireframe ? GL_LINE : GL_FILL);

    GLint loc_model = glGetUniformLocation(r->pbr_program, "uModel");
    GLint loc_nmat  = glGetUniformLocation(r->pbr_program, "uNormalMat");
    GLint loc_base  = glGetUniformLocation(r->pbr_program, "uBaseColor");
    GLint loc_em    = glGetUniformLocation(r->pbr_program, "uEmissive");
    GLint loc_met   = glGetUniformLocation(r->pbr_program, "uMetallic");
    GLint loc_rgh   = glGetUniformLocation(r->pbr_program, "uRoughness");
    GLint loc_amask = glGetUniformLocation(r->pbr_program, "uAlphaMask");
    GLint loc_acut  = glGetUniformLocation(r->pbr_program, "uAlphaCutoff");
    GLint loc_uvoff = glGetUniformLocation(r->pbr_program, "uUvOffset");
    GLint loc_uvscl = glGetUniformLocation(r->pbr_program, "uUvScale");
    GLint loc_hbc   = glGetUniformLocation(r->pbr_program, "uHasBaseColorTex");
    GLint loc_hmr   = glGetUniformLocation(r->pbr_program, "uHasMRTex");
    GLint loc_hem   = glGetUniformLocation(r->pbr_program, "uHasEmissiveTex");

    for (size_t i = 0; i < r->mesh_count; ++i) {
        const GlDrawMesh *dm = &r->meshes[i];
        Mat4 world = mat4_mul(model_xf, dm->world_matrix);
        Mat4 norm_mat = mat4_normal_matrix(world);

        float base[4] = {0.8f, 0.82f, 0.86f, 1.0f};
        float em[3] = {0.0f, 0.0f, 0.0f};
        float metal = 0.05f, rough = 0.55f;
        int double_sided = 1, alpha_mask = 0;
        float alpha_cutoff = 0.5f;
        float uv_off[2] = {0.0f, 0.0f}, uv_scl[2] = {1.0f, 1.0f};
        int has_bc = 0, has_mr = 0, has_em = 0;

        if (dm->material_index >= 0 && (size_t)dm->material_index < r->material_count) {
            const GltfMaterial *m = &r->materials[dm->material_index];
            memcpy(base, m->base_color, sizeof(base));
            memcpy(em, m->emissive, sizeof(em));
            metal = m->metallic;
            rough = m->roughness;
            double_sided = m->double_sided;
            alpha_mask = m->alpha_mask;
            alpha_cutoff = m->alpha_cutoff;
            memcpy(uv_off, m->uv_offset, sizeof(uv_off));
            memcpy(uv_scl, m->uv_scale, sizeof(uv_scl));
            if (m->base_color_texture >= 0 && (size_t)m->base_color_texture < r->texture_count && r->textures[m->base_color_texture]) {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, r->textures[m->base_color_texture]);
                has_bc = 1;
            }
            if (m->metallic_roughness_texture >= 0 && (size_t)m->metallic_roughness_texture < r->texture_count && r->textures[m->metallic_roughness_texture]) {
                glActiveTexture(GL_TEXTURE0 + 1);
                glBindTexture(GL_TEXTURE_2D, r->textures[m->metallic_roughness_texture]);
                has_mr = 1;
            }
            if (m->emissive_texture >= 0 && (size_t)m->emissive_texture < r->texture_count && r->textures[m->emissive_texture]) {
                glActiveTexture(GL_TEXTURE0 + 2);
                glBindTexture(GL_TEXTURE_2D, r->textures[m->emissive_texture]);
                has_em = 1;
            }
        }
        if (double_sided || r->wireframe) glDisable(GL_CULL_FACE);
        else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }

        glUniformMatrix4fv(loc_model, 1, GL_FALSE, world.m);
        glUniformMatrix4fv(loc_nmat, 1, GL_FALSE, norm_mat.m);
        glUniform4f(loc_base, base[0], base[1], base[2], base[3]);
        glUniform3f(loc_em, em[0], em[1], em[2]);
        glUniform1f(loc_met, metal);
        glUniform1f(loc_rgh, rough);
        glUniform1i(loc_amask, alpha_mask);
        glUniform1f(loc_acut, alpha_cutoff);
        glUniform2f(loc_uvoff, uv_off[0], uv_off[1]);
        glUniform2f(loc_uvscl, uv_scl[0], uv_scl[1]);
        glUniform1i(loc_hbc, has_bc);
        glUniform1i(loc_hmr, has_mr);
        glUniform1i(loc_hem, has_em);

        glBindVertexArray(dm->vao);
        glDrawElements(GL_TRIANGLES, dm->index_count, GL_UNSIGNED_INT, NULL);
    }
    glBindVertexArray(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    draw_gizmo_gl(r, cam, vp);
}

void renderer_gl_destroy(GlRenderer *r) {
    clear_uploaded_scene(r);
    if (r->grid_vao) glDeleteVertexArrays(1, &r->grid_vao);
    if (r->grid_vbo) glDeleteBuffers(1, &r->grid_vbo);
    if (r->gizmo_vao) glDeleteVertexArrays(1, &r->gizmo_vao);
    if (r->gizmo_vbo) glDeleteBuffers(1, &r->gizmo_vbo);
    if (r->pbr_program) glDeleteProgram(r->pbr_program);
    if (r->line_program) glDeleteProgram(r->line_program);
    memset(r, 0, sizeof(*r));
}
