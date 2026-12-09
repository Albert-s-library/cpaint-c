/* ui.c - viewport, bar, menu panel, selection bar, colour/brush/file screens */
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "sfmt.h"
#include "color.h"
#include "font_data.h"

#define UI_BG    0x18E3u   /* dark grey  */
#define UI_BG2   0x0000u   /* black      */
#define UI_FG    0xFFFFu
#define UI_DIM   0x8410u
#define UI_ACC   0xF800u
#define UI_ON    0x07E0u
#define UI_GRID  0x7BEFu

/* main screen bar */
#define ROW1_Y   (VIEW_H)         /* 480 */
#define ROW1_H   22
#define BTN_W    40
#define ROW2_Y   503
#define SW_W     20
#define SW_H     22

/* menu panel (relative to its own origin) */
#define MP_SWAP_W 56
#define MP_CLOSE_W 34
#define MP_STAT_Y 25
#define MP_PREV_X 72
#define MP_PREV_Y 40
#define MP_PREV_W 80
#define MP_PREV_H 120
#define MP_L1_Y  166
#define MP_L2_Y  190
#define MP_BTN_X0 4
#define MP_BTN_W 106
#define MP_BTN_H 22
#define MP_Y0    218
#define MP_Y1    244
#define MP_Y2    270
#define MP_HELP_Y 296
#define MP_EXIT_Y 380
#define MP_EXIT_H 22

/* selection action bar */
#define SELBAR_Y 456
#define SELBAR_H 22
#define SELBTN_W 45
#define SELBAR_ACTIONS 7

/* colour screen */
#define CS_H_Y   26
#define CS_H_H   26
#define CS_PREV_Y 124
#define CS_PREV_S 72
#define CS_SLOT_Y0 206
#define CS_SLOT_W 36
#define CS_SLOT_H 36
#define CS_T_Y   292
#define CS_T_H   40
#define CS_BTN_Y 460
#define CS_BTN_H 48

/* brush screen */
#define BS_ROW_Y0 44
#define BS_ROW_H  80
#define BS_TRACK_H 22

/* file dialog */
#define FILE_FIELD_Y 28
#define FILE_ROW_Y0 66
#define FILE_ROW_H 36
#define FILE_CELL_W 32
#define FILE_DEL_Y 216
#define FILE_DEL_H 36

/* ------------------------------------------------------------- primitives */

void ui_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t col)
{
    int yy, xx;
    if (w <= 0 || h <= 0)
        return;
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
        unsigned int ch = (unsigned int)(unsigned char)*s++;
        uint16_t bits = font_glyphs[ch & 0x7F];
        int r, c;
        for (r = 0; r < 5; r++) {
            int rowbits = (bits >> (r * 3)) & 7;
            if (!rowbits)
                continue;
            for (c = 0; c < 3; c++) {
                if (rowbits & (1 << c))
                    ui_fill(fb, cx + c * scale, y + r * scale, scale, scale, col);
            }
        }
        cx += 4 * scale;
    }
    return cx - x;
}

/* checkerboard = "no colour" (transparent) */
void ui_swatch(uint16_t *fb, int x, int y, int w, int h, const cp_color *c)
{
    if (c->a == 0) {
        int yy, xx;
        for (yy = 0; yy < h; yy += 4) {
            for (xx = 0; xx < w; xx += 4) {
                uint16_t col = (((xx / 4) + (yy / 4)) & 1) ? 0x0000 : UI_FG;
                ui_fill(fb, x + xx, y + yy, 4, 4, col);
            }
        }
        ui_fill(fb, x, y + h / 2 - 1, w, 2, UI_ACC);   /* red bar = empty */
    } else {
        ui_fill(fb, x, y, w, h, c->col);
    }
}

static void text_center(uint16_t *fb, int x, int y, int w,
                        const char *s, uint16_t col, int scale)
{
    int tw = 4 * scale * (int)strlen(s);
    ui_text(fb, x + (w - tw) / 2, y, s, col, scale);
}

/* --------------------------------------------------------------- layout */

void ui_screen_to_canvas(const cp_app *a, int sx, int sy, int *cx, int *cy)
{
    int z = a->zoom > 0 ? a->zoom : 1;
    *cx = (sx + a->pan_x) / z;
    *cy = (sy + a->pan_y) / z;
}

void ui_canvas_to_screen(const cp_app *a, int cx, int cy, int *sx, int *sy)
{
    int z = a->zoom > 0 ? a->zoom : 1;
    *sx = cx * z - a->pan_x;
    *sy = cy * z - a->pan_y;
}

int ui_bar_button(int x, int y)
{
    if (y < ROW1_Y || y >= ROW1_Y + ROW1_H)
        return -1;
    if (x < 0 || x >= BTN_W * BTN_COUNT)
        return -1;
    return x / BTN_W;
}

int ui_bar_swatch(int x, int y)
{
    if (y < ROW2_Y || y >= ROW2_Y + SW_H)
        return -1;
    if (x < 0 || x >= SW_W * CP_SLOTS)
        return -1;
    return x / SW_W;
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
    if (y >= CS_T_Y && y < CS_T_Y + CS_T_H) {
        if (x < 104)
            return CH_T;
        if (x < 208)
            return CH_CLR;
        if (x < 312)
            return CH_COVER;
        return CH_NONE;
    }
    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return x < 160 ? CH_CANCEL : CH_OK;
    return CH_NONE;
}

int ui_color_slot(int x, int y)
{
    int row, col, i;

    if (y < CS_SLOT_Y0 || y >= CS_SLOT_Y0 + 2 * CS_SLOT_H)
        return -1;
    row = (y - CS_SLOT_Y0) / CS_SLOT_H;
    col = (x - 8) / CS_SLOT_W;
    if (col < 0 || col >= 8)
        return -1;
    i = row * 8 + col;
    return (i < CP_SLOTS) ? i : -1;
}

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
    int lo, hi;
    if (!slider_value_range(slider, &lo, &hi))
        return 0;
    x = x < 8 ? 8 : (x > 311 ? 311 : x);
    return lo + (x - 8) * (hi - lo) / (304 - 1);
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

int ui_sel_hit(int x, int y)
{
    int i;
    if (y < SELBAR_Y || y >= SELBAR_Y + SELBAR_H || x < 0)
        return SB_NONE;
    i = x / SELBTN_W;
    if (i < 0 || i >= SELBAR_ACTIONS)
        return SB_NONE;
    return SB_MOVE + i;
}

/* ---------------------------------------------------------------- menus */

int ui_menu_hit(const cp_app *a, int x, int y)
{
    int mx = a->menu_side ? (SCREEN_W - MENU_W) : 0;

    if (!a->menu_open)
        return MI_NONE;
    if (x < mx || x >= mx + MENU_W || y < 0 || y >= MENU_H)
        return MI_NONE;
    x -= mx;

    if (y >= 2 && y < 22) {
        if (x < MP_SWAP_W)
            return MI_SWAP;
        if (x >= MENU_W - MP_CLOSE_W - 2)
            return MI_CLOSE;
        return MI_NONE;
    }
    if (y >= MP_L1_Y && y < MP_L1_Y + MP_BTN_H)
        return (x >= MP_BTN_X0 + MP_BTN_W + 4) ? MI_EYE1 : MI_L1;
    if (y >= MP_L2_Y && y < MP_L2_Y + MP_BTN_H)
        return (x >= MP_BTN_X0 + MP_BTN_W + 4) ? MI_EYE2 : MI_L2;
    if (y >= MP_Y0 && y < MP_Y0 + MP_BTN_H) {
        if (x < MP_BTN_X0 + MP_BTN_W)
            return MI_CLEAR;
        return MI_MERGE;
    }
    if (y >= MP_Y1 && y < MP_Y1 + MP_BTN_H) {
        if (x < MP_BTN_X0 + MP_BTN_W)
            return MI_SWITCH;
        return MI_HIDE;
    }
    if (y >= MP_Y2 && y < MP_Y2 + MP_BTN_H) {
        if (x < MP_BTN_X0 + MP_BTN_W)
            return MI_COLOR;
        return MI_BRUSH;
    }
    if (y >= MP_EXIT_Y && y < MP_EXIT_Y + MP_EXIT_H) {
        if (x < MENU_W / 2)
            return MI_PTR;
        return MI_EXIT;
    }
    return MI_NONE;
}

/* -------------------------------------------------------------- viewport */

static void draw_grid(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    int z = a->zoom;
    int x, y;

    if (z < 6)                     /* 4x is too dense for a grid */
        return;
    for (x = x0; x < x1; x++) {
        if ((x + a->pan_x) % z)
            continue;
        for (y = y0; y < y1; y++)
            fb[(size_t)y * SCREEN_W + x] = UI_GRID;
    }
    for (y = y0; y < y1; y++) {
        if ((y + a->pan_y) % z)
            continue;
        for (x = x0; x < x1; x++)
            fb[(size_t)y * SCREEN_W + x] = UI_GRID;
    }
}

static void draw_view_rect(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    int sy, sx;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > VIEW_H) y1 = VIEW_H;
    if (x0 >= x1 || y0 >= y1)
        return;

    for (sy = y0; sy < y1; sy++) {
        int cy = a->mapy[sy];
        uint16_t *row = fb + (size_t)sy * SCREEN_W;
        if (cy < 0) {
            for (sx = x0; sx < x1; sx++)
                row[sx] = BG_COLOR;
            continue;
        }
        {
            const uint16_t *src = a->cache + (size_t)cy * CP_W;
            for (sx = x0; sx < x1; sx++) {
                int cx = a->mapx[sx];
                row[sx] = (cx < 0) ? BG_COLOR : src[cx];
            }
        }
    }
    draw_grid(a, fb, x0, y0, x1, y1);
}

static void draw_ptr(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    int sx, sy, d;

    if (!a->ptr_on)
        return;
    ui_canvas_to_screen(a, a->ptr_x, a->ptr_y, &sx, &sy);
    sx += a->zoom / 2;
    sy += a->zoom / 2;
    if (sx - 8 >= x1 || sx + 8 < x0 || sy - 8 >= y1 || sy + 8 < y0)
        return;
    if (sx < -8 || sy < -8 || sx > SCREEN_W + 8 || sy > VIEW_H + 8)
        return;
    for (d = -8; d <= 8; d++) {
        if (d >= -3 && d <= 3)
            continue;
        ui_fill(fb, sx + d, sy, 1, 1, UI_FG);
        ui_fill(fb, sx, sy + d, 1, 1, UI_FG);
    }
    ui_frame(fb, sx - 3, sy - 3, 7, 7, UI_BG2);
    ui_fill(fb, sx, sy, 1, 1, UI_ACC);
}

static void draw_sel_marker(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    int rx0, ry0, rx1, ry1, i;
    int ax0, ay0, ax1, ay1;

    if (a->sel_state == SEL_NONE)
        return;
    if (a->sel_state == SEL_FLOAT) {
        rx0 = a->clip_ox; ry0 = a->clip_oy;
        rx1 = a->clip_ox + a->clip_w; ry1 = a->clip_oy + a->clip_h;
    } else {
        rx0 = a->sel_x0; ry0 = a->sel_y0;
        rx1 = a->sel_x1; ry1 = a->sel_y1;
    }
    ui_canvas_to_screen(a, rx0, ry0, &ax0, &ay0);
    ui_canvas_to_screen(a, rx1, ry1, &ax1, &ay1);
    if (ax1 < x0 || ax0 >= x1 || ay1 < y0 || ay0 >= y1)
        return;

    for (i = ax0; i < ax1; i++) {
        uint16_t c = (i & 1) ? UI_BG2 : UI_FG;
        ui_fill(fb, i, ay0, 1, 1, c);
        ui_fill(fb, i, ay1 - 1, 1, 1, c);
    }
    for (i = ay0; i < ay1; i++) {
        uint16_t c = (i & 1) ? UI_BG2 : UI_FG;
        ui_fill(fb, ax0, i, 1, 1, c);
        ui_fill(fb, ax1 - 1, i, 1, 1, c);
    }
}

/* ------------------------------------------------------------- main bar */

static const char *BUTTON_LABELS[BTN_COUNT] = {
    "PEN", "ERS", "FIL", "PIK", "SEL", "PAN", "BRS", "COL"
};

static void draw_bar(cp_app *a, uint16_t *fb)
{
    int i;

    ui_fill(fb, 0, ROW1_Y, SCREEN_W, SCREEN_H - ROW1_Y, UI_BG2);

    for (i = 0; i < BTN_COUNT; i++) {
        int x = i * BTN_W;
        int active = 0;
        switch (i) {
        case BTN_PEN:   active = a->tool == TOOL_PENCIL; break;
        case BTN_ERASE: active = a->tool == TOOL_ERASER; break;
        case BTN_FILL:  active = a->tool == TOOL_FILL;   break;
        case BTN_PICK:  active = a->tool == TOOL_PICK;   break;
        case BTN_SEL:   active = a->tool == TOOL_SELECT; break;
        case BTN_PAN:   active = a->tool == TOOL_PAN;    break;
        default: break;
        }
        ui_fill(fb, x + 1, ROW1_Y + 1, BTN_W - 2, ROW1_H - 2, active ? 0x39E7 : UI_BG);
        if (active)
            ui_frame(fb, x + 1, ROW1_Y + 1, BTN_W - 2, ROW1_H - 2, UI_FG);
        text_center(fb, x, ROW1_Y + 6, BTN_W, BUTTON_LABELS[i], UI_FG, 2);
    }

    for (i = 0; i < CP_SLOTS; i++) {
        int x = i * SW_W;
        ui_swatch(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, &a->pal.slot[i]);
        if (i == a->pal.cur)
            ui_frame(fb, x, ROW2_Y, SW_W, SW_H, UI_ACC);
        else if (i == a->pal.edit)
            ui_frame(fb, x, ROW2_Y, SW_W, SW_H, UI_FG);
        else
            ui_frame(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, UI_BG);
    }
    ui_fill(fb, 0, ROW1_Y, SCREEN_W, 1, UI_FG);
}

/* the top-left box: status + the menu button the user asked for */
static void draw_menu_box(cp_app *a, uint16_t *fb)
{
    char l1[24], l2[32];

    cp_fmt(l1, sizeof(l1), "MENU L%d", a->cv.active + 1);
    cp_fmt(l2, sizeof(l2), "%dX %dP A%d%s", a->zoom, a->size, a->opacity,
             a->vis[a->cv.active] ? "" : " HID");
    ui_fill(fb, 2, 2, UI_BOX_W, UI_BOX_H, UI_BG2);
    ui_frame(fb, 2, 2, UI_BOX_W, UI_BOX_H, UI_FG);
    ui_text(fb, 7, 6, l1, UI_FG, 2);
    ui_text(fb, 7, 19, l2, UI_DIM, 1);
}

static void panel_button(uint16_t *fb, int x, int y, int w, int h,
                         const char *label, uint16_t bg, uint16_t fg)
{
    ui_fill(fb, x, y, w, h, bg);
    ui_frame(fb, x, y, w, h, UI_DIM);
    text_center(fb, x, y + (h - 10) / 2, w, label, fg, 2);
}

static void draw_preview(cp_app *a, uint16_t *fb, int px, int py)
{
    int x, y;
    for (y = 0; y < MP_PREV_H; y++) {
        int cy = y * CP_H / MP_PREV_H;
        for (x = 0; x < MP_PREV_W; x++) {
            int cx = x * CP_W / MP_PREV_W;
            fb[(size_t)(py + y) * SCREEN_W + px + x] = a->cache[(size_t)cy * CP_W + cx];
        }
    }
    ui_frame(fb, px - 1, py - 1, MP_PREV_W + 2, MP_PREV_H + 2, UI_FG);
}

static void draw_menu_panel(cp_app *a, uint16_t *fb)
{
    static const char *HELP[] = {
        "1 PEN 2 ERS 3 FILL",
        "4 PIK 5 SEL 6 PAN",
        "+/- BRUSH SIZE",
        "EXE ZOOM  ARROWS PAN",
        "= LAYER  X SHOW/HIDE",
        "TAP PAN = ZOOM POINTER",
        "Z UNDO   ^ REDO",
        "7 SAVE 8 LOAD 9 BMP",
        "SEL: DRAG A BOX THEN",
        "MOVE COPY CUT DEL ROT"
    };
    int mx = a->menu_side ? (SCREEN_W - MENU_W) : 0;
    int i;
    char buf[40];

    ui_fill(fb, mx + 1, 1, MENU_W - 2, MENU_H - 2, UI_BG);
    ui_frame(fb, mx, 0, MENU_W, MENU_H, UI_FG);

    panel_button(fb, mx + 2, 2, MP_SWAP_W, 20, "SWAP", 0x2945, UI_FG);
    ui_text(fb, mx + MENU_W / 2 - 20, 6, "MENU", UI_ACC, 2);
    panel_button(fb, mx + MENU_W - MP_CLOSE_W - 2, 2, MP_CLOSE_W, 20, "X", UI_ACC, UI_FG);

    cp_fmt(buf, sizeof(buf), "L%d %s %dX %dPX", a->cv.active + 1,
             a->vis[a->cv.active] ? "ON" : "OFF", a->zoom, a->size);
    ui_text(fb, mx + 6, MP_STAT_Y, buf, UI_DIM, 1);

    draw_preview(a, fb, mx + MP_PREV_X, MP_PREV_Y);

    /* layer rows */
    for (i = 0; i < CP_LAYERS; i++) {
        int y = (i == 0) ? MP_L1_Y : MP_L2_Y;
        char lbl[8];
        cp_fmt(lbl, sizeof(lbl), "L%d", i + 1);
        panel_button(fb, mx + MP_BTN_X0, y, MP_BTN_W, MP_BTN_H, lbl,
                     a->cv.active == i ? 0x39E7 : 0x2104,
                     a->cv.active == i ? UI_FG : UI_DIM);
        panel_button(fb, mx + MP_BTN_X0 + MP_BTN_W + 4, y, MP_BTN_W, MP_BTN_H,
                     a->vis[i] ? "EYE ON" : "EYE OFF", 0x2104,
                     a->vis[i] ? UI_ON : UI_DIM);
    }

    panel_button(fb, mx + MP_BTN_X0, MP_Y0, MP_BTN_W, MP_BTN_H, "CLEAR", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0 + MP_BTN_W + 4, MP_Y0, MP_BTN_W, MP_BTN_H,
                 "MERGE", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0, MP_Y1, MP_BTN_W, MP_BTN_H, "SWITCH", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0 + MP_BTN_W + 4, MP_Y1, MP_BTN_W, MP_BTN_H,
                 "HIDE", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0, MP_Y2, MP_BTN_W, MP_BTN_H, "COLOR", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0 + MP_BTN_W + 4, MP_Y2, MP_BTN_W, MP_BTN_H,
                 "BRUSH", 0x2104, UI_FG);

    for (i = 0; i < (int)(sizeof(HELP) / sizeof(HELP[0])); i++)
        ui_text(fb, mx + 6, MP_HELP_Y + i * 8, HELP[i], UI_DIM, 1);

    ui_fill(fb, mx + 4, MP_EXIT_Y - 6, MENU_W - 8, 1, UI_DIM);
    panel_button(fb, mx + MP_BTN_X0, MP_EXIT_Y, MP_BTN_W, MP_BTN_H,
                 a->ptr_on ? "PTR ON" : "PTR OFF", 0x2104, UI_FG);
    panel_button(fb, mx + MP_BTN_X0 + MP_BTN_W + 4, MP_EXIT_Y, MP_BTN_W,
                 MP_BTN_H, "EXIT", 0xA000, UI_FG);
    ui_text(fb, mx + 6, MP_EXIT_Y + 28, "CP PAINT C  1.2.2", UI_DIM, 1);
}

/* ---- selection action bar ---- */

static const char *SEL_LABELS[SELBAR_ACTIONS] = {
    "MOVE", "COPY", "CUT", "DEL", "ROT", "PASTE", "DONE"
};

static void draw_sel_bar(cp_app *a, uint16_t *fb)
{
    int i;
    if (a->sel_state == SEL_NONE)
        return;
    ui_fill(fb, 0, SELBAR_Y, SCREEN_W, SELBAR_H, UI_BG2);
    ui_fill(fb, 0, SELBAR_Y, SCREEN_W, 1, UI_FG);
    for (i = 0; i < SELBAR_ACTIONS; i++) {
        int x = i * SELBTN_W;
        ui_fill(fb, x + 1, SELBAR_Y + 2, SELBTN_W - 2, SELBAR_H - 4, UI_BG);
        ui_frame(fb, x + 1, SELBAR_Y + 2, SELBTN_W - 2, SELBAR_H - 4, UI_DIM);
        text_center(fb, x, SELBAR_Y + 7, SELBTN_W, SEL_LABELS[i],
                    (i == 0) ? UI_ON : UI_FG, 1);
    }
}

/* ---------------------------------------------------------- colour screen */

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
        r = (bar == 1) ? v : a->ce.r;
        g = (bar == 2) ? v : a->ce.g;
        b = (bar == 3) ? v : a->ce.b;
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
        value = (bar == 1) ? a->ce.h : ((bar == 2) ? a->ce.s : a->ce.v);
        max = 255;
    } else {
        value = (bar == 1) ? a->ce.r : ((bar == 2) ? a->ce.g : a->ce.b);
        max = 31;
    }
    x = bar_value_to_x(value, max);
    ui_fill(fb, x - 1, y - 3, 3, CS_H_H + 6, UI_BG2);
    ui_fill(fb, x, y - 2, 1, CS_H_H + 4, UI_FG);
}

static void color_mode_button(uint16_t *fb, cp_app *a)
{
    ui_fill(fb, 248, 2, 64, 20, UI_BG);
    ui_frame(fb, 248, 2, 64, 20, UI_FG);
    ui_text(fb, 258, 7, a->ce.mode == 0 ? "HSV" : "RGB", UI_FG, 2);
}

static void ui_render_color(cp_app *a)
{
    static const char *LBL_H[3] = {"H", "S", "V"};
    static const char *LBL_R[3] = {"R", "G", "B"};
    uint16_t *fb = plat_fb();
    uint16_t cur = a->ce.a ? col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b) : 0xFFFFu;
    char text[40];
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

    if (a->ce.a) {
        ui_fill(fb, 8, CS_PREV_Y, CS_PREV_S, CS_PREV_S, cur);
        ui_frame(fb, 7, CS_PREV_Y - 1, CS_PREV_S + 2, CS_PREV_S + 2, UI_FG);
        cp_fmt(text, sizeof(text), "R %d", a->ce.r);
        ui_text(fb, 90, CS_PREV_Y + 6, text, UI_FG, 2);
        cp_fmt(text, sizeof(text), "G %d", a->ce.g);
        ui_text(fb, 90, CS_PREV_Y + 26, text, UI_FG, 2);
        cp_fmt(text, sizeof(text), "B %d", a->ce.b);
        ui_text(fb, 90, CS_PREV_Y + 46, text, UI_FG, 2);
        ui_text(fb, 90, CS_PREV_Y + 66, a->ce.mode == 0 ? "HSV" : "0-31", UI_DIM, 1);
    } else {
        cp_color tc;
        tc.col = 0;
        tc.a = 0;
        ui_swatch(fb, 8, CS_PREV_Y, CS_PREV_S, CS_PREV_S, &tc);
        ui_frame(fb, 7, CS_PREV_Y - 1, CS_PREV_S + 2, CS_PREV_S + 2, UI_FG);
        ui_text(fb, 90, CS_PREV_Y + 20, "TRANSPARENT", UI_FG, 2);
        ui_text(fb, 90, CS_PREV_Y + 44, "PAINTS ALPHA 0", UI_DIM, 1);
    }

    ui_text(fb, 8, CS_SLOT_Y0 - 14, "SLOTS", UI_DIM, 1);
    for (i = 0; i < CP_SLOTS; i++) {
        int x = 8 + (i % 8) * CS_SLOT_W;
        int y = CS_SLOT_Y0 + (i / 8) * CS_SLOT_H;
        ui_swatch(fb, x, y, CS_SLOT_W - 2, CS_SLOT_H - 2, &a->pal.slot[i]);
        ui_frame(fb, x - 1, y - 1, CS_SLOT_W + 1, CS_SLOT_H + 1,
                 (i == a->pal.edit) ? UI_ACC : UI_DIM);
    }

    ui_fill(fb, 8, CS_T_Y, 96, CS_T_H, UI_BG);
    ui_frame(fb, 8, CS_T_Y, 96, CS_T_H, UI_FG);
    ui_text(fb, 30, CS_T_Y + 14, "TRANS", UI_FG, 2);

    ui_fill(fb, 112, CS_T_Y, 96, CS_T_H, UI_BG);
    ui_frame(fb, 112, CS_T_Y, 96, CS_T_H, UI_FG);
    ui_text(fb, 128, CS_T_Y + 14, "CLR LAY", UI_FG, 2);

    ui_fill(fb, 216, CS_T_Y, 96, CS_T_H, UI_BG);
    ui_frame(fb, 216, CS_T_Y, 96, CS_T_H, UI_FG);
    ui_text(fb, 236, CS_T_Y + 14, "BASE", UI_FG, 2);

    ui_text(fb, 8, 348, "TRANS = ERASE (ALPHA 0)", UI_DIM, 1);
    ui_text(fb, 8, 360, "OPACITY 0 ALSO ERASES", UI_DIM, 1);
    ui_text(fb, 8, 372, "CLR LAY: LAYER -> CLEAR", UI_DIM, 1);
    ui_text(fb, 8, 384, "BASE: FILL THE LAYER", UI_DIM, 1);
    ui_text(fb, 8, 396, "WITH THE PAPER COLOUR", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

/* ---------------------------------------------------------- brush screen */

static int brush_get(const cp_app *a, int which)
{
    switch (which) {
    case BR_SIZE: return a->size;
    case BR_SPACING: return a->spacing;
    case BR_OPACITY: return a->opacity;
    default: return a->flow;
    }
}

static void ui_render_brush(cp_app *a)
{
    static const char *NAMES[BR_COUNT] = {"SIZE", "SPACING", "OPACITY", "FLOW"};
    uint16_t *fb = plat_fb();
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text(fb, 8, 4, "BRUSH", UI_ACC, 2);

    for (i = 0; i < BR_COUNT; i++) {
        int y = BS_ROW_Y0 + i * BS_ROW_H;
        int lo = 0, hi = 1, val = brush_get(a, i);
        int pos;
        char buf[8];

        slider_value_range(i, &lo, &hi);
        ui_text(fb, 8, y, NAMES[i], a->br_sel == i ? UI_ACC : UI_FG, 2);
        cp_fmt(buf, sizeof(buf), "%d", val);
        ui_text(fb, 270, y, buf, UI_FG, 2);

        ui_fill(fb, 8, y + 18, 304, BS_TRACK_H, UI_BG);
        ui_frame(fb, 7, y + 17, 306, BS_TRACK_H + 2, UI_DIM);
        pos = (val - lo) * (304 - 1) / (hi - lo);
        ui_fill(fb, 8, y + 18, pos, BS_TRACK_H, UI_ACC);
        ui_fill(fb, 8 + pos - 3, y + 18, 7, BS_TRACK_H, UI_FG);
    }

    ui_text(fb, 8, 372, "OPACITY = HOW MUCH ONE STROKE", UI_DIM, 1);
    ui_text(fb, 8, 384, "CAN EVER COVER (THE CEILING)", UI_DIM, 1);
    ui_text(fb, 8, 396, "FLOW = HOW MUCH EACH STAMP ADDS", UI_DIM, 1);
    ui_text(fb, 8, 408, "OPACITY 0 = ERASE", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

/* ------------------------------------------------------------ file dialog */

static const char *FILE_ROWS[4] = {
    "qwertyuiop",
    "asdfghjkl",
    "zxcvbnm._-",
    "1234567890"
};

int ui_file_hit(const cp_app *a, int x, int y, int *ch)
{
    int row, col;

    *ch = 0;
    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return x < 160 ? FH_CANCEL : FH_OK;
    if (y >= FILE_DEL_Y && y < FILE_DEL_Y + FILE_DEL_H)
        return FH_DEL;
    if (y < FILE_ROW_Y0 || y >= FILE_ROW_Y0 + 4 * FILE_ROW_H)
        return FH_NONE;
    col = x / FILE_CELL_W;
    row = (y - FILE_ROW_Y0) / FILE_ROW_H;
    if (col < 0 || col > 9 || row < 0 || row > 3)
        return FH_NONE;
    if (row == 1 && col == 9)
        return FH_CAPS;
    if (col >= (int)strlen(FILE_ROWS[row]))
        return FH_NONE;
    {
        char c = FILE_ROWS[row][col];
        if (c >= 'a' && c <= 'z')
            *ch = a->file_caps ? (c - 'a' + 'A') : c;
        else
            *ch = c;
    }
    return FH_CHAR;
}

static void file_field(uint16_t *fb, cp_app *a)
{
    int n = (int)strlen(a->fname);
    int tx = 12;

    ui_fill(fb, 8, FILE_FIELD_Y, 304, 30, UI_BG2);
    ui_frame(fb, 7, FILE_FIELD_Y - 1, 306, 32, UI_FG);
    if (n > 18) {
        ui_text(fb, tx, FILE_FIELD_Y + 8, a->fname + (n - 18), UI_FG, 2);
        n = 18;
    } else {
        ui_text(fb, tx, FILE_FIELD_Y + 8, a->fname, UI_FG, 2);
    }
    ui_fill(fb, tx + n * 8 + 2, FILE_FIELD_Y + 6, 6, 16, UI_ACC);
    ui_text(fb, 250, 8, a->file_fresh ? "NEW" : "NAME", UI_DIM, 1);
}

static void ui_render_file(cp_app *a)
{
    static const char *MODE[3] = {"SAVE", "LOAD", "BMP"};
    uint16_t *fb = plat_fb();
    int r, c;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text(fb, 8, 4, "FILE", UI_ACC, 2);
    ui_text(fb, 200, 6, MODE[a->file_mode], UI_FG, 2);

    file_field(fb, a);

    for (r = 0; r < 4; r++) {
        int y = FILE_ROW_Y0 + r * FILE_ROW_H;
        for (c = 0; c < 10; c++) {
            int x = c * FILE_CELL_W;
            char label[2];

            ui_fill(fb, x + 1, y + 1, FILE_CELL_W - 2, FILE_ROW_H - 2, UI_BG);
            ui_frame(fb, x, y, FILE_CELL_W, FILE_ROW_H, UI_DIM);
            if (r == 1 && c == 9) {
                ui_text(fb, x + 2, y + 13, a->file_caps ? "AA" : "aa",
                        a->file_caps ? UI_ON : UI_DIM, 2);
                continue;
            }
            if (c >= (int)strlen(FILE_ROWS[r]))
                continue;
            {
                char base = FILE_ROWS[r][c];
                if (base >= 'a' && base <= 'z')
                    label[0] = a->file_caps ? (char)(base - 'a' + 'A') : base;
                else
                    label[0] = base;
            }
            label[1] = 0;
            text_center(fb, x, y + 12, FILE_CELL_W, label, UI_FG, 2);
        }
    }

    ui_fill(fb, 0, FILE_DEL_Y, SCREEN_W, FILE_DEL_H, UI_BG);
    ui_frame(fb, 0, FILE_DEL_Y, SCREEN_W, FILE_DEL_H, UI_DIM);
    ui_text(fb, 136, FILE_DEL_Y + 13, "DEL", UI_FG, 2);

    ui_text(fb, 8, 264, "QWERTY KEYBOARD", UI_DIM, 1);
    ui_text(fb, 8, 276, "AA/aa TOGGLES CASE", UI_DIM, 1);
    ui_text(fb, 8, 288, "PC: TYPE .BMP TO LOAD", UI_DIM, 1);
    ui_text(fb, 8, 300, "AN IMAGE INTO THE LAYER", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 40, CS_BTN_Y + 19, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    ui_text(fb, 208, CS_BTN_Y + 19, "OK", 0xFFFF, 2);
}

/* --------------------------------------------------------------- toast */

static void draw_toast(cp_app *a, uint16_t *fb)
{
    int w = 288, h = 60;
    int x = (SCREEN_W - w) / 2;
    int y = (VIEW_H - h) / 2;

    ui_fill(fb, x, y, w, h, 0x0000);
    ui_frame(fb, x, y, w, h, UI_FG);
    ui_text(fb, x + 12, y + 12, a->toast, UI_FG, 2);
    ui_text(fb, x + 12, y + 36, "TAP TO CLOSE", UI_DIM, 1);
}

/* ---------------------------------------------------------------- render */

void ui_render_rect(cp_app *a, int x0, int y0, int x1, int y1)
{
    uint16_t *fb = plat_fb();
    int vy1 = y1 < VIEW_H ? y1 : VIEW_H;

    if (x0 < x1 && y0 < vy1) {
        draw_view_rect(a, fb, x0, y0, x1, vy1);
        draw_ptr(a, fb, x0, y0, x1, vy1);
        draw_sel_marker(a, fb, x0, y0, x1, vy1);
        if (!a->menu_open && x0 < UI_BOX_W + 2 && y0 < UI_BOX_H + 2)
            draw_menu_box(a, fb);
    }
    if (y1 > VIEW_H && y0 < SCREEN_H)
        draw_bar(a, fb);                 /* the strip is cheap and uniform */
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

    draw_view_rect(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_ptr(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_sel_marker(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_sel_bar(a, fb);
    draw_menu_box(a, fb);
    if (a->menu_open)
        draw_menu_panel(a, fb);
    draw_bar(a, fb);
    if (a->toast_on)
        draw_toast(a, fb);
}
