#ifndef SOFTWARE_RENDERER_H
#define SOFTWARE_RENDERER_H

#include "camera.h"
#include "gltf.h"
#include "math3d.h"

#include <stddef.h>
#include <stdint.h>

typedef enum {
    SW_MODE_PBR = 0,
    SW_MODE_WIREFRAME = 1,
    SW_MODE_NORMALS = 2,
    SW_MODE_FLAT = 3
} SwRenderMode;

/*
 * Renders the glTF scene (with embedded textures, model transform, and 3D gizmo)
 * into a 24-bit BMP image buffer in memory. Caller must free *out_bmp.
 */
int sw_render_scene_bmp(
    const GltfScene *scene,
    const OrbitCamera *cam,
    int width,
    int height,
    SwRenderMode mode,
    int show_grid,
    ModelTransform transform,
    GizmoMode gizmo_mode,
    GizmoAxis active_axis,
    uint8_t **out_bmp,
    size_t *out_bmp_size
);

/* Encodes an RGBA8 image into a 24-bit uncompressed BMP buffer (used for texture thumbnails). */
int sw_encode_rgba_bmp(const uint8_t *rgba, int width, int height, uint8_t **out_bmp, size_t *out_bmp_size);

#endif
