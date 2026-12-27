#ifndef RENDERER_GL_H
#define RENDERER_GL_H

#include "camera.h"
#include "gl_loader.h"
#include "gltf.h"
#include "math3d.h"

typedef struct {
    GLuint vao;
    GLuint vbo;
    GLuint ebo;
    GLsizei index_count;
    int material_index;
    Mat4 world_matrix;
} GlDrawMesh;

typedef struct {
    GLuint pbr_program;
    GLuint line_program;
    GLuint grid_vao;
    GLuint grid_vbo;
    GLsizei grid_vertex_count;

    GLuint gizmo_vao;
    GLuint gizmo_vbo;

    GlDrawMesh *meshes;
    size_t mesh_count;
    GLuint *textures;
    size_t texture_count;
    GltfMaterial *materials;
    size_t material_count;
    Vec3 scene_center;
    Vec3 scene_bounds_min;
    float scene_radius;

    int wireframe;
    int show_normals;
    int show_grid;
    ModelTransform transform;
    GizmoMode gizmo_mode;
    GizmoAxis active_axis;
} GlRenderer;

int   renderer_gl_init(GlRenderer *r);
int   renderer_gl_upload_scene(GlRenderer *r, const GltfScene *scene);
void  renderer_gl_draw(const GlRenderer *r, const OrbitCamera *cam, int width, int height);
void  renderer_gl_destroy(GlRenderer *r);
float renderer_gl_gizmo_size(const OrbitCamera *cam);
Vec3  renderer_gl_gizmo_origin(const GlRenderer *r);

#endif
