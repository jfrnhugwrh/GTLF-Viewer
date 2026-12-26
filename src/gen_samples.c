#include "base64.h"
#include "math3d.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} ByteBuf;

static void bb_init(ByteBuf *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void bb_append(ByteBuf *b, const void *src, size_t n) {
    if (b->len + n > b->cap) {
        size_t ncap = b->cap ? b->cap * 2 : 1024;
        while (ncap < b->len + n) ncap *= 2;
        b->data = (uint8_t *)realloc(b->data, ncap);
        b->cap = ncap;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void bb_align4(ByteBuf *b) {
    uint8_t zero = 0;
    while (b->len % 4 != 0) bb_append(b, &zero, 1);
}

static void bb_free(ByteBuf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

typedef struct {
    float p[3];
    float n[3];
} SimpleVert;

typedef struct {
    SimpleVert *verts;
    size_t vcount;
    size_t vcap;
    uint16_t *inds;
    size_t icount;
    size_t icap;
} MeshBuild;

static void mb_init(MeshBuild *m) { memset(m, 0, sizeof(*m)); }
static void mb_free(MeshBuild *m) { free(m->verts); free(m->inds); memset(m, 0, sizeof(*m)); }

static uint16_t mb_add_vert(MeshBuild *m, Vec3 p, Vec3 n) {
    if (m->vcount == m->vcap) {
        m->vcap = m->vcap ? m->vcap * 2 : 64;
        m->verts = (SimpleVert *)realloc(m->verts, m->vcap * sizeof(SimpleVert));
    }
    SimpleVert *v = &m->verts[m->vcount];
    v->p[0] = p.x; v->p[1] = p.y; v->p[2] = p.z;
    v->n[0] = n.x; v->n[1] = n.y; v->n[2] = n.z;
    return (uint16_t)(m->vcount++);
}

static void mb_add_tri(MeshBuild *m, uint16_t a, uint16_t b, uint16_t c) {
    if (m->icount + 3 > m->icap) {
        m->icap = m->icap ? m->icap * 2 : 128;
        m->inds = (uint16_t *)realloc(m->inds, m->icap * sizeof(uint16_t));
    }
    m->inds[m->icount++] = a;
    m->inds[m->icount++] = b;
    m->inds[m->icount++] = c;
}

static void build_box(MeshBuild *m, float hx, float hy, float hz) {
    const Vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}
    };
    const float faces[6][4][3] = {
        {{-hx,-hy, hz}, { hx,-hy, hz}, { hx, hy, hz}, {-hx, hy, hz}},
        {{ hx,-hy,-hz}, {-hx,-hy,-hz}, {-hx, hy,-hz}, { hx, hy,-hz}},
        {{ hx,-hy, hz}, { hx,-hy,-hz}, { hx, hy,-hz}, { hx, hy, hz}},
        {{-hx,-hy,-hz}, {-hx,-hy, hz}, {-hx, hy, hz}, {-hx, hy,-hz}},
        {{-hx, hy, hz}, { hx, hy, hz}, { hx, hy,-hz}, {-hx, hy,-hz}},
        {{-hx,-hy,-hz}, { hx,-hy,-hz}, { hx,-hy, hz}, {-hx,-hy, hz}}
    };
    for (int f = 0; f < 6; ++f) {
        uint16_t i0 = mb_add_vert(m, vec3_make(faces[f][0][0], faces[f][0][1], faces[f][0][2]), normals[f]);
        uint16_t i1 = mb_add_vert(m, vec3_make(faces[f][1][0], faces[f][1][1], faces[f][1][2]), normals[f]);
        uint16_t i2 = mb_add_vert(m, vec3_make(faces[f][2][0], faces[f][2][1], faces[f][2][2]), normals[f]);
        uint16_t i3 = mb_add_vert(m, vec3_make(faces[f][3][0], faces[f][3][1], faces[f][3][2]), normals[f]);
        mb_add_tri(m, i0, i1, i2);
        mb_add_tri(m, i0, i2, i3);
    }
}

static void build_cylinder(MeshBuild *m, float radius, float height, int segs) {
    float hy = height * 0.5f;
    for (int i = 0; i < segs; ++i) {
        float a0 = (float)i / (float)segs * 2.0f * (float)M_PI;
        float a1 = (float)(i + 1) / (float)segs * 2.0f * (float)M_PI;
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        Vec3 n0 = vec3_make(c0, 0, s0);
        Vec3 n1 = vec3_make(c1, 0, s1);
        uint16_t b0 = mb_add_vert(m, vec3_make(c0 * radius, -hy, s0 * radius), n0);
        uint16_t b1 = mb_add_vert(m, vec3_make(c1 * radius, -hy, s1 * radius), n1);
        uint16_t t1 = mb_add_vert(m, vec3_make(c1 * radius,  hy, s1 * radius), n1);
        uint16_t t0 = mb_add_vert(m, vec3_make(c0 * radius,  hy, s0 * radius), n0);
        mb_add_tri(m, b0, b1, t1);
        mb_add_tri(m, b0, t1, t0);
        /* top cap */
        uint16_t tc = mb_add_vert(m, vec3_make(0, hy, 0), vec3_make(0, 1, 0));
        uint16_t tp0 = mb_add_vert(m, vec3_make(c0 * radius, hy, s0 * radius), vec3_make(0, 1, 0));
        uint16_t tp1 = mb_add_vert(m, vec3_make(c1 * radius, hy, s1 * radius), vec3_make(0, 1, 0));
        mb_add_tri(m, tc, tp1, tp0);
        /* bottom cap */
        uint16_t bc = mb_add_vert(m, vec3_make(0, -hy, 0), vec3_make(0, -1, 0));
        uint16_t bp0 = mb_add_vert(m, vec3_make(c0 * radius, -hy, s0 * radius), vec3_make(0, -1, 0));
        uint16_t bp1 = mb_add_vert(m, vec3_make(c1 * radius, -hy, s1 * radius), vec3_make(0, -1, 0));
        mb_add_tri(m, bc, bp0, bp1);
    }
}

static void build_sphere(MeshBuild *m, float radius, int stacks, int slices) {
    for (int st = 0; st <= stacks; ++st) {
        float phi = (float)st / (float)stacks * (float)M_PI;
        float sp = sinf(phi), cp = cosf(phi);
        for (int sl = 0; sl <= slices; ++sl) {
            float theta = (float)sl / (float)slices * 2.0f * (float)M_PI;
            float ct = cosf(theta), stt = sinf(theta);
            Vec3 n = vec3_make(sp * ct, cp, sp * stt);
            mb_add_vert(m, vec3_scale(n, radius), n);
        }
    }
    int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            uint16_t a = (uint16_t)(st * stride + sl);
            uint16_t b = (uint16_t)(a + stride);
            uint16_t c = (uint16_t)(b + 1);
            uint16_t d = (uint16_t)(a + 1);
            mb_add_tri(m, a, b, d);
            mb_add_tri(m, d, b, c);
        }
    }
}

static Vec3 knot_pos(float t) {
    float x = sinf(t) + 2.0f * sinf(2.0f * t);
    float y = -sinf(3.0f * t) * 1.15f;
    float z = cosf(t) - 2.0f * cosf(2.0f * t);
    return vec3_scale(vec3_make(x, y, z), 0.5f);
}

static void build_torus_knot(MeshBuild *m, int tubular, int radial, float tube_r) {
    for (int i = 0; i <= tubular; ++i) {
        float t = (float)i / (float)tubular * 2.0f * (float)M_PI;
        Vec3 p = knot_pos(t);
        Vec3 p2 = knot_pos(t + 0.01f);
        Vec3 T = vec3_normalize(vec3_sub(p2, p));
        Vec3 up = vec3_make(0, 1, 0);
        Vec3 B = vec3_normalize(vec3_cross(T, up));
        Vec3 N = vec3_normalize(vec3_cross(B, T));
        for (int j = 0; j <= radial; ++j) {
            float a = (float)j / (float)radial * 2.0f * (float)M_PI;
            float ca = cosf(a), sa = sinf(a);
            Vec3 n = vec3_normalize(vec3_add(vec3_scale(N, ca), vec3_scale(B, sa)));
            Vec3 v = vec3_add(p, vec3_scale(n, tube_r));
            mb_add_vert(m, v, n);
        }
    }
    int stride = radial + 1;
    for (int i = 0; i < tubular; ++i) {
        for (int j = 0; j < radial; ++j) {
            uint16_t a = (uint16_t)(i * stride + j);
            uint16_t b = (uint16_t)(a + stride);
            uint16_t c = (uint16_t)(b + 1);
            uint16_t d = (uint16_t)(a + 1);
            mb_add_tri(m, a, b, d);
            mb_add_tri(m, d, b, c);
        }
    }
}

static void append_mesh_to_bin(
    const MeshBuild *m, ByteBuf *bin,
    size_t *bv_pos_off, size_t *bv_pos_len,
    size_t *bv_nrm_off, size_t *bv_nrm_len,
    size_t *bv_ind_off, size_t *bv_ind_len,
    Vec3 *bmin, Vec3 *bmax
) {
    bb_align4(bin);
    *bv_pos_off = bin->len;
    for (size_t i = 0; i < m->vcount; ++i) {
        Vec3 p = vec3_make(m->verts[i].p[0], m->verts[i].p[1], m->verts[i].p[2]);
        if (i == 0) *bmin = *bmax = p;
        else { *bmin = vec3_min(*bmin, p); *bmax = vec3_max(*bmax, p); }
        bb_append(bin, m->verts[i].p, sizeof(float) * 3);
    }
    *bv_pos_len = m->vcount * sizeof(float) * 3;

    bb_align4(bin);
    *bv_nrm_off = bin->len;
    for (size_t i = 0; i < m->vcount; ++i) {
        bb_append(bin, m->verts[i].n, sizeof(float) * 3);
    }
    *bv_nrm_len = m->vcount * sizeof(float) * 3;

    bb_align4(bin);
    *bv_ind_off = bin->len;
    bb_append(bin, m->inds, m->icount * sizeof(uint16_t));
    *bv_ind_len = m->icount * sizeof(uint16_t);
    bb_align4(bin);
}

static void write_file(const char *path, const void *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        fprintf(stderr, "Cannot write %s\n", path);
        return;
    }
    fwrite(data, 1, len, fp);
    fclose(fp);
    printf("Generated %s (%zu bytes)\n", path, len);
}

static void write_glb(const char *path, const char *json_str, const ByteBuf *bin) {
    size_t jlen = strlen(json_str);
    size_t jpad = (4 - (jlen % 4)) % 4;
    size_t bpad = (4 - (bin->len % 4)) % 4;
    uint32_t jchunk = (uint32_t)(jlen + jpad);
    uint32_t bchunk = (uint32_t)(bin->len + bpad);
    uint32_t total = 12 + 8 + jchunk + 8 + bchunk;

    ByteBuf out;
    bb_init(&out);
    uint32_t hdr[3] = {0x46546C67U, 2U, total};
    bb_append(&out, hdr, sizeof(hdr));
    uint32_t jhdr[2] = {jchunk, 0x4E4F534AU};
    bb_append(&out, jhdr, sizeof(jhdr));
    bb_append(&out, json_str, jlen);
    for (size_t i = 0; i < jpad; ++i) bb_append(&out, " ", 1);
    uint32_t bhdr[2] = {bchunk, 0x004E4942U};
    bb_append(&out, bhdr, sizeof(bhdr));
    bb_append(&out, bin->data, bin->len);
    uint8_t zero = 0;
    for (size_t i = 0; i < bpad; ++i) bb_append(&out, &zero, 1);

    write_file(path, out.data, out.len);
    bb_free(&out);
}

static void gen_torus_knot_glb(const char *dir) {
    MeshBuild m; mb_init(&m);
    build_torus_knot(&m, 96, 20, 0.24f);

    ByteBuf bin; bb_init(&bin);
    size_t po, pl, no, nl, io, il;
    Vec3 bmin, bmax;
    append_mesh_to_bin(&m, &bin, &po, &pl, &no, &nl, &io, &il, &bmin, &bmax);

    char json[2048];
    snprintf(json, sizeof(json),
        "{"
        "\"asset\":{\"version\":\"2.0\",\"generator\":\"pure-c-gltf-gen\"},"
        "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"name\":\"Trefoil_Knot\",\"mesh\":0}],"
        "\"materials\":[{\"name\":\"Brushed_Copper\",\"pbrMetallicRoughness\":"
        "{\"baseColorFactor\":[0.92,0.56,0.34,1.0],\"metallicFactor\":0.92,\"roughnessFactor\":0.24}}],"
        "\"meshes\":[{\"name\":\"Knot_Mesh\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":0}]}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}"
        "],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.4f,%.4f,%.4f],\"max\":[%.4f,%.4f,%.4f]},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5123,\"count\":%zu,\"type\":\"SCALAR\"}"
        "],"
        "\"buffers\":[{\"byteLength\":%zu}]"
        "}",
        po, pl, no, nl, io, il,
        m.vcount, bmin.x, bmin.y, bmin.z, bmax.x, bmax.y, bmax.z,
        m.vcount, m.icount, bin.len
    );

    char path[512];
    snprintf(path, sizeof(path), "%s/torus_knot.glb", dir);
    write_glb(path, json, &bin);
    bb_free(&bin);
    mb_free(&m);
}

static void gen_robot_arm_gltf(const char *dir) {
    MeshBuild parts[4];
    for (int i = 0; i < 4; ++i) mb_init(&parts[i]);
    build_cylinder(&parts[0], 0.85f, 0.28f, 24); /* Base plinth */
    build_box(&parts[1], 0.22f, 0.72f, 0.22f);   /* Arm link */
    build_cylinder(&parts[2], 0.28f, 0.56f, 20); /* Joint drum */
    build_sphere(&parts[3], 0.26f, 14, 20);      /* Sensor head */

    ByteBuf bin; bb_init(&bin);
    size_t po[4], pl[4], no[4], nl[4], io[4], il[4];
    Vec3 bmin[4], bmax[4];
    for (int i = 0; i < 4; ++i) {
        append_mesh_to_bin(&parts[i], &bin, &po[i], &pl[i], &no[i], &nl[i], &io[i], &il[i], &bmin[i], &bmax[i]);
    }
    char *b64 = base64_encode(bin.data, bin.len);

    char bv_json[2048] = "";
    char acc_json[4096] = "";
    for (int i = 0; i < 4; ++i) {
        char chunk[512];
        snprintf(chunk, sizeof(chunk),
            "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
            "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
            "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}",
            i ? "," : "", po[i], pl[i], no[i], nl[i], io[i], il[i]);
        strcat(bv_json, chunk);

        snprintf(chunk, sizeof(chunk),
            "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.3f,%.3f,%.3f],\"max\":[%.3f,%.3f,%.3f]},"
            "{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},"
            "{\"bufferView\":%d,\"componentType\":5123,\"count\":%zu,\"type\":\"SCALAR\"}",
            i ? "," : "",
            i * 3, parts[i].vcount, bmin[i].x, bmin[i].y, bmin[i].z, bmax[i].x, bmax[i].y, bmax[i].z,
            i * 3 + 1, parts[i].vcount,
            i * 3 + 2, parts[i].icount);
        strcat(acc_json, chunk);
    }

    size_t jcap = strlen(b64) + 10000;
    char *json = (char *)malloc(jcap);
    snprintf(json, jcap,
        "{"
        "\"asset\":{\"version\":\"2.0\",\"generator\":\"pure-c-gltf-gen\"},"
        "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"materials\":["
        "{\"name\":\"Anodized_Slate\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.24,0.28,0.34,1],\"metallicFactor\":0.82,\"roughnessFactor\":0.36}},"
        "{\"name\":\"Brushed_Titanium\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.74,0.78,0.84,1],\"metallicFactor\":0.88,\"roughnessFactor\":0.28}},"
        "{\"name\":\"Safety_Amber\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.95,0.58,0.12,1],\"metallicFactor\":0.25,\"roughnessFactor\":0.38}},"
        "{\"name\":\"Sensor_Cyan\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.18,0.78,0.98,1],\"metallicFactor\":0.1,\"roughnessFactor\":0.2},\"emissiveFactor\":[0.06,0.34,0.48]}"
        "],"
        "\"meshes\":["
        "{\"name\":\"Base_Plinth\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":0}]},"
        "{\"name\":\"Arm_Segment\",\"primitives\":[{\"attributes\":{\"POSITION\":3,\"NORMAL\":4},\"indices\":5,\"material\":1}]},"
        "{\"name\":\"Joint_Drum\",\"primitives\":[{\"attributes\":{\"POSITION\":6,\"NORMAL\":7},\"indices\":8,\"material\":2}]},"
        "{\"name\":\"Sensor_Head\",\"primitives\":[{\"attributes\":{\"POSITION\":9,\"NORMAL\":10},\"indices\":11,\"material\":3}]}"
        "],"
        "\"nodes\":["
        "{\"name\":\"Base\",\"mesh\":0,\"translation\":[0,0.14,0],\"children\":[1,2]},"
        "{\"name\":\"Shoulder_Joint\",\"mesh\":2,\"translation\":[0,0.34,0],\"rotation\":[0.7071,0,0,0.7071]},"
        "{\"name\":\"Lower_Arm\",\"mesh\":1,\"translation\":[0.18,0.88,0],\"rotation\":[0,0,-0.24,0.9708],\"children\":[3,4]},"
        "{\"name\":\"Elbow_Joint\",\"mesh\":2,\"translation\":[0,0.70,0],\"rotation\":[0.7071,0,0,0.7071],\"scale\":[0.82,0.82,0.82]},"
        "{\"name\":\"Fore_Arm\",\"mesh\":1,\"translation\":[-0.40,1.02,0],\"rotation\":[0,0,0.62,0.7846],\"scale\":[0.82,0.72,0.82],\"children\":[5]},"
        "{\"name\":\"Wrist_Sensor\",\"mesh\":3,\"translation\":[0,0.88,0]}"
        "],"
        "\"bufferViews\":[%s],"
        "\"accessors\":[%s],"
        "\"buffers\":[{\"byteLength\":%zu,\"uri\":\"data:application/octet-stream;base64,%s\"}]"
        "}",
        bv_json, acc_json, bin.len, b64
    );

    char path[512];
    snprintf(path, sizeof(path), "%s/robot_arm.gltf", dir);
    write_file(path, json, strlen(json));

    free(json);
    free(b64);
    bb_free(&bin);
    for (int i = 0; i < 4; ++i) mb_free(&parts[i]);
}

static void gen_sphere_grid_glb(const char *dir) {
    MeshBuild sp; mb_init(&sp);
    build_sphere(&sp, 0.52f, 22, 32);

    ByteBuf bin; bb_init(&bin);
    size_t po, pl, no, nl, io, il;
    Vec3 bmin, bmax;
    append_mesh_to_bin(&sp, &bin, &po, &pl, &no, &nl, &io, &il, &bmin, &bmax);

    char json[3072];
    snprintf(json, sizeof(json),
        "{"
        "\"asset\":{\"version\":\"2.0\",\"generator\":\"pure-c-gltf-gen\"},"
        "\"scene\":0,\"scenes\":[{\"nodes\":[0,1,2]}],"
        "\"materials\":["
        "{\"name\":\"Chrome_Mirror\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.9,0.93,0.97,1],\"metallicFactor\":0.98,\"roughnessFactor\":0.14}},"
        "{\"name\":\"Emerald_Alloy\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.14,0.76,0.52,1],\"metallicFactor\":0.75,\"roughnessFactor\":0.28}},"
        "{\"name\":\"Matte_Ceramic\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.88,0.34,0.28,1],\"metallicFactor\":0.05,\"roughnessFactor\":0.68}}"
        "],"
        "\"meshes\":["
        "{\"name\":\"Sphere_Chrome\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":0}]},"
        "{\"name\":\"Sphere_Emerald\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":1}]},"
        "{\"name\":\"Sphere_Ceramic\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":2}]}"
        "],"
        "\"nodes\":["
        "{\"name\":\"Center_Chrome\",\"mesh\":0,\"translation\":[0,0,0],\"scale\":[1.15,1.15,1.15]},"
        "{\"name\":\"Left_Emerald\",\"mesh\":1,\"translation\":[-1.32,0,0]},"
        "{\"name\":\"Right_Ceramic\",\"mesh\":2,\"translation\":[1.32,0,0]}"
        "],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu},"
        "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}"
        "],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.4f,%.4f,%.4f],\"max\":[%.4f,%.4f,%.4f]},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5123,\"count\":%zu,\"type\":\"SCALAR\"}"
        "],"
        "\"buffers\":[{\"byteLength\":%zu}]"
        "}",
        po, pl, no, nl, io, il,
        sp.vcount, bmin.x, bmin.y, bmin.z, bmax.x, bmax.y, bmax.z,
        sp.vcount, sp.icount, bin.len
    );

    char path[512];
    snprintf(path, sizeof(path), "%s/pbr_spheres.glb", dir);
    write_glb(path, json, &bin);
    bb_free(&bin);
    mb_free(&sp);
}

int main(int argc, char **argv) {
    const char *dir = (argc > 1) ? argv[1] : "assets";
    gen_robot_arm_gltf(dir);
    gen_torus_knot_glb(dir);
    gen_sphere_grid_glb(dir);
    return 0;
}
