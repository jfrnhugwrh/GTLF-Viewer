#ifndef RENDERER_GL_H
#define RENDERER_GL_H

#include "camera.h"
#include "gl_loader.h"
#include "gltf.h"

typedef struct {
    GLuint vao;
    GLuint vbo;
    GLuint ebo;
    GLsizei index_count;
    int material_index;
    Mat4 world_matrix;
    Mat4 normal_matrix;
} GlDrawMesh;

typedef struct {
    GLuint pbr_program;
    GLuint line_program;
    GLuint grid_vao;
    GLuint grid_vbo;
    GLsizei grid_vertex_count;

    GlDrawMesh *meshes;
    size_t mesh_count;
    GltfMaterial *materials;
    size_t material_count;

    int wireframe;
    int show_normals;
    int show_grid;
} GlRenderer;

int  renderer_gl_init(GlRenderer *r);
int  renderer_gl_upload_scene(GlRenderer *r, const GltfScene *scene);
void renderer_gl_draw(const GlRenderer *r, const OrbitCamera *cam, int width, int height);
void renderer_gl_destroy(GlRenderer *r);

#endif
