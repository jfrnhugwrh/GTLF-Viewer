#include "renderer_gl.h"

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
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "    vWorldPos = wp.xyz;\n"
    "    vNormal = normalize(mat3(uNormalMat) * aNormal);\n"
    "    vColor = aColor;\n"
    "    gl_Position = uViewProj * wp;\n"
    "}\n";

static const char *PBR_FRAG_SRC =
    "#version 330 core\n"
    "in vec3 vWorldPos;\n"
    "in vec3 vNormal;\n"
    "in vec4 vColor;\n"
    "out vec4 FragColor;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec4 uBaseColor;\n"
    "uniform vec3 uEmissive;\n"
    "uniform float uMetallic;\n"
    "uniform float uRoughness;\n"
    "uniform int uMode;\n" /* 0 = PBR, 1 = wireframe, 2 = normals */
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
    "    vec3 N = normalize(vNormal);\n"
    "    if (!gl_FrontFacing) N = -N;\n"
    "    if (uMode == 2) { FragColor = vec4(N * 0.5 + 0.5, 1.0); return; }\n"
    "    if (uMode == 1) { FragColor = vec4(0.22, 0.74, 0.97, 1.0); return; }\n"
    "    vec3 V = normalize(uCamPos - vWorldPos);\n"
    "    vec3 albedo = uBaseColor.rgb * vColor.rgb;\n"
    "    float metal = clamp(uMetallic, 0.0, 1.0);\n"
    "    float rough = clamp(uRoughness, 0.04, 1.0);\n"
    "    vec3 F0 = mix(vec3(0.04), albedo, metal);\n"
    "    vec3 color = vec3(0.0);\n"
    "    color += shadeDir(N, V, normalize(vec3(0.65, 0.85, 0.55)), vec3(3.1, 2.95, 2.75), albedo, metal, rough, F0);\n"
    "    color += shadeDir(N, V, normalize(vec3(-0.7, 0.35, -0.4)), vec3(0.85, 1.05, 1.35), albedo, metal, rough, F0);\n"
    "    color += shadeDir(N, V, normalize(vec3(0.1, 0.3, -0.9)), vec3(0.95, 1.05, 1.2), albedo, metal, rough, F0);\n"
    "    float hemi = N.y * 0.5 + 0.5;\n"
    "    vec3 ambient = mix(vec3(0.07, 0.08, 0.11), vec3(0.22, 0.26, 0.34), hemi) * albedo * (1.0 - metal * 0.45);\n"
    "    color += ambient + uEmissive;\n"
    "    /* ACES filmic tone map + gamma */\n"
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

static void clear_uploaded_scene(GlRenderer *r) {
    for (size_t i = 0; i < r->mesh_count; ++i) {
        glDeleteVertexArrays(1, &r->meshes[i].vao);
        glDeleteBuffers(1, &r->meshes[i].vbo);
        glDeleteBuffers(1, &r->meshes[i].ebo);
    }
    free(r->meshes);
    r->meshes = NULL;
    r->mesh_count = 0;
    free(r->materials);
    r->materials = NULL;
    r->material_count = 0;
}

int renderer_gl_init(GlRenderer *r) {
    memset(r, 0, sizeof(*r));
    r->show_grid = 1;

    r->pbr_program = build_program(PBR_VERT_SRC, PBR_FRAG_SRC);
    r->line_program = build_program(LINE_VERT_SRC, LINE_FRAG_SRC);
    if (!r->pbr_program || !r->line_program) return -1;

    /* Build reference floor grid (-10..10) */
    const int half = 10;
    const int line_count = (half * 2 + 1) * 2;
    const int vert_count = line_count * 2;
    float *gv = (float *)malloc((size_t)vert_count * 6 * sizeof(float));
    if (!gv) return -1;
    int idx = 0;
    for (int i = -half; i <= half; ++i) {
        float c = (i == 0) ? 0.35f : 0.16f;
        float r_col = (i == 0) ? 0.55f : c;
        float b_col = (i == 0) ? 0.65f : c;
        /* Z line */
        gv[idx++] = (float)i; gv[idx++] = 0.0f; gv[idx++] = -(float)half;
        gv[idx++] = c; gv[idx++] = c; gv[idx++] = b_col;
        gv[idx++] = (float)i; gv[idx++] = 0.0f; gv[idx++] =  (float)half;
        gv[idx++] = c; gv[idx++] = c; gv[idx++] = b_col;
        /* X line */
        gv[idx++] = -(float)half; gv[idx++] = 0.0f; gv[idx++] = (float)i;
        gv[idx++] = r_col; gv[idx++] = c; gv[idx++] = c;
        gv[idx++] =  (float)half; gv[idx++] = 0.0f; gv[idx++] = (float)i;
        gv[idx++] = r_col; gv[idx++] = c; gv[idx++] = c;
    }

    glGenVertexArrays(1, &r->grid_vao);
    glGenBuffers(1, &r->grid_vbo);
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

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    return 0;
}

int renderer_gl_upload_scene(GlRenderer *r, const GltfScene *scene) {
    clear_uploaded_scene(r);
    if (!scene || scene->total_primitives == 0) return -1;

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
        Mat4 norm_mat = mat4_normal_matrix(node->world_matrix);

        for (size_t pi = 0; pi < mesh->primitive_count; ++pi) {
            const GltfPrimitive *prim = &mesh->primitives[pi];
            if (!prim->vertices || !prim->indices || prim->index_count < 3) continue;

            GlDrawMesh *dm = &r->meshes[out_i++];
            dm->world_matrix = node->world_matrix;
            dm->normal_matrix = norm_mat;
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

    glPolygonMode(GL_FRONT_AND_BACK, r->wireframe ? GL_LINE : GL_FILL);

    GLint loc_model = glGetUniformLocation(r->pbr_program, "uModel");
    GLint loc_nmat  = glGetUniformLocation(r->pbr_program, "uNormalMat");
    GLint loc_base  = glGetUniformLocation(r->pbr_program, "uBaseColor");
    GLint loc_em    = glGetUniformLocation(r->pbr_program, "uEmissive");
    GLint loc_met   = glGetUniformLocation(r->pbr_program, "uMetallic");
    GLint loc_rgh   = glGetUniformLocation(r->pbr_program, "uRoughness");

    for (size_t i = 0; i < r->mesh_count; ++i) {
        const GlDrawMesh *dm = &r->meshes[i];
        float base[4] = {0.8f, 0.82f, 0.86f, 1.0f};
        float em[3] = {0.0f, 0.0f, 0.0f};
        float metal = 0.05f, rough = 0.55f;
        int double_sided = 1;

        if (dm->material_index >= 0 && (size_t)dm->material_index < r->material_count) {
            const GltfMaterial *m = &r->materials[dm->material_index];
            memcpy(base, m->base_color, sizeof(base));
            memcpy(em, m->emissive, sizeof(em));
            metal = m->metallic;
            rough = m->roughness;
            double_sided = m->double_sided;
        }
        if (double_sided || r->wireframe) glDisable(GL_CULL_FACE);
        else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }

        glUniformMatrix4fv(loc_model, 1, GL_FALSE, dm->world_matrix.m);
        glUniformMatrix4fv(loc_nmat, 1, GL_FALSE, dm->normal_matrix.m);
        glUniform4f(loc_base, base[0], base[1], base[2], base[3]);
        glUniform3f(loc_em, em[0], em[1], em[2]);
        glUniform1f(loc_met, metal);
        glUniform1f(loc_rgh, rough);

        glBindVertexArray(dm->vao);
        glDrawElements(GL_TRIANGLES, dm->index_count, GL_UNSIGNED_INT, NULL);
    }
    glBindVertexArray(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void renderer_gl_destroy(GlRenderer *r) {
    clear_uploaded_scene(r);
    if (r->grid_vao) glDeleteVertexArrays(1, &r->grid_vao);
    if (r->grid_vbo) glDeleteBuffers(1, &r->grid_vbo);
    if (r->pbr_program) glDeleteProgram(r->pbr_program);
    if (r->line_program) glDeleteProgram(r->line_program);
    memset(r, 0, sizeof(*r));
}
