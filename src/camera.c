#include "camera.h"

void camera_fit_bounds(OrbitCamera *cam, Vec3 center, float radius) {
    cam->target = center;
    cam->radius = radius < 0.05f ? 1.0f : radius;
    cam->yaw = 35.0f * (float)(M_PI / 180.0);
    cam->pitch = 22.0f * (float)(M_PI / 180.0);
    cam->fov_deg = 42.0f;
    cam->distance = cam->radius * 2.7f;
}

void camera_orbit(OrbitCamera *cam, float delta_yaw, float delta_pitch) {
    cam->yaw += delta_yaw;
    cam->pitch = clampf(cam->pitch + delta_pitch, -1.45f, 1.45f);
}

void camera_zoom(OrbitCamera *cam, float factor) {
    float min_d = cam->radius * 0.6f;
    float max_d = cam->radius * 10.0f;
    cam->distance = clampf(cam->distance * factor, min_d, max_d);
}

void camera_pan(OrbitCamera *cam, float dx, float dy) {
    Vec3 eye = camera_eye(cam);
    Vec3 forward = vec3_normalize(vec3_sub(cam->target, eye));
    Vec3 right = vec3_normalize(vec3_cross(forward, vec3_make(0.0f, 1.0f, 0.0f)));
    Vec3 up = vec3_normalize(vec3_cross(right, forward));
    float scale = cam->distance * 0.0018f;
    cam->target = vec3_add(cam->target, vec3_scale(right, -dx * scale));
    cam->target = vec3_add(cam->target, vec3_scale(up, dy * scale));
}

Vec3 camera_eye(const OrbitCamera *cam) {
    float cp = cosf(cam->pitch);
    float sp = sinf(cam->pitch);
    float sy = sinf(cam->yaw);
    float cy = cosf(cam->yaw);
    return vec3_make(
        cam->target.x + cam->distance * cp * sy,
        cam->target.y + cam->distance * sp,
        cam->target.z + cam->distance * cp * cy
    );
}

Mat4 camera_view_matrix(const OrbitCamera *cam) {
    return mat4_look_at(camera_eye(cam), cam->target, vec3_make(0.0f, 1.0f, 0.0f));
}

Mat4 camera_proj_matrix(const OrbitCamera *cam, float aspect) {
    float znear = cam->radius * 0.02f;
    float zfar = cam->radius * 80.0f;
    if (znear < 0.01f) znear = 0.01f;
    if (zfar < 10.0f) zfar = 10.0f;
    return mat4_perspective(cam->fov_deg * (float)(M_PI / 180.0), aspect, znear, zfar);
}
