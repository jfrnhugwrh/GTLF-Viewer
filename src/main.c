#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "camera.h"
#include "gl_loader.h"
#include "gltf.h"
#include "hud_gl.h"
#include "renderer_gl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HUD_TOP_HEIGHT    44.0f
#define HUD_BOTTOM_HEIGHT 28.0f

typedef struct {
    GltfScene scene;
    GlRenderer renderer;
    HudGl hud;
    OrbitCamera camera;
    GLFWwindow *window;
    int dragging_orbit;
    int dragging_pan;
    int dragging_gizmo;
    GizmoAxis hover_axis;
    GizmoAxis drag_axis;
    float rot_tangent_x;
    float rot_tangent_y;
    int auto_rotate;
    double last_x;
    double last_y;
    char current_path[512];
} ViewerApp;

static const char *gizmo_mode_name(GizmoMode m) {
    switch (m) {
        case GIZMO_MOVE:   return "MOVE";
        case GIZMO_ROTATE: return "ROTATE";
        case GIZMO_SCALE:  return "SCALE";
        default:           return "ORBIT";
    }
}

static void update_title(ViewerApp *app) {
    char title[768];
    snprintf(title, sizeof(title),
             "Pure C glTF OpenGL Viewer  [%s]  |  %s  (%zu tris%s%s)",
             gizmo_mode_name(app->renderer.gizmo_mode),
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
    app->hover_axis = GIZMO_AXIS_NONE;
    app->drag_axis = GIZMO_AXIS_NONE;
    app->renderer.active_axis = GIZMO_AXIS_NONE;
    snprintf(app->current_path, sizeof(app->current_path), "%s", path);
    camera_fit_bounds(&app->camera, app->scene.center, app->scene.radius);
    printf("\nLoaded '%s':\n", path);
    gltf_dump_info(&app->scene);
    update_title(app);
    return 0;
}

static int project_to_win(Mat4 vp, int win_w, int win_h, Vec3 p, float *out_x, float *out_y) {
    Vec4 clip = mat4_mul_vec4(vp, (Vec4){p.x, p.y, p.z, 1.0f});
    if (clip.w <= 1e-4f) return 0;
    float inv_w = 1.0f / clip.w;
    float nx = clip.x * inv_w;
    float ny = clip.y * inv_w;
    *out_x = (nx * 0.5f + 0.5f) * (float)win_w;
    *out_y = (0.5f - ny * 0.5f) * (float)win_h;
    return 1;
}

static float dist_to_seg_2d(float px, float py, float ax, float ay, float bx, float by) {
    float abx = bx - ax;
    float aby = by - ay;
    float len2 = abx * abx + aby * aby;
    float t = 0.0f;
    if (len2 > 1e-6f) {
        t = ((px - ax) * abx + (py - ay) * aby) / len2;
        if (t < 0.0f) t = 0.0f;
        else if (t > 1.0f) t = 1.0f;
    }
    float cx = ax + abx * t - px;
    float cy = ay + aby * t - py;
    return sqrtf(cx * cx + cy * cy);
}

static Mat4 compute_vp(const ViewerApp *app, int win_w, int win_h) {
    float aspect = (win_h > 0) ? ((float)win_w / (float)win_h) : 1.0f;
    Mat4 view = camera_view_matrix(&app->camera);
    Mat4 proj = camera_proj_matrix(&app->camera, aspect);
    return mat4_mul(proj, view);
}

static GizmoAxis pick_gizmo_axis(const ViewerApp *app, float mx, float my, int win_w, int win_h,
                                 float *out_tx, float *out_ty) {
    if (app->renderer.gizmo_mode == GIZMO_NONE) return GIZMO_AXIS_NONE;
    if (win_w <= 0 || win_h <= 0) return GIZMO_AXIS_NONE;
    if (my <= HUD_TOP_HEIGHT || my >= (float)win_h - HUD_BOTTOM_HEIGHT) return GIZMO_AXIS_NONE;

    Mat4 vp = compute_vp(app, win_w, win_h);
    Vec3 origin = renderer_gl_gizmo_origin(&app->renderer);
    float s = renderer_gl_gizmo_size(&app->camera);

    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Vec3 us[3]   = {{0, 1, 0}, {1, 0, 0}, {1, 0, 0}};
    const Vec3 vs[3]   = {{0, 0, 1}, {0, 0, 1}, {0, 1, 0}};

    if (out_tx) *out_tx = 1.0f;
    if (out_ty) *out_ty = 0.0f;

    if (app->renderer.gizmo_mode == GIZMO_SCALE) {
        float ox = 0.0f, oy = 0.0f;
        if (project_to_win(vp, win_w, win_h, origin, &ox, &oy)) {
            float d = sqrtf((mx - ox) * (mx - ox) + (my - oy) * (my - oy));
            if (d <= 18.0f) return GIZMO_AXIS_ALL;
        }
    }

    if (app->renderer.gizmo_mode == GIZMO_MOVE || app->renderer.gizmo_mode == GIZMO_SCALE) {
        GizmoAxis best = GIZMO_AXIS_NONE;
        float best_d = 16.0f;
        for (int a = 0; a < 3; ++a) {
            Vec3 p0 = vec3_add(origin, vec3_scale(axes[a], s * 0.08f));
            Vec3 p1 = vec3_add(origin, vec3_scale(axes[a], s * 1.02f));
            float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
            if (!project_to_win(vp, win_w, win_h, p0, &x0, &y0)) continue;
            if (!project_to_win(vp, win_w, win_h, p1, &x1, &y1)) continue;
            float d = dist_to_seg_2d(mx, my, x0, y0, x1, y1);
            float tip_d = sqrtf((mx - x1) * (mx - x1) + (my - y1) * (my - y1));
            if (tip_d < 20.0f && tip_d * 0.85f < d) d = tip_d * 0.85f;
            if (d < best_d) {
                best_d = d;
                best = (GizmoAxis)(a + 1);
            }
        }
        return best;
    }

    if (app->renderer.gizmo_mode == GIZMO_ROTATE) {
        const int segs = 48;
        float rr = s * 0.88f;
        GizmoAxis best = GIZMO_AXIS_NONE;
        float best_d = 14.0f;
        float best_tx = 1.0f, best_ty = 0.0f;
        for (int a = 0; a < 3; ++a) {
            for (int i = 0; i < segs; ++i) {
                float t0 = (float)i / (float)segs * 2.0f * (float)M_PI;
                float t1 = (float)(i + 1) / (float)segs * 2.0f * (float)M_PI;
                Vec3 w0 = vec3_add(origin, vec3_add(vec3_scale(us[a], cosf(t0) * rr), vec3_scale(vs[a], sinf(t0) * rr)));
                Vec3 w1 = vec3_add(origin, vec3_add(vec3_scale(us[a], cosf(t1) * rr), vec3_scale(vs[a], sinf(t1) * rr)));
                float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
                if (!project_to_win(vp, win_w, win_h, w0, &x0, &y0)) continue;
                if (!project_to_win(vp, win_w, win_h, w1, &x1, &y1)) continue;
                float d = dist_to_seg_2d(mx, my, x0, y0, x1, y1);
                if (d < best_d) {
                    best_d = d;
                    best = (GizmoAxis)(a + 1);
                    float dx = x1 - x0;
                    float dy = y1 - y0;
                    float l = sqrtf(dx * dx + dy * dy);
                    if (l > 1e-4f) {
                        /* Match right-hand rotation sign around axes[a] */
                        Vec3 rmid = vec3_sub(vec3_scale(vec3_add(w0, w1), 0.5f), origin);
                        Vec3 pos_tan = vec3_cross(axes[a], rmid);
                        Vec3 seg_dir = vec3_sub(w1, w0);
                        float sgn = (vec3_dot(pos_tan, seg_dir) >= 0.0f) ? 1.0f : -1.0f;
                        best_tx = (dx / l) * sgn;
                        best_ty = (dy / l) * sgn;
                    }
                }
            }
        }
        if (out_tx) *out_tx = best_tx;
        if (out_ty) *out_ty = best_ty;
        return best;
    }

    return GIZMO_AXIS_NONE;
}

static void execute_hud_button(ViewerApp *app, HudButtonId btn) {
    switch (btn) {
        case HUD_BTN_ORBIT:
            app->renderer.gizmo_mode = GIZMO_NONE;
            app->hover_axis = GIZMO_AXIS_NONE;
            app->renderer.active_axis = GIZMO_AXIS_NONE;
            break;
        case HUD_BTN_MOVE:
            app->renderer.gizmo_mode = GIZMO_MOVE;
            break;
        case HUD_BTN_ROTATE:
            app->renderer.gizmo_mode = GIZMO_ROTATE;
            break;
        case HUD_BTN_SCALE:
            app->renderer.gizmo_mode = GIZMO_SCALE;
            break;
        case HUD_BTN_RESET_XF:
            app->renderer.transform = model_transform_identity();
            break;
        case HUD_BTN_WIRE:
            app->renderer.wireframe = !app->renderer.wireframe;
            break;
        case HUD_BTN_NORM:
            app->renderer.show_normals = !app->renderer.show_normals;
            break;
        case HUD_BTN_GRID:
            app->renderer.show_grid = !app->renderer.show_grid;
            break;
        case HUD_BTN_SPIN:
            app->auto_rotate = !app->auto_rotate;
            break;
        case HUD_BTN_RESET_CAM:
            camera_fit_bounds(&app->camera, app->scene.center, app->scene.radius);
            break;
        default:
            break;
    }
    update_title(app);
}

static void apply_gizmo_drag(ViewerApp *app, float dx, float dy, int win_w, int win_h) {
    GizmoAxis axis = app->drag_axis;
    if (axis == GIZMO_AXIS_NONE || win_w <= 0 || win_h <= 0) return;

    if (app->renderer.gizmo_mode == GIZMO_ROTATE) {
        float proj = dx * app->rot_tangent_x + dy * app->rot_tangent_y;
        float deg = proj * 0.85f;
        if (axis == GIZMO_AXIS_X) app->renderer.transform.rotation.x += deg;
        else if (axis == GIZMO_AXIS_Y) app->renderer.transform.rotation.y += deg;
        else if (axis == GIZMO_AXIS_Z) app->renderer.transform.rotation.z += deg;
        return;
    }

    if (app->renderer.gizmo_mode == GIZMO_SCALE && axis == GIZMO_AXIS_ALL) {
        float delta = (dx - dy) * 0.006f;
        app->renderer.transform.scale.x = clampf(app->renderer.transform.scale.x + delta, 0.05f, 10.0f);
        app->renderer.transform.scale.y = clampf(app->renderer.transform.scale.y + delta, 0.05f, 10.0f);
        app->renderer.transform.scale.z = clampf(app->renderer.transform.scale.z + delta, 0.05f, 10.0f);
        return;
    }

    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int ai = (int)axis - 1;
    if (ai < 0 || ai > 2) return;

    Mat4 vp = compute_vp(app, win_w, win_h);
    Vec3 origin = renderer_gl_gizmo_origin(&app->renderer);
    float s = renderer_gl_gizmo_size(&app->camera);
    Vec3 tip = vec3_add(origin, vec3_scale(axes[ai], s));

    float ox = 0.0f, oy = 0.0f, tx = 0.0f, ty = 0.0f;
    float ax_dx = 1.0f, ax_dy = 0.0f, len_px = 60.0f;
    if (project_to_win(vp, win_w, win_h, origin, &ox, &oy) &&
        project_to_win(vp, win_w, win_h, tip, &tx, &ty)) {
        float vx = tx - ox;
        float vy = ty - oy;
        float l = sqrtf(vx * vx + vy * vy);
        if (l > 4.0f) {
            ax_dx = vx / l;
            ax_dy = vy / l;
            len_px = (l > 24.0f) ? l : 24.0f;
        }
    }

    float proj_px = dx * ax_dx + dy * ax_dy;
    if (app->renderer.gizmo_mode == GIZMO_MOVE) {
        float delta_world = (proj_px / len_px) * s;
        if (axis == GIZMO_AXIS_X) app->renderer.transform.position.x += delta_world;
        else if (axis == GIZMO_AXIS_Y) app->renderer.transform.position.y += delta_world;
        else if (axis == GIZMO_AXIS_Z) app->renderer.transform.position.z += delta_world;
    } else if (app->renderer.gizmo_mode == GIZMO_SCALE) {
        float delta = (proj_px / len_px) * 1.15f;
        if (axis == GIZMO_AXIS_X) {
            app->renderer.transform.scale.x = clampf(app->renderer.transform.scale.x + delta, 0.05f, 10.0f);
        } else if (axis == GIZMO_AXIS_Y) {
            app->renderer.transform.scale.y = clampf(app->renderer.transform.scale.y + delta, 0.05f, 10.0f);
        } else if (axis == GIZMO_AXIS_Z) {
            app->renderer.transform.scale.z = clampf(app->renderer.transform.scale.z + delta, 0.05f, 10.0f);
        }
    }
}

static void on_mouse_button(GLFWwindow *win, int button, int action, int mods) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    app->last_x = mx;
    app->last_y = my;

    int win_w = 0, win_h = 0;
    glfwGetWindowSize(win, &win_w, &win_h);

    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        if (action == GLFW_PRESS) {
            hud_gl_layout(&app->hud, win_w);
            HudButtonId hit_btn = hud_gl_hit_test(&app->hud, (float)mx, (float)my);
            if (hit_btn != HUD_BTN_NONE) {
                execute_hud_button(app, hit_btn);
                return;
            }
            if ((float)my <= HUD_TOP_HEIGHT || (float)my >= (float)win_h - HUD_BOTTOM_HEIGHT) {
                return;
            }
            float tx = 1.0f, ty = 0.0f;
            GizmoAxis hit_axis = pick_gizmo_axis(app, (float)mx, (float)my, win_w, win_h, &tx, &ty);
            if (hit_axis != GIZMO_AXIS_NONE) {
                app->dragging_gizmo = 1;
                app->drag_axis = hit_axis;
                app->rot_tangent_x = tx;
                app->rot_tangent_y = ty;
                app->renderer.active_axis = hit_axis;
            } else {
                app->dragging_orbit = 1;
            }
        } else {
            app->dragging_orbit = 0;
            app->dragging_gizmo = 0;
            app->drag_axis = GIZMO_AXIS_NONE;
            app->hover_axis = pick_gizmo_axis(app, (float)mx, (float)my, win_w, win_h, NULL, NULL);
            app->renderer.active_axis = app->hover_axis;
        }
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        if (action == GLFW_PRESS) {
            if ((float)my > HUD_TOP_HEIGHT && (float)my < (float)win_h - HUD_BOTTOM_HEIGHT) {
                app->dragging_pan = 1;
            }
        } else {
            app->dragging_pan = 0;
        }
    }
}

static void on_cursor_pos(GLFWwindow *win, double xpos, double ypos) {
    ViewerApp *app = (ViewerApp *)glfwGetWindowUserPointer(win);
    double dx = xpos - app->last_x;
    double dy = ypos - app->last_y;
    app->last_x = xpos;
    app->last_y = ypos;

    int win_w = 0, win_h = 0;
    glfwGetWindowSize(win, &win_w, &win_h);
    hud_gl_layout(&app->hud, win_w);
    app->hud.hover_btn = hud_gl_hit_test(&app->hud, (float)xpos, (float)ypos);

    if (app->dragging_gizmo) {
        apply_gizmo_drag(app, (float)dx, (float)dy, win_w, win_h);
    } else if (app->dragging_orbit) {
        camera_orbit(&app->camera, (float)(-dx * 0.008), (float)(dy * 0.008));
    } else if (app->dragging_pan) {
        camera_pan(&app->camera, (float)dx, (float)dy);
    } else {
        app->hover_axis = (app->hud.hover_btn == HUD_BTN_NONE)
                              ? pick_gizmo_axis(app, (float)xpos, (float)ypos, win_w, win_h, NULL, NULL)
                              : GIZMO_AXIS_NONE;
        app->renderer.active_axis = app->hover_axis;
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
        case GLFW_KEY_Q:
            execute_hud_button(app, HUD_BTN_ORBIT);
            break;
        case GLFW_KEY_1:
        case GLFW_KEY_T:
            execute_hud_button(app, HUD_BTN_MOVE);
            break;
        case GLFW_KEY_2:
        case GLFW_KEY_E:
            execute_hud_button(app, HUD_BTN_ROTATE);
            break;
        case GLFW_KEY_3:
        case GLFW_KEY_S:
            execute_hud_button(app, HUD_BTN_SCALE);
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

    if (hud_gl_init(&app.hud) != 0) {
        fprintf(stderr, "Failed to initialize OpenGL toolbar HUD.\n");
        renderer_gl_destroy(&app.renderer);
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

        if (app.auto_rotate && !app.dragging_orbit && !app.dragging_gizmo) {
            camera_orbit(&app.camera, (float)(dt * 0.55), 0.0f);
        }

        int fb_w = 0, fb_h = 0, win_w = 0, win_h = 0;
        glfwGetFramebufferSize(app.window, &fb_w, &fb_h);
        glfwGetWindowSize(app.window, &win_w, &win_h);
        renderer_gl_draw(&app.renderer, &app.camera, fb_w, fb_h);

        HudState hs;
        hs.gizmo_mode = app.renderer.gizmo_mode;
        hs.active_axis = app.renderer.active_axis;
        hs.wireframe = app.renderer.wireframe;
        hs.show_normals = app.renderer.show_normals;
        hs.show_grid = app.renderer.show_grid;
        hs.auto_rotate = app.auto_rotate;
        hs.transform = app.renderer.transform;
        hs.triangles = app.scene.total_triangles;
        hs.textures = app.scene.texture_count;
        hud_gl_draw(&app.hud, win_w, win_h, &hs);

        glfwSwapBuffers(app.window);
        glfwPollEvents();
    }

    hud_gl_destroy(&app.hud);
    renderer_gl_destroy(&app.renderer);
    gltf_free(&app.scene);
    glfwDestroyWindow(app.window);
    glfwTerminate();
    return 0;
}
