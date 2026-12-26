#ifndef GLTF_H
#define GLTF_H

#include "math3d.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    float pos[3];
    float normal[3];
    float uv[2];
    float color[4];
} GltfVertex;

typedef struct {
    char name[128];
    float base_color[4];
    float emissive[3];
    float metallic;
    float roughness;
    int double_sided;
} GltfMaterial;

typedef struct {
    GltfVertex *vertices;
    size_t vertex_count;
    uint32_t *indices;
    size_t index_count;
    int material_index; /* -1 for default */
    int has_normals;
    int has_colors;
} GltfPrimitive;

typedef struct {
    char name[128];
    GltfPrimitive *primitives;
    size_t primitive_count;
} GltfMesh;

typedef struct {
    char name[128];
    int mesh_index; /* -1 if transform/group node */
    int parent_index;
    int *children;
    size_t child_count;
    Mat4 local_matrix;
    Mat4 world_matrix;
} GltfNode;

typedef struct {
    char version[32];
    char generator[128];
    char format[32]; /* "glTF 2.0" or "GLB 2.0" */

    GltfMaterial *materials;
    size_t material_count;

    GltfMesh *meshes;
    size_t mesh_count;

    GltfNode *nodes;
    size_t node_count;

    Vec3 bounds_min;
    Vec3 bounds_max;
    Vec3 center;
    float radius;

    size_t total_vertices;
    size_t total_triangles;
    size_t total_primitives;
} GltfScene;

/* Loads a .gltf (JSON + external/base64 .bin) or binary .glb file. Returns 0 on success. */
int gltf_load_file(const char *path, GltfScene *out_scene, char *err_buf, size_t err_cap);

/* Frees all dynamically allocated memory inside a GltfScene. */
void gltf_free(GltfScene *scene);

/* Prints scene metadata and hierarchy summary to stdout. */
void gltf_dump_info(const GltfScene *scene);

#endif
