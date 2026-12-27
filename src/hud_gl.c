#include "hud_gl.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *HUD_VERT_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "uniform vec2 uScreen;\n"
    "out vec4 vCol;\n"
    "void main() {\n"
    "    vec2 ndc = vec2((aPos.x / uScreen.x) * 2.0 - 1.0, 1.0 - (aPos.y / uScreen.y) * 2.0);\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "    vCol = aCol;\n"
    "}\n";

static const char *HUD_FRAG_SRC =
    "#version 330 core\n"
    "in vec4 vCol;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    FragColor = vCol;\n"
    "}\n";

typedef struct {
    float *data; /* x, y, r, g, b, a (6 floats per vert) */
    size_t count;
    size_t cap;
} HudBuf;

static void hb_push_vert(HudBuf *b, float x, float y, float r, float g, float bl, float a) {
    if (b->count + 1 > b->cap) {
        b->cap = b->cap ? b->cap * 2 : 4096;
        b->data = (float *)realloc(b->data, b->cap * 6 * sizeof(float));
    }
    float *p = b->data + b->count * 6;
    p[0] = x; p[1] = y; p[2] = r; p[3] = g; p[4] = bl; p[5] = a;
    b->count++;
}

static void hb_rect(HudBuf *b, float x, float y, float w, float h, float r, float g, float bl, float a) {
    hb_push_vert(b, x,     y,     r, g, bl, a);
    hb_push_vert(b, x + w, y,     r, g, bl, a);
    hb_push_vert(b, x + w, y + h, r, g, bl, a);
    hb_push_vert(b, x,     y,     r, g, bl, a);
    hb_push_vert(b, x + w, y + h, r, g, bl, a);
    hb_push_vert(b, x,     y + h, r, g, bl, a);
}

static void hb_border(HudBuf *b, float x, float y, float w, float h, float t, float r, float g, float bl, float a) {
    hb_rect(b, x,         y,         w, t, r, g, bl, a);
    hb_rect(b, x,         y + h - t, w, t, r, g, bl, a);
    hb_rect(b, x,         y,         t, h, r, g, bl, a);
    hb_rect(b, x + w - t, y,         t, h, r, g, bl, a);
}

/* Crisp 5x7 uppercase ASCII bitmap font (each byte = 5-bit row) */
static const uint8_t *glyph_5x7(char c) {
    static const uint8_t sp[7]  = {0,0,0,0,0,0,0};
    static const uint8_t gA[7]  = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t gB[7]  = {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
    static const uint8_t gC[7]  = {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
    static const uint8_t gD[7]  = {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C};
    static const uint8_t gE[7]  = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
    static const uint8_t gF[7]  = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
    static const uint8_t gG[7]  = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
    static const uint8_t gH[7]  = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t gI[7]  = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t gJ[7]  = {0x07,0x02,0x02,0x02,0x12,0x12,0x0C};
    static const uint8_t gK[7]  = {0x11,0x12,0x14,0x18,0x14,0x12,0x11};
    static const uint8_t gL[7]  = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
    static const uint8_t gM[7]  = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
    static const uint8_t gN[7]  = {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
    static const uint8_t gO[7]  = {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t gP[7]  = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const uint8_t gQ[7]  = {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
    static const uint8_t gR[7]  = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
    static const uint8_t gS[7]  = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const uint8_t gT[7]  = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t gU[7]  = {0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t gV[7]  = {0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
    static const uint8_t gW[7]  = {0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
    static const uint8_t gX[7]  = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
    static const uint8_t gY[7]  = {0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
    static const uint8_t gZ[7]  = {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
    static const uint8_t g0[7]  = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
    static const uint8_t g1[7]  = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t g2[7]  = {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F};
    static const uint8_t g3[7]  = {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E};
    static const uint8_t g4[7]  = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
    static const uint8_t g5[7]  = {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
    static const uint8_t g6[7]  = {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
    static const uint8_t g7[7]  = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
    static const uint8_t g8[7]  = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
    static const uint8_t g9[7]  = {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
    static const uint8_t gMin[7]= {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t gDot[7]= {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t gCol[7]= {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
    static const uint8_t gCom[7]= {0x00,0x00,0x00,0x00,0x04,0x04,0x08};
    static const uint8_t gPipe[7]={0x04,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t gLB[7] = {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
    static const uint8_t gRB[7] = {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
    static const uint8_t gLP[7] = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t gRP[7] = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};

    c = (char)toupper((unsigned char)c);
    switch (c) {
        case 'A': return gA; case 'B': return gB; case 'C': return gC; case 'D': return gD;
        case 'E': return gE; case 'F': return gF; case 'G': return gG; case 'H': return gH;
        case 'I': return gI; case 'J': return gJ; case 'K': return gK; case 'L': return gL;
        case 'M': return gM; case 'N': return gN; case 'O': return gO; case 'P': return gP;
        case 'Q': return gQ; case 'R': return gR; case 'S': return gS; case 'T': return gT;
        case 'U': return gU; case 'V': return gV; case 'W': return gW; case 'X': return gX;
        case 'Y': return gY; case 'Z': return gZ;
        case '0': return g0; case '1': return g1; case '2': return g2; case '3': return g3;
        case '4': return g4; case '5': return g5; case '6': return g6; case '7': return g7;
        case '8': return g8; case '9': return g9;
        case '-': return gMin; case '.': return gDot; case ':': return gCol; case ',': return gCom;
        case '|': return gPipe; case '[': return gLB; case ']': return gRB;
        case '(': return gLP; case ')': return gRP;
        default: return sp;
    }
}

static void hb_text(HudBuf *b, float x, float y, float scale, const char *s, float r, float g, float bl, float a) {
    float cx = x;
    for (const char *p = s; p && *p; ++p) {
        const uint8_t *rows = glyph_5x7(*p);
        for (int ry = 0; ry < 7; ++ry) {
            uint8_t bits = rows[ry];
            for (int rx = 0; rx < 5; ++rx) {
                if (bits & (1 << (4 - rx))) {
                    hb_rect(b, cx + (float)rx * scale, y + (float)ry * scale, scale, scale, r, g, bl, a);
                }
            }
        }
        cx += 6.0f * scale;
    }
}

static float text_width(const char *s, float scale) {
    if (!s || !s[0]) return 0.0f;
    return ((float)strlen(s) * 6.0f - 1.0f) * scale;
}

static GLuint compile_hud_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, (GLsizei)sizeof(log), NULL, log);
        fprintf(stderr, "HUD shader compile error: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

int hud_gl_init(HudGl *hud) {
    memset(hud, 0, sizeof(*hud));
    GLuint vs = compile_hud_shader(GL_VERTEX_SHADER, HUD_VERT_SRC);
    GLuint fs = compile_hud_shader(GL_FRAGMENT_SHADER, HUD_FRAG_SRC);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return -1;
    }
    hud->program = glCreateProgram();
    glAttachShader(hud->program, vs);
    glAttachShader(hud->program, fs);
    glLinkProgram(hud->program);
    GLint ok = 0;
    glGetProgramiv(hud->program, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        glDeleteProgram(hud->program);
        hud->program = 0;
        return -1;
    }

    glGenVertexArrays(1, &hud->vao);
    glGenBuffers(1, &hud->vbo);
    hud_gl_layout(hud, 1280);
    return 0;
}

void hud_gl_layout(HudGl *hud, int win_w) {
    hud->button_count = 0;
    const float y = 8.0f;
    const float h = 28.0f;
    const float gap = 5.0f;
    float x = 10.0f;

    struct { HudButtonId id; const char *label; float w; } left[] = {
        {HUD_BTN_ORBIT,    "ORBIT",    64.0f},
        {HUD_BTN_MOVE,     "MOVE",     62.0f},
        {HUD_BTN_ROTATE,   "ROTATE",   76.0f},
        {HUD_BTN_SCALE,    "SCALE",    68.0f},
        {HUD_BTN_RESET_XF, "RESET XF", 96.0f},
    };
    for (int i = 0; i < 5; ++i) {
        HudButton *bt = &hud->buttons[hud->button_count++];
        bt->id = left[i].id;
        bt->x = x; bt->y = y; bt->w = left[i].w; bt->h = h;
        bt->label = left[i].label;
        x += left[i].w + gap;
    }

    /* Right-aligned view toggle buttons (collapse neatly on narrow windows) */
    struct { HudButtonId id; const char *label; float w; } right[] = {
        {HUD_BTN_WIRE,      "WIRE",      58.0f},
        {HUD_BTN_NORM,      "NORM",      58.0f},
        {HUD_BTN_GRID,      "GRID",      58.0f},
        {HUD_BTN_SPIN,      "SPIN",      58.0f},
        {HUD_BTN_RESET_CAM, "RESET CAM", 104.0f},
    };
    float total_rw = 0.0f;
    for (int i = 0; i < 5; ++i) total_rw += right[i].w + gap;
    float rx = (float)win_w - total_rw - 5.0f;
    if (rx < x + 12.0f) rx = x + 12.0f;

    for (int i = 0; i < 5; ++i) {
        HudButton *bt = &hud->buttons[hud->button_count++];
        bt->id = right[i].id;
        bt->x = rx; bt->y = y; bt->w = right[i].w; bt->h = h;
        bt->label = right[i].label;
        rx += right[i].w + gap;
    }
}

HudButtonId hud_gl_hit_test(const HudGl *hud, float mx, float my) {
    for (int i = 0; i < hud->button_count; ++i) {
        const HudButton *bt = &hud->buttons[i];
        if (mx >= bt->x && mx <= bt->x + bt->w && my >= bt->y && my <= bt->y + bt->h) {
            return bt->id;
        }
    }
    return HUD_BTN_NONE;
}

static int is_button_active(HudButtonId id, const HudState *st) {
    switch (id) {
        case HUD_BTN_ORBIT:  return st->gizmo_mode == GIZMO_NONE;
        case HUD_BTN_MOVE:   return st->gizmo_mode == GIZMO_MOVE;
        case HUD_BTN_ROTATE: return st->gizmo_mode == GIZMO_ROTATE;
        case HUD_BTN_SCALE:  return st->gizmo_mode == GIZMO_SCALE;
        case HUD_BTN_WIRE:   return st->wireframe;
        case HUD_BTN_NORM:   return st->show_normals;
        case HUD_BTN_GRID:   return st->show_grid;
        case HUD_BTN_SPIN:   return st->auto_rotate;
        default:             return 0;
    }
}

void hud_gl_draw(HudGl *hud, int win_w, int win_h, const HudState *st) {
    if (!hud || !hud->program || win_w <= 0 || win_h <= 0) return;
    hud_gl_layout(hud, win_w);

    HudBuf buf;
    memset(&buf, 0, sizeof(buf));

    /* Top toolbar background */
    hb_rect(&buf, 0.0f, 0.0f, (float)win_w, 44.0f, 0.055f, 0.067f, 0.094f, 0.90f);
    hb_rect(&buf, 0.0f, 43.0f, (float)win_w, 1.0f, 0.16f, 0.20f, 0.27f, 1.0f);

    /* Buttons */
    const float tscale = 1.6f;
    for (int i = 0; i < hud->button_count; ++i) {
        const HudButton *bt = &hud->buttons[i];
        int active = is_button_active(bt->id, st);
        int hover = (bt->id == hud->hover_btn);

        if (active) {
            hb_rect(&buf, bt->x, bt->y, bt->w, bt->h, 0.09f, 0.24f, 0.34f, 0.95f);
            hb_border(&buf, bt->x, bt->y, bt->w, bt->h, 1.0f, 0.22f, 0.74f, 0.97f, 1.0f);
        } else if (hover) {
            hb_rect(&buf, bt->x, bt->y, bt->w, bt->h, 0.14f, 0.17f, 0.23f, 0.95f);
            hb_border(&buf, bt->x, bt->y, bt->w, bt->h, 1.0f, 0.35f, 0.42f, 0.55f, 1.0f);
        } else {
            hb_rect(&buf, bt->x, bt->y, bt->w, bt->h, 0.09f, 0.11f, 0.15f, 0.92f);
            hb_border(&buf, bt->x, bt->y, bt->w, bt->h, 1.0f, 0.17f, 0.21f, 0.28f, 1.0f);
        }

        float tw = text_width(bt->label, tscale);
        float tx = bt->x + (bt->w - tw) * 0.5f;
        float ty = bt->y + (bt->h - 7.0f * tscale) * 0.5f;
        if (active) hb_text(&buf, tx, ty, tscale, bt->label, 0.42f, 0.85f, 1.0f, 1.0f);
        else        hb_text(&buf, tx, ty, tscale, bt->label, 0.86f, 0.89f, 0.94f, 1.0f);
    }

    /* Bottom telemetry bar */
    float by = (float)win_h - 28.0f;
    hb_rect(&buf, 0.0f, by, (float)win_w, 28.0f, 0.055f, 0.067f, 0.094f, 0.88f);
    hb_rect(&buf, 0.0f, by, (float)win_w, 1.0f, 0.16f, 0.20f, 0.27f, 1.0f);

    const char *axis_s = "NONE";
    if (st->active_axis == GIZMO_AXIS_X) axis_s = "X";
    else if (st->active_axis == GIZMO_AXIS_Y) axis_s = "Y";
    else if (st->active_axis == GIZMO_AXIS_Z) axis_s = "Z";
    else if (st->active_axis == GIZMO_AXIS_ALL) axis_s = "ALL";

    char status[256];
    snprintf(status, sizeof(status),
             "POS %.2f,%.2f,%.2f  ROT %.0f,%.0f,%.0f  SCL %.2f,%.2f,%.2f  |  AXIS %s  |  TRIS %zu  TEX %zu",
             st->transform.position.x, st->transform.position.y, st->transform.position.z,
             st->transform.rotation.x, st->transform.rotation.y, st->transform.rotation.z,
             st->transform.scale.x, st->transform.scale.y, st->transform.scale.z,
             axis_s, st->triangles, st->textures);
    hb_text(&buf, 12.0f, by + 9.0f, 1.5f, status, 0.68f, 0.74f, 0.84f, 1.0f);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(hud->program);
    glUniform2f(glGetUniformLocation(hud->program, "uScreen"), (GLfloat)win_w, (GLfloat)win_h);
    glBindVertexArray(hud->vao);
    glBindBuffer(GL_ARRAY_BUFFER, hud->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(buf.count * 6 * sizeof(float)), buf.data, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)buf.count);
    glBindVertexArray(0);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    free(buf.data);
}

void hud_gl_destroy(HudGl *hud) {
    if (hud->vao) glDeleteVertexArrays(1, &hud->vao);
    if (hud->vbo) glDeleteBuffers(1, &hud->vbo);
    if (hud->program) glDeleteProgram(hud->program);
    memset(hud, 0, sizeof(*hud));
}
