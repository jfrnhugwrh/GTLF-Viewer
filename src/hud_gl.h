#ifndef HUD_GL_H
#define HUD_GL_H

#include "gl_loader.h"
#include "math3d.h"

#include <stddef.h>

typedef enum {
    HUD_BTN_NONE = 0,
    HUD_BTN_ORBIT,
    HUD_BTN_MOVE,
    HUD_BTN_ROTATE,
    HUD_BTN_SCALE,
    HUD_BTN_RESET_XF,
    HUD_BTN_WIRE,
    HUD_BTN_NORM,
    HUD_BTN_GRID,
    HUD_BTN_SPIN,
    HUD_BTN_RESET_CAM
} HudButtonId;

typedef struct {
    HudButtonId id;
    float x, y, w, h;
    const char *label;
} HudButton;

typedef struct {
    GLuint program;
    GLuint vao;
    GLuint vbo;
    HudButton buttons[12];
    int button_count;
    HudButtonId hover_btn;
} HudGl;

typedef struct {
    GizmoMode gizmo_mode;
    GizmoAxis active_axis;
    int wireframe;
    int show_normals;
    int show_grid;
    int auto_rotate;
    ModelTransform transform;
    size_t triangles;
    size_t textures;
} HudState;

int hud_gl_init(HudGl *hud);
void hud_gl_layout(HudGl *hud, int win_w);
HudButtonId hud_gl_hit_test(const HudGl *hud, float mx, float my);
void hud_gl_draw(HudGl *hud, int win_w, int win_h, const HudState *st);
void hud_gl_destroy(HudGl *hud);

#endif
