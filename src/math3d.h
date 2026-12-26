#ifndef MATH3D_H
#define MATH3D_H

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    float x, y, z, w;
} Vec4;

/* Column-major 4x4 matrix (matches OpenGL & glTF layout) */
typedef struct {
    float m[16];
} Mat4;

static inline Vec3 vec3_make(float x, float y, float z) {
    Vec3 v = {x, y, z};
    return v;
}

static inline Vec3 vec3_add(Vec3 a, Vec3 b) {
    return vec3_make(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline Vec3 vec3_sub(Vec3 a, Vec3 b) {
    return vec3_make(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline Vec3 vec3_scale(Vec3 a, float s) {
    return vec3_make(a.x * s, a.y * s, a.z * s);
}

static inline float vec3_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
    return vec3_make(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

static inline float vec3_len(Vec3 a) {
    return sqrtf(vec3_dot(a, a));
}

static inline Vec3 vec3_normalize(Vec3 a) {
    float len = vec3_len(a);
    if (len < 1e-8f) {
        return vec3_make(0.0f, 1.0f, 0.0f);
    }
    return vec3_scale(a, 1.0f / len);
}

static inline Vec3 vec3_min(Vec3 a, Vec3 b) {
    return vec3_make(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z);
}

static inline Vec3 vec3_max(Vec3 a, Vec3 b) {
    return vec3_make(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

Mat4 mat4_identity(void);
Mat4 mat4_mul(Mat4 a, Mat4 b);
Mat4 mat4_translate(Vec3 t);
Mat4 mat4_scale(Vec3 s);
Mat4 mat4_from_quat(Vec4 q);
Mat4 mat4_from_trs(Vec3 t, Vec4 r, Vec3 s);
Mat4 mat4_perspective(float fov_rad, float aspect, float znear, float zfar);
Mat4 mat4_look_at(Vec3 eye, Vec3 target, Vec3 up);
Mat4 mat4_normal_matrix(Mat4 m);
Vec4 mat4_mul_vec4(Mat4 m, Vec4 v);
Vec3 mat4_transform_point(Mat4 m, Vec3 p);
Vec3 mat4_transform_dir(Mat4 m, Vec3 d);

#endif
