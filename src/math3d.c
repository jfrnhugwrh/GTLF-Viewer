#include "math3d.h"

#include <string.h>

Mat4 mat4_identity(void) {
    Mat4 r;
    memset(r.m, 0, sizeof(r.m));
    r.m[0] = 1.0f;
    r.m[5] = 1.0f;
    r.m[10] = 1.0f;
    r.m[15] = 1.0f;
    return r;
}

Mat4 mat4_mul(Mat4 a, Mat4 b) {
    Mat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            }
            r.m[col * 4 + row] = sum;
        }
    }
    return r;
}

Mat4 mat4_translate(Vec3 t) {
    Mat4 r = mat4_identity();
    r.m[12] = t.x;
    r.m[13] = t.y;
    r.m[14] = t.z;
    return r;
}

Mat4 mat4_scale(Vec3 s) {
    Mat4 r = mat4_identity();
    r.m[0] = s.x;
    r.m[5] = s.y;
    r.m[10] = s.z;
    return r;
}

Mat4 mat4_from_quat(Vec4 q) {
    float len = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len < 1e-8f) {
        return mat4_identity();
    }
    float x = q.x / len;
    float y = q.y / len;
    float z = q.z / len;
    float w = q.w / len;

    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, yz = y * z;
    float wx = w * x, wy = w * y, wz = w * z;

    Mat4 r = mat4_identity();
    r.m[0] = 1.0f - 2.0f * (yy + zz);
    r.m[1] = 2.0f * (xy + wz);
    r.m[2] = 2.0f * (xz - wy);

    r.m[4] = 2.0f * (xy - wz);
    r.m[5] = 1.0f - 2.0f * (xx + zz);
    r.m[6] = 2.0f * (yz + wx);

    r.m[8] = 2.0f * (xz + wy);
    r.m[9] = 2.0f * (yz - wx);
    r.m[10] = 1.0f - 2.0f * (xx + yy);
    return r;
}

Mat4 mat4_from_trs(Vec3 t, Vec4 r, Vec3 s) {
    return mat4_mul(mat4_translate(t), mat4_mul(mat4_from_quat(r), mat4_scale(s)));
}

Mat4 mat4_perspective(float fov_rad, float aspect, float znear, float zfar) {
    Mat4 r;
    memset(r.m, 0, sizeof(r.m));
    float f = 1.0f / tanf(fov_rad * 0.5f);
    if (aspect < 1e-6f) aspect = 1.0f;
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (zfar + znear) / (znear - zfar);
    r.m[11] = -1.0f;
    r.m[14] = (2.0f * zfar * znear) / (znear - zfar);
    return r;
}

Mat4 mat4_look_at(Vec3 eye, Vec3 target, Vec3 up) {
    Vec3 f = vec3_normalize(vec3_sub(target, eye));
    Vec3 s = vec3_cross(f, up);
    if (vec3_len(s) < 1e-6f) {
        s = vec3_cross(f, vec3_make(0.0f, 0.0f, 1.0f));
    }
    s = vec3_normalize(s);
    Vec3 u = vec3_cross(s, f);

    Mat4 r = mat4_identity();
    r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;
    r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -vec3_dot(s, eye);
    r.m[13] = -vec3_dot(u, eye);
    r.m[14] = vec3_dot(f, eye);
    return r;
}

/* Inverse transpose of the upper-left 3x3 for transforming normals safely */
Mat4 mat4_normal_matrix(Mat4 m) {
    float a00 = m.m[0], a01 = m.m[4], a02 = m.m[8];
    float a10 = m.m[1], a11 = m.m[5], a12 = m.m[9];
    float a20 = m.m[2], a21 = m.m[6], a22 = m.m[10];

    float c00 =  (a11 * a22 - a12 * a21);
    float c01 = -(a10 * a22 - a12 * a20);
    float c02 =  (a10 * a21 - a11 * a20);
    float c10 = -(a01 * a22 - a02 * a21);
    float c11 =  (a00 * a22 - a02 * a20);
    float c12 = -(a00 * a21 - a01 * a20);
    float c20 =  (a01 * a12 - a02 * a11);
    float c21 = -(a00 * a12 - a02 * a10);
    float c22 =  (a00 * a11 - a01 * a10);

    float det = a00 * c00 + a01 * c01 + a02 * c02;
    Mat4 r = mat4_identity();
    if (fabsf(det) < 1e-10f) {
        return r;
    }
    float inv = 1.0f / det;
    /* Cofactor matrix divided by det IS (A^-1)^T in row-major, store into column-major */
    r.m[0] = c00 * inv; r.m[4] = c01 * inv; r.m[8]  = c02 * inv;
    r.m[1] = c10 * inv; r.m[5] = c11 * inv; r.m[9]  = c12 * inv;
    r.m[2] = c20 * inv; r.m[6] = c21 * inv; r.m[10] = c22 * inv;
    return r;
}

Vec4 mat4_mul_vec4(Mat4 m, Vec4 v) {
    Vec4 r;
    r.x = m.m[0] * v.x + m.m[4] * v.y + m.m[8]  * v.z + m.m[12] * v.w;
    r.y = m.m[1] * v.x + m.m[5] * v.y + m.m[9]  * v.z + m.m[13] * v.w;
    r.z = m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w;
    r.w = m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w;
    return r;
}

Vec3 mat4_transform_point(Mat4 m, Vec3 p) {
    Vec4 v = {p.x, p.y, p.z, 1.0f};
    Vec4 r = mat4_mul_vec4(m, v);
    if (fabsf(r.w) > 1e-8f && fabsf(r.w - 1.0f) > 1e-6f) {
        return vec3_make(r.x / r.w, r.y / r.w, r.z / r.w);
    }
    return vec3_make(r.x, r.y, r.z);
}

Vec3 mat4_transform_dir(Mat4 m, Vec3 d) {
    Vec3 r;
    r.x = m.m[0] * d.x + m.m[4] * d.y + m.m[8]  * d.z;
    r.y = m.m[1] * d.x + m.m[5] * d.y + m.m[9]  * d.z;
    r.z = m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z;
    return r;
}

Mat4 mat4_rotate_x(float rad) {
    Mat4 r = mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    r.m[5] = c;  r.m[9]  = -s;
    r.m[6] = s;  r.m[10] =  c;
    return r;
}

Mat4 mat4_rotate_y(float rad) {
    Mat4 r = mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    r.m[0] =  c; r.m[8]  = s;
    r.m[2] = -s; r.m[10] = c;
    return r;
}

Mat4 mat4_rotate_z(float rad) {
    Mat4 r = mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    r.m[0] = c; r.m[4] = -s;
    r.m[1] = s; r.m[5] =  c;
    return r;
}

ModelTransform model_transform_identity(void) {
    ModelTransform xf;
    xf.position = vec3_make(0.0f, 0.0f, 0.0f);
    xf.rotation = vec3_make(0.0f, 0.0f, 0.0f);
    xf.scale = vec3_make(1.0f, 1.0f, 1.0f);
    return xf;
}

Mat4 mat4_from_model_transform(ModelTransform xf, Vec3 pivot) {
    float deg2rad = (float)(M_PI / 180.0);
    Mat4 rx = mat4_rotate_x(xf.rotation.x * deg2rad);
    Mat4 ry = mat4_rotate_y(xf.rotation.y * deg2rad);
    Mat4 rz = mat4_rotate_z(xf.rotation.z * deg2rad);
    Vec3 sc = vec3_make(
        fabsf(xf.scale.x) < 0.01f ? 0.01f : xf.scale.x,
        fabsf(xf.scale.y) < 0.01f ? 0.01f : xf.scale.y,
        fabsf(xf.scale.z) < 0.01f ? 0.01f : xf.scale.z
    );
    Mat4 rot = mat4_mul(rz, mat4_mul(ry, rx));
    Mat4 t_to_origin = mat4_translate(vec3_scale(pivot, -1.0f));
    Mat4 t_back = mat4_translate(vec3_add(pivot, xf.position));
    return mat4_mul(t_back, mat4_mul(rot, mat4_mul(mat4_scale(sc), t_to_origin)));
}
