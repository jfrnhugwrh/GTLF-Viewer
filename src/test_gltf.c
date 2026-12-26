#include "camera.h"
#include "gltf.h"
#include "software_renderer.h"

#include <stdio.h>
#include <stdlib.h>

static int test_model(const char *path) {
    GltfScene sc;
    char err[256];
    if (gltf_load_file(path, &sc, err, sizeof(err)) != 0) {
        fprintf(stderr, "FAIL: %s -> %s\n", path, err);
        return 1;
    }
    printf("=== %s ===\n", path);
    gltf_dump_info(&sc);

    OrbitCamera cam;
    camera_fit_bounds(&cam, sc.center, sc.radius);
    uint8_t *bmp = NULL;
    size_t sz = 0;
    if (sw_render_scene_bmp(&sc, &cam, 320, 240, SW_MODE_PBR, 1, &bmp, &sz) != 0 || sz < 54 || bmp[0] != 'B' || bmp[1] != 'M') {
        fprintf(stderr, "FAIL: software render failed for %s\n", path);
        free(bmp);
        gltf_free(&sc);
        return 1;
    }
    printf("Rendered BMP: %zu bytes OK\n\n", sz);
    free(bmp);
    gltf_free(&sc);
    return 0;
}

int main(void) {
    int failures = 0;
    failures += test_model("assets/robot_arm.gltf");
    failures += test_model("assets/torus_knot.glb");
    failures += test_model("assets/pbr_spheres.glb");

    /* Verify graceful rejection of nonexistent file */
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
