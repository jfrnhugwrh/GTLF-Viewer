#include "camera.h"
#include "gltf.h"
#include "software_renderer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int test_model(const char *path, int expect_textures) {
    GltfScene sc;
    char err[256];
    if (gltf_load_file(path, &sc, err, sizeof(err)) != 0) {
        fprintf(stderr, "FAIL: %s -> %s\n", path, err);
        return 1;
    }
    printf("=== %s ===\n", path);
    gltf_dump_info(&sc);

    if (expect_textures && (sc.texture_count == 0 || !sc.textures[0].rgba)) {
        fprintf(stderr, "FAIL: expected decoded embedded texture in %s\n", path);
        gltf_free(&sc);
        return 1;
    }

    OrbitCamera cam;
    camera_fit_bounds(&cam, sc.center, sc.radius);
    ModelTransform xf = model_transform_identity();
    xf.rotation.y = 15.0f;

    uint8_t *bmp = NULL;
    size_t sz = 0;
    if (sw_render_scene_bmp(&sc, &cam, 320, 240, SW_MODE_PBR, 1, xf, GIZMO_MOVE, GIZMO_AXIS_X, &bmp, &sz) != 0 ||
        sz < 54 || bmp[0] != 'B' || bmp[1] != 'M') {
        fprintf(stderr, "FAIL: software render failed for %s\n", path);
        free(bmp);
        gltf_free(&sc);
        return 1;
    }
    free(bmp);

    if (sc.texture_count > 0 && sc.textures[0].rgba) {
        uint8_t *tbmp = NULL;
        size_t tsz = 0;
        if (sw_encode_rgba_bmp(sc.textures[0].rgba, sc.textures[0].width, sc.textures[0].height, &tbmp, &tsz) != 0 ||
            tsz < 54 || tbmp[0] != 'B' || tbmp[1] != 'M') {
            fprintf(stderr, "FAIL: texture thumbnail encode failed\n");
            free(tbmp);
            gltf_free(&sc);
            return 1;
        }
        printf("Texture[0]: %dx%d %s (embedded=%d, thumb=%zu B)\n",
               sc.textures[0].width, sc.textures[0].height, sc.textures[0].mime_type,
               sc.textures[0].is_embedded, tsz);
        free(tbmp);
    }

    printf("Rendered BMP with gizmo: %zu bytes OK\n\n", sz);
    gltf_free(&sc);
    return 0;
}

static int test_missing_bin_gltf(void) {
    const char *tmp = "test_incomplete_scene.gltf";
    FILE *fp = fopen(tmp, "wb");
    if (!fp) {
        fprintf(stderr, "FAIL: cannot create temp file '%s'\n", tmp);
        return 1;
    }
    /* Include UTF-8 BOM to prove BOM stripping works too! */
    const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
    fwrite(bom, 1, 3, fp);
    const char *json =
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"byteLength\":100,\"uri\":\"missing_data.bin\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteLength\":36}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
        "\"nodes\":[{\"mesh\":0}]}";
    fwrite(json, 1, strlen(json), fp);
    fclose(fp);

    GltfScene sc;
    char err[256];
    int rc = gltf_load_file(tmp, &sc, err, sizeof(err));
    remove(tmp);
    if (rc == 0) {
        gltf_free(&sc);
        fprintf(stderr, "FAIL: expected missing_data.bin error\n");
        return 1;
    }
    if (!strstr(err, "missing_data.bin")) {
        fprintf(stderr, "FAIL: expected missing_data.bin in error, got: %s\n", err);
        return 1;
    }
    printf("Missing .bin + UTF-8 BOM test OK: %s\n", err);
    return 0;
}

int main(void) {
    int failures = 0;
    failures += test_model("assets/textured_crate.glb", 1);
    failures += test_model("assets/robot_arm.gltf", 0);
    failures += test_model("assets/torus_knot.glb", 0);
    failures += test_model("assets/pbr_spheres.glb", 0);
    failures += test_missing_bin_gltf();

    GltfScene sc;
    char err[256];
    if (gltf_load_file("assets/does_not_exist.glb", &sc, err, sizeof(err)) == 0) {
        fprintf(stderr, "FAIL: expected missing file error\n");
        failures++;
    } else {
        printf("Negative test OK: %s\n", err);
    }

    if (failures == 0) printf("ALL TESTS PASSED\n");
    return failures ? 1 : 0;
}
