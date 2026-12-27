#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "camera.h"
#include "gl_loader.h"
#include "gltf.h"
#include "renderer_gl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    GltfScene scene;
    GlRenderer renderer;
    OrbitCamera camera;
    GLFWwindow *window;
    int dragging_orbit;
    int dragging_pan;
    int auto_rotate;
    double last_x;
    double last_y;
    char current_path[512];
} ViewerApp;

static void update_title(ViewerApp *app) {
    char title[700];
    snprintf(title, sizeof(title),
             "Pure C glTF OpenGL Viewer  |  %s  (%zu tris%s%s)",
             app->current_path[0] ? app->current_path : "no model",
             app->scene.total_triangles,
             app->renderer.wireframe ? ", wireframe" : "",
             app->renderer.show_normals ? ", normals" : "");
    glfwSetWindowTitle(app->window, title);
}

static int load_model(ViewerApp *app, const char *path) {
    GltfScene next;
    char err[256];
    if (gltf_load_file(path, &next, err, sizeof(err)) != 0) {
        fprintf(stderr, "Failed to load '%s': %s\n", path, err);
        return -1;
    }
    if (renderer_gl_upload_scene(&app->renderer, &next) != 0) {
        fprintf(stderr, "Failed to upload '%s' to OpenGL buffers.\n", path);
        gltf_free(&next);
        return -1;
    }
    gltf_free(&app->scene);
    app->scene = next;
    snprintf(app->current_path, sizeof(app->current_path), "%s", path);
    camera_fit_bounds(&app->camera, app->scene.center, app->scene.radius);
    printf("\nLoaded '%s':\n", path);
    gltf_dump_info(&app->scene);
    update_title(app);
    return 0;
}

static void on_mouse_button(GLFWwindow *win, int button, int action, int mods) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        app->dragging_orbit = (action == GLFW_PRESS);
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        app->dragging_pan = (action == GLFW_PRESS);
    }
    glfwGetCursorPos(win, &app->last_x, &app->last_y);
}

static void on_cursor_pos(GLFWwindow *win, double xpos, double ypos) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    double dx = xpos - app->last_x;
    double dy = ypos - app->last_y;
    app->last_x = xpos;
    app->last_y = ypos;

    if (app->dragging_orbit) {
        camera_orbit(&app->camera, (float)(-dx * 0.008), (float)(dy * 0.008));
    } else if (app->dragging_pan) {
        camera_pan(&app->camera, (float)dx, (float)dy);
    }
}

static void on_scroll(GLFWwindow *win, double xoff, double yoff) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    float factor = (yoff > 0.0) ? 0.88f : 1.13f;
    camera_zoom(&app->camera, factor);
}

static void on_key(GLFWwindow *win, int key, int scancode, int action, int mods) {
    if (action != GLFW_PRESS) return;
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    switch (key) {
        case GLFW_KEY_ESCAPE:
            glfwSetWindowShouldClose(win, GLFW_TRUE);
            break;
        case GLFW_KEY_W:
            app->renderer.wireframe = !app->renderer.wireframe;
            update_title(app);
            break;
        case GLFW_KEY_N:
            app->renderer.show_normals = !app->renderer.show_normals;
            update_title(app);
            break;
        case GLFW_KEY_G:
            app->renderer.show_grid = !app->renderer.show_grid;
            break;
        case GLFW_KEY_SPACE:
            app->auto_rotate = !app->auto_rotate;
            break;
        case GLFW_KEY_R:
            if (mods & GLFW_MOD_SHIFT) {
                app->renderer.transform = model_transform_identity();
            } else {
                camera_fit_bounds(&app->camera, app->scene.center, app->scene.radius);
            }
            break;
        case GLFW_KEY_0:
            app->renderer.gizmo_mode = GIZMO_NONE;
            break;
        case GLFW_KEY_1:
            app->renderer.gizmo_mode = GIZMO_MOVE;
            break;
        case GLFW_KEY_2:
            app->renderer.gizmo_mode = GIZMO_ROTATE;
            break;
        case GLFW_KEY_3:
            app->renderer.gizmo_mode = GIZMO_SCALE;
            break;
        default:
            break;
    }
}

static void on_drop(GLFWwindow *win, int count, const char **paths) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    if (count > 0 && paths && paths[0]) {
        load_model(app, paths[0]);
    }
}

int main(int argc, char **argv) {
    const char *model_path = (argc > 1) ? argv[1] : "assets/robot_arm.gltf";

    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialize GLFW.\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif

    ViewerApp app;
    memset(&app, 0, sizeof(app));
    app.window = glfwCreateWindow(1280, 760, "Pure C glTF OpenGL Viewer", NULL, NULL);
    if (!app.window) {
        fprintf(stderr, "Failed to create OpenGL 3.3 Core window.\n");
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(app.window);
    glfwSwapInterval(1);

    if (gl_loader_init((GLProcLoader)glfwGetProcAddress) != 0) {
        fprintf(stderr, "Failed to load OpenGL 3.3 Core entry points.\n");
        glfwDestroyWindow(app.window);
        glfwTerminate();
        return 1;
    }

    if (renderer_gl_init(&app.renderer) != 0) {
        fprintf(stderr, "Failed to initialize OpenGL renderer.\n");
        glfwDestroyWindow(app.window);
        glfwTerminate();
        return 1;
    }

    glfwSetWindowUserPointer(app.window, &app);
    glfwSetMouseButtonCallback(app.window, on_mouse_button);
    glfwSetCursorPosCallback(app.window, on_cursor_pos);
    glfwSetScrollCallback(app.window, on_scroll);
    glfwSetKeyCallback(app.window, on_key);
    glfwSetDropCallback(app.window, on_drop);

    if (load_model(&app, model_path) != 0) {
        fprintf(stderr, "Drag and drop a .gltf or .glb file onto the window to load it.\n");
        camera_fit_bounds(&app.camera, vec3_make(0, 0, 0), 2.0f);
    }

    double prev_time = glfwGetTime();
    while (!glfwWindowShouldClose(app.window)) {
        double now = glfwGetTime();
        double dt = now - prev_time;
        prev_time = now;

        if (app.auto_rotate && !app.dragging_orbit) {
            camera_orbit(&app.camera, (float)(dt * 0.55), 0.0f);
        }

        int fb_w = 0, fb_h = 0;
        glfwGetFramebufferSize(app.window, &fb_w, &fb_h);
        renderer_gl_draw(&app.renderer, &app.camera, fb_w, fb_h);

        glfwSwapBuffers(app.window);
        glfwPollEvents();
    }

    renderer_gl_destroy(&app.renderer);
    gltf_free(&app.scene);
    glfwDestroyWindow(app.window);
    glfwTerminate();
    return 0;
}
