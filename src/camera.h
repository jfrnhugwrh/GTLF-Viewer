#ifndef CAMERA_H
#define CAMERA_H

#include "math3d.h"

typedef struct {
    Vec3 target;
    float yaw;      /* radians */
    float pitch;    /* radians */
    float distance;
    float radius;
    float fov_deg;
} OrbitCamera;

void camera_fit_bounds(OrbitCamera *cam, Vec3 center, float radius);
void camera_orbit(OrbitCamera *cam, float delta_yaw, float delta_pitch);
void camera_zoom(OrbitCamera *cam, float factor);
void camera_pan(OrbitCamera *cam, float dx, float dy);
Vec3 camera_eye(const OrbitCamera *cam);
Mat4 camera_view_matrix(const OrbitCamera *cam);
Mat4 camera_proj_matrix(const OrbitCamera *cam, float aspect);

#endif
