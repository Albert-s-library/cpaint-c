/* ui.c - viewport, bar, colour screen, brush screen and tiny bitmap text */
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "ui.h"
#include "color.h"
#include "font_data.h"

#define UI_BG    0x18E3u   /* dark grey  */
#define UI_BG2   0x0000u   /* black      */
#define UI_FG    0xFFFFu
#define UI_DIM   0x8410u
#define UI_ACC   0xF800u

/* main screen bar */
#define ROW1_Y   (VIEW_H)         /* 480 */
#define ROW1_H   22
#define BTN_W    45
#define ROW2_Y   504
#define SW_W     20
#define SW_H    21

/* colour screen */
#define CS_H_X   8
#define CS_H_W   304
#define CS_H_Y   26
#define CS_H_H   26
#define CS_S_Y   58
#define CS_V_Y   90
#define CS_PREV_X 8
#define CS_PREV_Y 124
#define CS_PREV_S 72
#define CS_PAL_Y  218
#define CS_PAL_H  36
#define CS_REC_Y  278
#define CS_BTN_Y  460
#define CS_BTN_H  48

/* brush screen */
#define BS_ROW_Y0 44
#define BS_ROW_H  80
#define BS_TRACK_H 22

/* ------------------------------------------------------------- primitives */

void ui_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t col)
{
    int yy, xx;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (yy = 0; yy < h; yy++) {
        uint16_t *row = fb + (size_t)(y + yy) * SCREEN_W + x;
        for (xx = 0; xx < w; xx++)
            row[xx] = col;
    }
}

void ui_frame(uint16_t *fb, int x, int y, int w, int h, uint16_t col)
{
    ui_fill(fb, x, y, w, 1, col);
    ui_fill(fb, x, y + h - 1, w, 1, col);
    ui_fill(fb, x, y, 1, h, col);
    ui_fill(fb, x + w - 1, y, 1, h, col);
}

int ui_text(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale)
{
    int cx = x;
    while (s && *s) {
        unsigned char ch = (unsigned char)toupper((int)(unsigned char)*s++);
        uint16_t bits = font_glyphs[ch & 0x7F];
        int r, c;
        for (r = 0; r < 5; r++) {
            for (c = 0; c < 3; c++) {
                if (bits & (uint16_t)(1u << (r * 3 + c)))
                    ui_fill(fb, cx + c * scale, y + r * scale, scale, scale, col);
            }
        }
        cx += 4 * scale;
    }
    return cx - x;
}

/* ---------------------------------------------------------------- layout */

void ui_screen_to_canvas(const cp_app *a, int sx, int sy, int *cx, int *cy)
{
    int z = a->zoom > 0 ? a->zoom : 1;
    *cx = (sx + a->pan_x) / z;
    *cy = (sy + a->pan_y) / z;
}

int ui_bar_button(int x, int y)
{
    int i;
    if (y < ROW1_Y || y >= ROW1_Y + ROW1_H)
        return -1;
    for (i = 0; i < BTN_COLOR; i++) {
        if (x >= i * BTN_W && x < (i + 1) * BTN_W)
            return i;
    }
    if (x >= BTN_COLOR * BTN_W)
        return BTN_COLOR;
    return -1;
}

int ui_bar_swatch(int x, int y)
{
    if (y < ROW2_Y || y >= ROW2_Y + SW_H)
        return -1;
    if (x < 0 || x >= SW_W * 16)
        return -1;
    return x / SW_W;
}

/* -------------------------------------------------------------- viewport */

static void render_view_rect(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    const cp_layer *bot = &a->cv.l[0];
    const cp_layer *top = &a->cv.l[1];
    int v0 = a->vis[0], v1 = a->vis[1];
    int z = a->zoom > 0 ? a->zoom : 1;
    int sy, sx;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > VIEW_H) y1 = VIEW_H;
    if (x0 >= x1 || y0 >= y1)
        return;

    for (sy = y0; sy < y1; sy++) {
        int cy = (sy + a->pan_y) / z;
        uint16_t *row = fb + (size_t)sy * SCREEN_W;
        if (cy < 0 || cy >= CP_H) {
            for (sx = x0; sx < x1; sx++)
                row[sx] = BG_COLOR;
            continue;
        }
        for (sx = x0; sx < x1; sx++) {
            int cx = (sx + a->pan_x) / z;
            uint16_t c = BG_COLOR;
            if (cx >= 0 && cx < CP_W) {
                size_t i = (size_t)cy * CP_W + cx;
                if (v1 && top->msk[i])
                    c = top->col[i];
                else if (v0 && bot->msk[i])
                    c = bot->col[i];
            }
            row[sx] = c;
        }
    }

    if (z >= 4) {
        int x, y;
        for (x = x0; x < x1; x++) {
            if ((x + a->pan_x) % z)
                continue;
            for (y = y0; y < y1; y++)
                fb[(size_t)y * SCREEN_W + x] = 0xC618;
        }
        for (y = y0; y < y1; y++) {
            if ((y + a->pan_y) % z)
                continue;
            for (x = x0; x < x1; x++)
                fb[(size_t)y * SCREEN_W + x] = 0xC618;
        }
    }
}

void ui_render_view_rect(cp_app *a, int x0, int y0, int x1, int y1)
{
    render_view_rect(a, plat_fb(), x0, y0, x1, y1);
}

/* ------------------------------------------------------------- main bar */

static const char *BUTTON_LABELS[BTN_COLOR + 1] = {
    "PEN", "ERS", "FILL", "PICK", "PAN", "BRSH", "COLR"
};

static void render_bar(cp_app *a, uint16_t *fb)
{
    int i;

    ui_fill(fb, 0, ROW1_Y, SCREEN_W, SCREEN_H - ROW1_Y, UI_BG2);

    for (i = 0; i <= BTN_COLOR; i++) {
        int x = i * BTN_W;
        int w = BTN_W;
        int active = 0;
        if (i == BTN_PEN) active = a->tool == TOOL_PENCIL;
        if (i == BTN_ERASE) active = a->tool == TOOL_ERASER;
        if (i == BTN_FILL) active = a->tool == TOOL_FILL;
        if (i == BTN_PICK) active = a->tool == TOOL_PICK;
        if (i == BTN_PAN) active = a->tool == TOOL_PAN;
        if (i == BTN_COLOR) {
            x = BTN_COLOR * BTN_W;
            w = SCREEN_W - x;
        }
        ui_fill(fb, x + 1, ROW1_Y + 1, w - 2, ROW1_H - 2, active ? 0x4208 : UI_BG);
        if (active)
            ui_frame(fb, x + 1, ROW1_Y + 1, w - 2, ROW1_H - 2, UI_FG);
        ui_text(fb, x + 6, ROW1_Y + 6, BUTTON_LABELS[i], UI_FG, 2);
    }

    for (i = 0; i < 16; i++) {
        int x = i * SW_W;
        uint16_t c = UI_DIM;
        int used = 1;
        if (i < CP_PAL) {
            c = a->pal.pal[i];
        } else {
            int r = i - CP_PAL;
            if (r < a->pal.n_recent)
                c = a->pal.recent[r];
            else
                used = 0;
        }
        ui_fill(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, c);
        ui_frame(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, 0x0000);
        if (used && c == a->pal.cur)
            ui_frame(fb, x, ROW2_Y, SW_W, SW_H, UI_FG);
    }
    ui_fill(fb, 0, ROW1_Y, SCREEN_W, 1, UI_FG);
}

static void render_status(cp_app *a, uint16_t *fb)
{
    static const char *TOOL_NAMES[TOOL_COUNT] = {
        "PENCIL", "ERASER", "FILL", "PICK", "PAN"
    };
    char l1[32], l2[32];

    snprintf(l1, sizeof(l1), "%s %dPX", TOOL_NAMES[a->tool], a->size);
    snprintf(l2, sizeof(l2), "L%d %s %dX U%d R%d", a->cv.active + 1,
             a->vis[a->cv.active] ? "ON" : "OFF", a->zoom, a->undo.n, a->undo.nr);

    ui_fill(fb, 2, 2, 132, 30, 0x0000);
    ui_text(fb, 5, 5, l1, UI_FG, 2);
    ui_text(fb, 5, 18, l2, UI_FG, 2);
}

static void render_help(cp_app *a, uint16_t *fb)
{
    static const char *lines[] = {
        "1-5 TOOLS",
        " 1 PEN 2 ERASE 3 FILL",
        " 4 PICK 5 PAN",
        "TAP BRSH / COLR BUTTONS",
        "Z UNDO  SHIFT+Z REDO",
        "X LAYER  Y VISIBILITY",
        "EXE ZOOM   ARROWS PAN",
        "+/- BRUSH SIZE",
        "6-8 FILE DIALOG",
        "0 HELP  CLEAR EXIT"
    };
    int n = (int)(sizeof(lines) / sizeof(lines[0]));
    int i;
    int w = 272, h = n * 18 + 34;
    int x = (SCREEN_W - w) / 2;
    int y = (VIEW_H - h) / 2;

    (void)a;
    ui_fill(fb, x, y, w, h, 0x0000);
    ui_frame(fb, x, y, w, h, UI_FG);
    ui_text(fb, x + 12, y + 8, "CP PAINT - KEYS", UI_ACC, 2);
    for (i = 0; i < n; i++)
        ui_text(fb, x + 12, y + 28 + i * 18, lines[i], UI_FG, 2);
}

/* --------------------------------------------------------- colour screen */

static int bar_value_to_x(int value, int max)
{
    return CS_BAR_X + value * (CS_BAR_W - 1) / max;
}

static uint16_t color_bar_px(cp_app *a, int bar, int x)
{
    int max = a->ce.mode == 0 ? 255 : 31;
    int v = (x - CS_BAR_X) * max / (CS_BAR_W - 1);
    int r, g, b;

    if (v < 0) v = 0;
    if (v > max) v = max;

    if (a->ce.mode == 0) {
        if (bar == 1)
            col_hsv_to_rgb555(v, 255, 255, &r, &g, &b);
        else if (bar == 2)
            col_hsv_to_rgb555(a->ce.h, v, a->ce.v, &r, &g, &b);
        else
            col_hsv_to_rgb555(a->ce.h, a->ce.s, v, &r, &g, &b);
    } else {
        r = bar == 1 ? v : 0;
        g = bar == 2 ? v : 0;
        b = bar == 3 ? v : 0;
    }
    return col_rgb555_to_565(r, g, b);
}

static void color_bar(uint16_t *fb, cp_app *a, int bar, int y)
{
    int x, yy;
    for (x = 0; x < CS_BAR_W; x++) {
        uint16_t c = color_bar_px(a, bar, CS_BAR_X + x);
        for (yy = 0; yy < CS_H_H; yy++)
            fb[(size_t)(y + yy) * SCREEN_W + CS_BAR_X + x] = c;
    }
    ui_frame(fb, CS_BAR_X - 1, y - 1, CS_BAR_W + 2, CS_H_H + 2, UI_FG);
}

static void color_mark(uint16_t *fb, cp_app *a, int bar, int y)
{
    int value, max, x;

    if (a->ce.mode == 0) {
        value = bar == 1 ? a->ce.h : (bar == 2 ? a->ce.s : a->ce.v);
        max = 255;
    } else {
        value = bar == 1 ? a->ce.r : (bar == 2 ? a->ce.g : a->ce.b);
        max = 31;
    }
    x = bar_value_to_x(value, max);
    ui_fill(fb, x - 1, y - 3, 3, CS_H_H + 6, 0x0000);
    ui_fill(fb, x, y - 2, 1, CS_H_H + 4, UI_FG);
}

static void color_mode_button(uint16_t *fb, cp_app *a)
{
    ui_fill(fb, 248, 2, 64, 20, UI_BG);
    ui_frame(fb, 248, 2, 64, 20, UI_FG);
    ui_text(fb, 258, 7, a->ce.mode == 0 ? "HSV" : "RGB", UI_FG, 2);
}

void ui_render_color(cp_app *a)
{
    static const char *LBL_H[3] = {"H", "S", "V"};
    static const char *LBL_R[3] = {"R", "G", "B"};
    uint16_t *fb = plat_fb();
    uint16_t cur = col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b);
    char text[32];
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text(fb, 8, 4, "COLOR", UI_ACC, 2);
    color_mode_button(fb, a);

    for (i = 1; i <= 3; i++) {
        int y = CS_H_Y + (i - 1) * 32;
        ui_text(fb, 8, y + 8, a->ce.mode == 0 ? LBL_H[i - 1] : LBL_R[i - 1],
                UI_DIM, 2);
        color_bar(fb, a, i, y);
        color_mark(fb, a, i, y);
    }

    ui_fill(fb, CS_PREV_X, CS_PREV_Y, CS_PREV_S, CS_PREV_S, cur);
    ui_frame(fb, CS_PREV_X - 1, CS_PREV_Y - 1, CS_PREV_S + 2, CS_PREV_S + 2, UI_FG);

    snprintf(text, sizeof(text), "RGB %d %d %d", a->ce.r, a->ce.g, a->ce.b);
    ui_text(fb, 88, 130, text, UI_FG, 2);
    if (a->ce.mode == 0)
        snprintf(text, sizeof(text), "H %d S %d V %d", a->ce.h, a->ce.s, a->ce.v);
    else
        snprintf(text, sizeof(text), "0-31 PER CHANNEL");
    ui_text(fb, 88, 150, text, UI_DIM, 1);

    ui_text(fb, 8, 204, "PALETTE", UI_DIM, 1);
    ui_text(fb, 8, 264, "RECENT", UI_DIM, 1);

    for (i = 0; i < CP_PAL; i++) {
        int x = 8 + i * 37;
        ui_fill(fb, x, CS_PAL_Y, 36, CS_PAL_H, a->pal.pal[i]);
        ui_frame(fb, x - 1, CS_PAL_Y - 1, 38, CS_PAL_H + 2,
                 a->pal.pal[i] == cur ? UI_FG : UI_DIM);
    }
    for (i = 0; i < CP_RECENT; i++) {
        int x = 8 + i * 37;
        uint16_t c = i < a->pal.n_recent ? a->pal.recent[i] : 0x3186;
        ui_fill(fb, x, CS_REC_Y, 36, CS_PAL_H, c);
        ui_frame(fb, x - 1, CS_REC_Y - 1, 38, CS_PAL_H + 2,
                 (i < a->pal.n_recent && a->pal.recent[i] == cur) ? UI_FG : UI_DIM);
    }

    ui_fill(fb, 8, 330, 304, 96, cur);
    ui_frame(fb, 7, 329, 306, 98, UI_FG);
    {
        int vr = (a->ce.r << 3) | (a->ce.r >> 2);
        int vg = (a->ce.g << 3) | (a->ce.g >> 2);
        int vb = (a->ce.b << 3) | (a->ce.b >> 2);
        uint16_t label = (vr * 30 + vg * 59 + vb * 11 < 14000) ? 0xFFFF : 0x0000;
        ui_text(fb, 16, 340, "CURRENT", label, 2);
    }

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

int ui_color_hit(int x, int y)
{
    if (x >= 248 && y >= 2 && y < 22)
        return CH_MODE;
    if (y >= CS_H_Y - 2 && y < CS_H_Y + CS_H_H + 2)
        return CH_HUE;
    if (y >= CS_H_Y + 32 - 2 && y < CS_H_Y + 32 + CS_H_H + 2)
        return CH_SAT;
    if (y >= CS_H_Y + 64 - 2 && y < CS_H_Y + 64 + CS_H_H + 2)
        return CH_VAL;
    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return x < 160 ? CH_CANCEL : CH_OK;
    return CH_NONE;
}

int ui_color_swatch(int x, int y)
{
    int i;
    if (y >= CS_PAL_Y && y < CS_PAL_Y + CS_PAL_H) {
        i = (x - 8) / 37;
        if (i >= 0 && i < CP_PAL)
            return i;
    }
    if (y >= CS_REC_Y && y < CS_REC_Y + CS_PAL_H) {
        i = (x - 8) / 37;
        if (i >= 0 && i < CP_RECENT)
            return CP_PAL + i;
    }
    return -1;
}

/* ---------------------------------------------------------- brush screen */

static int slider_value_range(int which, int *lo, int *hi)
{
    switch (which) {
    case BR_SIZE:    *lo = 1; *hi = 16; break;
    case BR_SPACING: *lo = 1; *hi = 16; break;
    case BR_OPACITY: *lo = 0; *hi = 100; break;
    case BR_FLOW:    *lo = 0; *hi = 100; break;
    default: return 0;
    }
    return 1;
}

int ui_brush_value(int slider, int x)
{
    int lo, hi, v;
    if (!slider_value_range(slider, &lo, &hi))
        return 0;
    x = x < 8 ? 8 : (x > 311 ? 311 : x);
    v = lo + (x - 8) * (hi - lo) / (304 - 1);
    return v;
}

int ui_brush_hit(int x, int y)
{
    int i;
    (void)x;
    for (i = 0; i < BR_COUNT; i++) {
        int ty = BS_ROW_Y0 + i * BS_ROW_H;
        if (y >= ty + 18 && y < ty + 18 + BS_TRACK_H + 6)
            return i;
    }
    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return x < 160 ? CH_CANCEL : CH_OK;
    return -1;
}

static int brush_get(const cp_app *a, int which)
{
    switch (which) {
    case BR_SIZE: return a->size;
    case BR_SPACING: return a->spacing;
    case BR_OPACITY: return a->opacity;
    default: return a->flow;
    }
}

void ui_render_brush(cp_app *a)
{
    static const char *NAMES[BR_COUNT] = {"SIZE", "SPACING", "OPACITY", "FLOW"};
    uint16_t *fb = plat_fb();
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text(fb, 8, 4, "BRUSH", UI_ACC, 2);

    for (i = 0; i < BR_COUNT; i++) {
        int y = BS_ROW_Y0 + i * BS_ROW_H;
        int lo, hi, val = brush_get(a, i);
        int pos, x;
        char buf[8];

        slider_value_range(i, &lo, &hi);
        ui_text(fb, 8, y, NAMES[i], a->br_sel == i ? UI_ACC : UI_FG, 2);
        snprintf(buf, sizeof(buf), "%d", val);
        ui_text(fb, 270, y, buf, UI_FG, 2);

        ui_fill(fb, 8, y + 18, 304, BS_TRACK_H, UI_BG);
        ui_frame(fb, 7, y + 17, 306, BS_TRACK_H + 2, UI_DIM);
        pos = (val - lo) * (304 - 1) / (hi - lo);
        ui_fill(fb, 8, y + 18, pos, BS_TRACK_H, UI_ACC);
        for (x = 0; x < BS_TRACK_H; x++)
            ui_fill(fb, 8 + pos - 3, y + 18 + x, 7, 1, UI_FG);
    }

    ui_text(fb, 8, 372, "TAP OR DRAG A SLIDER", UI_DIM, 1);
    ui_text(fb, 8, 386, "OPACITY 100 = HARD", UI_DIM, 1);
    ui_text(fb, 8, 400, "FLOW = PAINT PER STAMP", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

/* ------------------------------------------------------------ file dialog */

#define FILE_GRID_Y 70
#define FILE_CELL_W 40
#define FILE_CELL_H 44

static const char FILE_KEYS[40] = {
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H',
    'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X',
    'Y', 'Z', '0', '1', '2', '3', '4', '5',
    '6', '7', '8', '9', '.', '_', '-', '#'
};
#define FILE_KEY_DEL 39

static void file_field(uint16_t *fb, cp_app *a)
{
    int n = (int)strlen(a->fname);
    int tx = 12;

    ui_fill(fb, 8, 28, 304, 30, 0x0000);
    ui_frame(fb, 7, 27, 306, 32, UI_FG);
    /* show the tail if the name is long */
    if (n > 18) {
        tx = 12;
        ui_text(fb, tx, 36, a->fname + (n - 18), UI_FG, 2);
        n = 18;
    } else {
        ui_text(fb, tx, 36, a->fname, UI_FG, 2);
    }
    ui_fill(fb, tx + n * 8 + 2, 34, 6, 16, UI_ACC);   /* caret */
}

void ui_render_file(cp_app *a)
{
    static const char *MODE[3] = {"SAVE", "LOAD", "BMP"};
    uint16_t *fb = plat_fb();
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text(fb, 8, 4, "FILE", UI_ACC, 2);
    ui_text(fb, 200, 6, MODE[a->file_mode], UI_FG, 2);

    file_field(fb, a);

    for (i = 0; i < 40; i++) {
        int x = (i % 8) * FILE_CELL_W;
        int y = FILE_GRID_Y + (i / 8) * FILE_CELL_H;
        char label[2];

        ui_fill(fb, x + 1, y + 1, FILE_CELL_W - 2, FILE_CELL_H - 2, UI_BG);
        ui_frame(fb, x, y, FILE_CELL_W, FILE_CELL_H, UI_DIM);
        if (i == FILE_KEY_DEL) {
            ui_text(fb, x + 8, y + 18, "DEL", UI_FG, 2);
        } else {
            label[0] = FILE_KEYS[i];
            label[1] = 0;
            ui_text(fb, x + 16, y + 17, label, UI_FG, 2);
        }
    }

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

int ui_file_hit(int x, int y, int *ch)
{
    *ch = 0;
    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return x < 160 ? FH_CANCEL : FH_OK;
    if (y >= FILE_GRID_Y && y < FILE_GRID_Y + 5 * FILE_CELL_H) {
        int col = x / FILE_CELL_W;
        int row = (y - FILE_GRID_Y) / FILE_CELL_H;
        int i;
        if (col < 0 || col > 7 || row < 0 || row > 4)
            return FH_NONE;
        i = row * 8 + col;
        if (i == FILE_KEY_DEL)
            return FH_DEL;
        *ch = FILE_KEYS[i];
        return FH_CHAR;
    }
    return FH_NONE;
}

/* --------------------------------------------------------------- render */

static void render_toast(cp_app *a, uint16_t *fb)
{
    int w = 288, h = 72;
    int x = (SCREEN_W - w) / 2;
    int y = (VIEW_H - h) / 2;

    ui_fill(fb, x, y, w, h, 0x0000);
    ui_frame(fb, x, y, w, h, UI_FG);
    ui_text(fb, x + 12, y + 14, a->toast, UI_FG, 2);
    ui_text(fb, x + 12, y + 44, "TAP TO CLOSE", UI_DIM, 1);
}

void ui_render(cp_app *a)
{
    uint16_t *fb = plat_fb();

    if (a->screen == SCREEN_COLOR) {
        ui_render_color(a);
        return;
    }
    if (a->screen == SCREEN_BRUSH) {
        ui_render_brush(a);
        return;
    }
    if (a->screen == SCREEN_FILE) {
        ui_render_file(a);
        return;
    }

    render_view_rect(a, fb, 0, 0, SCREEN_W, VIEW_H);
    render_bar(a, fb);
    render_status(a, fb);
    if (a->help)
        render_help(a, fb);
    if (a->toast_on)
        render_toast(a, fb);
}
