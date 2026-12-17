/* ui.c - viewport, bar, menu, dialogs and the two bitmap fonts */
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "color.h"
#include "font_data.h"
#include "font_data5.h"
#include "sfmt.h"

#define UI_BG    0x18E3u   /* dark grey  */
#define UI_BG2   0x0000u   /* black      */
#define UI_FG    0xFFFFu
#define UI_DIM   0x8410u
#define UI_ACC   0xF800u
#define UI_ON    0x07E0u
#define UI_WARN  0xFFE0u
#define UI_GRID  0x7BEFu
#define UI_BTN   0x2104u

/* main screen bar */
#define ROW1_Y   (VIEW_H)         /* 480 */
#define ROW1_H   22
#define BTN_W    40
#define ROW2_Y   UI_ROW2_Y
#define SW_W     UI_SW_W
#define SW_H     UI_SW_H

/* selection action bar */
#define SELBAR_Y 456
#define SELBAR_H 22
#define SELBTN_W 53

/* colour screen */
#define CS_H_Y   34
#define CS_H_H   24
#define CS_PREV_Y 130
#define CS_PREV_S 46
#define CS_PREP_Y 196
#define CS_SLOT_Y 274
#define CS_CELL_W 36
#define CS_CELL_H 30
#define CS_BTN_Y 460
#define CS_BTN_H 48

/* brush screen */
#define BS_ROW_Y0 40
#define BS_ROW_H  62
#define BS_TRACK_H 22

/* file dialog */
#define FILE_FIELD_Y 36
#define FILE_ROW_Y0 84
#define FILE_ROW_H 38
#define FILE_CELL_W 32
#define FILE_DEL_Y 250
#define FILE_DEL_H 38

/* the full screen menu */
#define MN_SWAP_W 64
#define MN_CLOSE_W 40
#define MN_ROW1_Y 40
#define MN_ROW2_Y 140
#define MN_ROW_H  92
#define MN_THUMB_W 62
#define MN_THUMB_H 92
#define MN_BTN_Y 244
#define MN_BTN_H 30
#define MN_HELP_Y 294
#define MN_EXIT_Y 470
#define MN_EXIT_H 30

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

/* 3x5 pixel font: the labels that live on the canvas itself */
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
            for (c = 0; c < 3; c++)
                if (rowbits & (1 << c))
                    ui_fill(fb, cx + c * scale, y + r * scale, scale, scale, col);
        }
        cx += 4 * scale;
    }
    return cx - x;
}

/* 5x7 font: the dialogs and menu pages, so they do not look like pixel art */
int ui_text5(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale)
{
    int cx = x;

    while (s && *s) {
        unsigned int ch = (unsigned int)(unsigned char)*s++;
        int i, r, c;
        if (ch < FONT5_FIRST || ch > FONT5_LAST)
            ch = '?';
        i = (int)(ch - FONT5_FIRST);
        for (r = 0; r < FONT5_H; r++) {
            uint8_t bits = font5_data[i][r];
            if (!bits)
                continue;
            for (c = 0; c < FONT5_W; c++)
                if (bits & (1 << (FONT5_W - 1 - c)))
                    ui_fill(fb, cx + c * scale, y + r * scale, scale, scale, col);
        }
        cx += 6 * scale;
    }
    return cx - x;
}

int ui_text5_w(const char *s, int scale)
{
    return s ? (int)strlen(s) * 6 * scale : 0;
}

static void text5_center(uint16_t *fb, int x, int y, int w,
                         const char *s, uint16_t col, int scale)
{
    ui_text5(fb, x + (w - ui_text5_w(s, scale)) / 2, y, s, col, scale);
}

/* checkerboard = "no colour" (transparent) */
void ui_swatch(uint16_t *fb, int x, int y, int w, int h, const cp_color *c)
{
    if (c->a == 0) {
        int yy, xx;
        for (yy = 0; yy < h; yy += 4) {
            for (xx = 0; xx < w; xx += 4) {
                uint16_t col = (((xx / 4) + (yy / 4)) & 1) ? 0x0000 : UI_FG;
                /* the last block is clipped: a 4 px block would spill out of
                 * the frame whenever the cell is not a multiple of 4 */
                int bw = (w - xx < 4) ? (w - xx) : 4;
                int bh = (h - yy < 4) ? (h - yy) : 4;
                ui_fill(fb, x + xx, y + yy, bw, bh, col);
            }
        }
        ui_fill(fb, x, y + h / 2 - 1, w, 2, UI_ACC);   /* red bar = empty */
    } else {
        ui_fill(fb, x, y, w, h, c->col);
    }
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
    if (x < 0 || x >= SW_W * CP_COLOR_SLOTS)
        return -1;
    return x / SW_W;
}

/* the last cell of the colour bar is the shape button, not a colour */
int ui_bar_shape(int x, int y)
{
    if (y < ROW2_Y || y >= ROW2_Y + SW_H)
        return 0;
    return (x >= SW_W * CP_SHAPE_CELL && x < SW_W * CP_SLOTS) ? 1 : 0;
}

int ui_color_hit(int x, int y)
{
    if (x >= 238 && y >= 6 && y < 28)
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

static int grid_hit(int x, int y, int y0, int rows)
{
    int row, col;
    if (y < y0 || y >= y0 + rows * CS_CELL_H)
        return -1;
    row = (y - y0) / CS_CELL_H;
    col = (x - 8) / CS_CELL_W;
    if (col < 0 || col >= 8)
        return -1;
    return row * 8 + col;
}

int ui_color_slot(int x, int y)
{
    int i = grid_hit(x, y, CS_SLOT_Y, 2);
    return (i >= 0 && i < CP_COLOR_SLOTS) ? i : -1;
}

int ui_color_prep_at(int x, int y)
{
    int i = grid_hit(x, y, CS_PREP_Y, 2);
    return (i >= 0 && i < CP_PREP_COUNT) ? i : -1;
}

static int slider_value_range(int which, int *lo, int *hi)
{
    switch (which) {
    case BR_SIZE:    *lo = 1; *hi = 16; break;
    case BR_SPACING: *lo = 1; *hi = 16; break;
    case BR_OPACITY: *lo = 0; *hi = 100; break;
    case BR_FLOW:    *lo = 0; *hi = 100; break;
    case BR_EDGE:    *lo = 0; *hi = 1; break;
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
        if (y >= ty + 18 && y < ty + 18 + BS_TRACK_H + 6) {
            /* EDGE is a checkbox: anywhere in its row toggles it */
            if (i == BR_EDGE)
                return CH_BR_TOGGLE;
            return i;
        }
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

/* the small bar under the canvas while a shape tool is active: two buttons,
 * undo the last point and finish */
#define SHBAR_BUTTONS 2
#define SHBTN_W (SCREEN_W / SHBAR_BUTTONS)

int ui_sbar_hit(int x, int y)
{
    if (y < SELBAR_Y || y >= SELBAR_Y + SELBAR_H || x < 0)
        return -1;
    {
        int i = x / SHBTN_W;
        if (i < 0 || i >= SHBAR_BUTTONS)
            return -1;
        return i;
    }
}

static const char *SHBAR_LABELS[SHBAR_BUTTONS] = { "UNDO PT", "DONE" };

static void draw_shape_bar(cp_app *a, uint16_t *fb)
{
    int i;
    if (a->shape == SHAPE_NONE)
        return;
    ui_fill(fb, 0, SELBAR_Y, SCREEN_W, SELBAR_H, UI_BG2);
    ui_fill(fb, 0, SELBAR_Y, SCREEN_W, 1, UI_FG);
    for (i = 0; i < SHBAR_BUTTONS; i++) {
        int x = i * SHBTN_W;
        ui_fill(fb, x + 1, SELBAR_Y + 2, SHBTN_W - 2, SELBAR_H - 4, UI_BG);
        ui_frame(fb, x + 1, SELBAR_Y + 2, SHBTN_W - 2, SELBAR_H - 4, UI_DIM);
        text5_center(fb, x, SELBAR_Y + 7, SHBTN_W, SHBAR_LABELS[i],
                     (i == 1) ? UI_ON : UI_FG, 2);
    }
}

/* the indicator box on the canvas, in whichever corner it was parked */
static int box_x(const cp_app *a)
{
    return a->box_side ? (SCREEN_W - UI_BOX_W - 2) : 2;
}

/* the box rectangle in screen space, 1 px of frame slack included */
void ui_box_rect(const cp_app *a, int *x0, int *y0, int *x1, int *y1)
{
    int bx = box_x(a);

    if (x0) *x0 = bx - 1;
    if (y0) *y0 = 1;
    if (x1) *x1 = bx + UI_BOX_W + 1;
    if (y1) *y1 = UI_BOX_H + 2;
}

int ui_box_hit(const cp_app *a, int x, int y)
{
    int bx = box_x(a);
    return (x >= bx && x < bx + UI_BOX_W && y >= 2 && y < 2 + UI_BOX_H);
}

/* Everything the menu pages draw has to stay above this row.  The test suite
 * checks that the frame buffer is untouched below it - the version line used
 * to hang off the bottom edge of the screen. */
int ui_menu_bottom(void)
{
    return MN_EXIT_Y + MN_EXIT_H;
}

/* ---------------------------------------------------------- full screen menu */

int ui_menu_hit(const cp_app *a, int x, int y)
{
    (void)a;
    if (y >= 4 && y < 30) {
        if (x < MN_SWAP_W + 8)
            return MI_SWAP;
        if (x >= SCREEN_W - MN_CLOSE_W - 8)
            return MI_CLOSE;
        return MI_NONE;
    }
    if (y >= MN_ROW1_Y && y < MN_ROW1_Y + MN_ROW_H)
        return (x >= 206) ? MI_EYE1 : MI_L1;
    if (y >= MN_ROW2_Y && y < MN_ROW2_Y + MN_ROW_H)
        return (x >= 206) ? MI_EYE2 : MI_L2;
    if (y >= MN_BTN_Y && y < MN_BTN_Y + MN_BTN_H) {
        if (x < 108)
            return MI_CLEAR;
        if (x < 212)
            return MI_MERGE;
        return MI_SWITCH;
    }
    if (y >= MN_EXIT_Y && y < MN_EXIT_Y + MN_EXIT_H)
        return MI_EXIT;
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

static void text_center3(uint16_t *fb, int x, int y, int w,
                         const char *s, uint16_t col, int scale)
{
    int tw = 4 * scale * (int)strlen(s);
    ui_text(fb, x + (w - tw) / 2, y, s, col, scale);
}

static const char *BUTTON_LABELS[BTN_COUNT] = {
    "PEN", "ERS", "FIL", "PIK", "SEL", "PAN", "BRS", "COL"
};

/* little circle outline, used by the shape button icon */
static void icon_circle(uint16_t *fb, int cx, int cy, int r, uint16_t col)
{
    int x = 0, y = r, d = 3 - 2 * r;

    while (x <= y) {
        ui_fill(fb, cx + x, cy + y, 1, 1, col);
        ui_fill(fb, cx - x, cy + y, 1, 1, col);
        ui_fill(fb, cx + x, cy - y, 1, 1, col);
        ui_fill(fb, cx - x, cy - y, 1, 1, col);
        ui_fill(fb, cx + y, cy + x, 1, 1, col);
        ui_fill(fb, cx - y, cy + x, 1, 1, col);
        ui_fill(fb, cx + y, cy - x, 1, 1, col);
        ui_fill(fb, cx - y, cy - x, 1, 1, col);
        if (d < 0) {
            d += 4 * x + 6;
        } else {
            d += 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

/* the shape button: a square, a circle and a line, i.e. "shapes" */
static void draw_shape_icon(cp_app *a, uint16_t *fb, int x)
{
    int active = a->shape != SHAPE_NONE;
    uint16_t fg = active ? UI_FG : 0xC618u;

    ui_fill(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, active ? 0x39E7 : UI_BG);
    if (active)
        ui_frame(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, UI_FG);
    else
        ui_frame(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, UI_DIM);

    ui_frame(fb, x + 3, ROW2_Y + 4, 8, 7, fg);          /* square */
    icon_circle(fb, x + 12, ROW2_Y + 14, 5, fg);        /* circle */
    ui_fill(fb, x + 3, ROW2_Y + 18, 6, 1, fg);          /* line   */
}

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
        text_center3(fb, x, ROW1_Y + 6, BTN_W, BUTTON_LABELS[i], UI_FG, 2);
    }

    for (i = 0; i < CP_COLOR_SLOTS; i++) {
        int x = i * SW_W;
        ui_swatch(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, &a->pal.slot[i]);
        /* exactly one frame: the colour that is in use.  A second (white)
         * frame for the "slot OK writes into" only confused people - it stays
         * in the colour screen, where editing happens. */
        if (i == a->pal.cur)
            ui_frame(fb, x, ROW2_Y, SW_W, SW_H, UI_ACC);
        else
            ui_frame(fb, x + 1, ROW2_Y + 1, SW_W - 2, SW_H - 2, UI_BG);
    }
    draw_shape_icon(a, fb, SW_W * CP_SHAPE_CELL);
    ui_fill(fb, 0, ROW1_Y, SCREEN_W, 1, UI_FG);
}

/* the indicator box the user taps to open the menu.  It doubles as the status
 * display: which layer is active, the zoom, the brush size, the pen opacity
 * and - the part that has to be readable while drawing - how many undo and
 * redo steps are waiting.  The two small lines use the 5x7 UI font: the 3x5
 * pixel font squeezed to scale 1 is unreadable on a real calculator. */
static const char *SHAPE_SHORT[SHAPE_COUNT] = {
    "", "LINE", "SQR", "CIRC", "RECT", "ELLI", "PEN"
};

static void draw_menu_box(cp_app *a, uint16_t *fb)
{
    int x = box_x(a);
    int vis = a->vis[a->cv.active];
    char lay[8], mid[32], cnt[32], shp[16];

    cp_fmt(lay, sizeof(lay), "L%d", a->cv.active + 1);
    cp_fmt(mid, sizeof(mid), "%dX SIZE %d OPACITY %d", a->zoom, a->size,
           a->opacity);
    cp_fmt(cnt, sizeof(cnt), "UNDO %d REDO %d%s", a->undo.n, a->undo.nr,
           vis ? "" : " HID");

    ui_fill(fb, x, 2, UI_BOX_W, UI_BOX_H, UI_BG2);
    ui_frame(fb, x, 2, UI_BOX_W, UI_BOX_H, UI_FG);
    ui_text(fb, x + 6, 5, "MENU", UI_FG, 2);
    if (a->shape == SHAPE_BEZIER) {
        cp_fmt(shp, sizeof(shp), "PEN %d PTS", a->bz_n);
        ui_text5(fb, x + 44, 7, shp, UI_ON, 1);
    } else if (a->shape != SHAPE_NONE) {
        /* the shape tool is placing points: show which shape and how many */
        cp_fmt(shp, sizeof(shp), "%s %d/%d", SHAPE_SHORT[a->shape], a->sp_n,
               shape_points(a->shape));
        ui_text5(fb, x + 44, 7, shp, UI_ON, 1);
    }
    /* the layer badge sits on the right, green while the layer is visible */
    ui_text(fb, x + UI_BOX_W - 22, 5, lay, vis ? UI_ON : UI_ACC, 2);
    ui_text5(fb, x + 6, 17, mid, UI_DIM, 1);
    ui_text5(fb, x + 6, 27, cnt, a->undo.nr > 0 ? UI_ACC : UI_DIM, 1);
}

/* where the middle of the tapped cell lands on screen */
static void mark_screen(cp_app *a, int cx, int cy, int *sx, int *sy)
{
    ui_canvas_to_screen(a, cx, cy, sx, sy);
    *sx += a->zoom / 2;
    *sy += a->zoom / 2;
}

/* a plain 1 px line, clipped to the rectangle being drawn */
static void ui_line(uint16_t *fb, int xa, int ya, int xb, int yb, uint16_t col,
                    int x0, int y0, int x1, int y1)
{
    int dx = xb - xa, dy = yb - ya;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err, e2;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;
    for (;;) {
        if (xa >= x0 && xa < x1 && ya >= y0 && ya < y1 && xa >= 0 && xa < SCREEN_W)
            fb[(size_t)ya * SCREEN_W + xa] = col;
        if (xa == xb && ya == yb)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; xa += sx; }
        if (e2 < dx)  { err += dx; ya += sy; }
    }
}

/* one cubic at t (0..256), de Casteljau: the weight form overflows long */
static int curve_at(int p0, int c1, int c2, int p3, int t)
{
    int a = p0 + ((c1 - p0) * t >> 8);
    int b = c1 + ((c2 - c1) * t >> 8);
    int c = c2 + ((p3 - c2) * t >> 8);
    int d = a + ((b - a) * t >> 8);
    int e = b + ((c - b) * t >> 8);

    return d + ((e - d) * t >> 8);
}

/* one dot of the bezier preview */
static void bez_dot(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1,
                    int cx, int cy, uint16_t col)
{
    int sx, sy;

    mark_screen(a, cx, cy, &sx, &sy);
    if (sx < x0 || sx >= x1 || sy < y0 || sy >= y1)
        return;
    ui_fill(fb, sx, sy, 1, 1, col);
}

/* taps that are waiting for the rest of the shape, plus the pen tool's
 * anchors, handles and a dotted preview of the curve */
static void draw_shape_marks(cp_app *a, uint16_t *fb, int x0, int y0, int x1, int y1)
{
    int i;

    if (a->shape == SHAPE_NONE)
        return;

    if (a->shape == SHAPE_BEZIER) {
        for (i = 0; i < a->bz_n; i++) {
            int ax, ay, hx, hy, k;

            mark_screen(a, a->bz_x[i], a->bz_y[i], &ax, &ay);
            /* the handle line and its knob */
            if (a->bz_hx[i] || a->bz_hy[i]) {
                mark_screen(a, a->bz_x[i] + a->bz_hx[i],
                            a->bz_y[i] + a->bz_hy[i], &hx, &hy);
                ui_line(fb, ax, ay, hx, hy, UI_DIM, x0, y0, x1, y1);
                ui_fill(fb, hx - 2, hy - 2, 5, 5, UI_DIM);
                ui_fill(fb, hx - 1, hy - 1, 3, 3, UI_BG2);
            }
            /* the anchor */
            ui_fill(fb, ax - 2, ay - 2, 5, 5, UI_ON);
            /* the dotted curve to the next anchor */
            if (i + 1 < a->bz_n) {
                int x0c = a->bz_x[i], y0c = a->bz_y[i];
                int x1c = a->bz_x[i + 1], y1c = a->bz_y[i + 1];
                int c1x = x0c + a->bz_hx[i], c1y = y0c + a->bz_hy[i];
                int c2x = x1c - a->bz_hx[i + 1], c2y = y1c - a->bz_hy[i + 1];

                for (k = 1; k < 24; k += 1) {
                    int t = k * 256 / 24;
                    int px = curve_at(x0c, c1x, c2x, x1c, t);
                    int py = curve_at(y0c, c1y, c2y, y1c, t);
                    if (k & 1)
                        bez_dot(a, fb, x0, y0, x1, y1, px, py, UI_ACC);
                }
            }
        }
        return;
    }

    if (a->sp_n <= 0)
        return;
    for (i = 0; i < a->sp_n; i++) {
        int sx, sy;

        mark_screen(a, a->sp_x[i], a->sp_y[i], &sx, &sy);
        if (sx + 5 < x0 || sx - 5 >= x1 || sy + 5 < y0 || sy - 5 >= y1)
            continue;
        ui_fill(fb, sx - 4, sy, 9, 1, UI_ACC);
        ui_fill(fb, sx, sy - 4, 1, 9, UI_ACC);
    }
}

/* ------------------------------------------------------- full screen menu */

static void panel_button(uint16_t *fb, int x, int y, int w, int h,
                         const char *label, uint16_t bg, uint16_t fg)
{
    ui_fill(fb, x, y, w, h, bg);
    ui_frame(fb, x, y, w, h, UI_DIM);
    text5_center(fb, x, y + (h - 14) / 2, w, label, fg, 2);
}

/* one layer over paper, scaled down: the menu shows what each layer holds */
static void draw_layer_thumb(cp_app *a, uint16_t *fb, int layer,
                             int x0, int y0, int w, int h)
{
    const cp_layer *L = &a->cv.l[layer];
    int x, y;

    for (y = 0; y < h; y++) {
        int cy = y * CP_H / h;
        for (x = 0; x < w; x++) {
            int cx = x * CP_W / w;
            size_t i = (size_t)cy * CP_W + cx;
            uint16_t c;
            int al = L->a[i];
            if (al == 0)
                c = BG_COLOR;
            else if (al >= 255)
                c = L->col[i];
            else {
                uint16_t oc;
                uint8_t oa;
                canvas_over(L->col[i], al, BG_COLOR, 255, &oc, &oa);
                c = oc;
            }
            fb[(size_t)(y0 + y) * SCREEN_W + x0 + x] = c;
        }
    }
}

/* battery gauge for the menu header: icon + percentage + voltage.  The value
 * is read once when the menu opens (a->bat_cv), never inside the draw loop. */
static void draw_battery(cp_app *a, uint16_t *fb, int xr, int y)
{
    static const char *NONE = "BATTERY N/A";
    char pct_s[8], volt[12];
    int pct, w_pct, w_volt, icon_x;
    uint16_t col;

    if (a->bat_cv <= 0) {                       /* no reading: say so */
        ui_text5(fb, xr - ui_text5_w(NONE, 2), y + 1, NONE, UI_DIM, 2);
        return;
    }
    pct = app_battery_percent(a->bat_cv);
    if (pct < 0)
        pct = 0;
    if (pct > 100)
        pct = 100;
    col = pct <= 15 ? UI_ACC : (pct <= 40 ? UI_WARN : UI_ON);

    cp_fmt(pct_s, sizeof(pct_s), "%d%%", pct);
    cp_fmt(volt, sizeof(volt), "%d.%d%dV", a->bat_cv / 100,
           (a->bat_cv / 10) % 10, a->bat_cv % 10);
    w_pct = ui_text5_w(pct_s, 2);
    w_volt = ui_text5_w(volt, 1);
    icon_x = xr - w_volt - 6 - w_pct - 6 - 22;

    ui_frame(fb, icon_x, y, 22, 12, UI_FG);         /* the cell     */
    ui_fill(fb, icon_x + 22, y + 4, 2, 4, UI_FG);   /* its terminal */
    ui_fill(fb, icon_x + 2, y + 2, 18 * pct / 100, 8, col);
    ui_text5(fb, icon_x + 28, y - 1, pct_s, UI_FG, 2);
    ui_text5(fb, xr - w_volt, y + 3, volt, UI_DIM, 1);
}

static void ui_render_menu(cp_app *a)
{
    static const char *HELP[] = {
        "1-6   PENCIL ERASER FILL PICK SELECT PAN",
        "+/-   BRUSH SIZE    EXE  ZOOM",
        "ARROWS PAN      Z / ^  UNDO / REDO",
        "=     CHOOSE THE LAYER TO DRAW ON",
        "X     SHOW OR HIDE THE ACTIVE LAYER",
        "7 8 9 SAVE / LOAD / EXPORT BMP",
        "0 OR CLEAR  OPEN THIS MENU",
        "SWAP MOVES THE BOX, MERGE IS UNDOABLE",
        "SWITCH EXCHANGES WHAT L1 AND L2 HOLD",
        "BOX = ZOOM, SIZE, OPACITY, UNDO / REDO"
    };
    uint16_t *fb = plat_fb();
    int i;
    char buf[24];

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text5(fb, 84, 12, "MENU", UI_ACC, 2);
    panel_button(fb, 8, 4, MN_SWAP_W, 26, "SWAP", UI_BTN, UI_FG);
    panel_button(fb, SCREEN_W - MN_CLOSE_W - 8, 4, MN_CLOSE_W, 26, "X", UI_ACC, UI_FG);
    draw_battery(a, fb, SCREEN_W - MN_CLOSE_W - 16, 11);

    for (i = 0; i < CP_LAYERS; i++) {
        int ry = (i == 0) ? MN_ROW1_Y : MN_ROW2_Y;
        draw_layer_thumb(a, fb, i, 14, ry, MN_THUMB_W, MN_THUMB_H);
        ui_frame(fb, 13, ry - 1, MN_THUMB_W + 2, MN_THUMB_H + 2,
                 a->cv.active == i ? UI_ON : UI_DIM);
        cp_fmt(buf, sizeof(buf), "L%d", i + 1);
        ui_text5(fb, 92, ry + 6, buf, a->cv.active == i ? UI_ON : UI_FG, 3);
        ui_text5(fb, 92, ry + 44, a->vis[i] ? "VISIBLE" : "HIDDEN", UI_DIM, 2);
        if (a->cv.active == i)
            ui_text5(fb, 92, ry + 66, "ACTIVE", UI_ON, 1);
        panel_button(fb, 208, ry + 32, 100, 28,
                     a->vis[i] ? "EYE ON" : "EYE OFF", UI_BTN,
                     a->vis[i] ? UI_ON : UI_DIM);
    }

    panel_button(fb, 8, MN_BTN_Y, 96, MN_BTN_H, "CLEAR", UI_BTN, UI_FG);
    panel_button(fb, 112, MN_BTN_Y, 96, MN_BTN_H, "MERGE", UI_BTN, UI_FG);
    panel_button(fb, 216, MN_BTN_Y, 96, MN_BTN_H, "SWITCH", UI_BTN, UI_FG);

    for (i = 0; i < (int)(sizeof(HELP) / sizeof(HELP[0])); i++)
        ui_text5(fb, 10, MN_HELP_Y + i * 14, HELP[i], UI_DIM, 1);

    /* the small print lives above EXIT: below it there is no room left (the
     * last line used to run off the bottom edge of the screen) */
    ui_text5(fb, 10, MN_EXIT_Y - 32, "PIXELSTUDIO 2.0.2", UI_DIM, 1);
    ui_text5(fb, 10, MN_EXIT_Y - 18, "TAP THE BOX IN THE CANVAS CORNER ANY TIME",
             UI_DIM, 1);
    panel_button(fb, 8, MN_EXIT_Y, SCREEN_W - 16, MN_EXIT_H, "EXIT", 0xA000, UI_FG);
}

/* ---- selection action bar ---- */

static const char *SEL_LABELS[SELBAR_ACTIONS] = {
    "MOVE", "COPY", "CUT", "DEL", "PASTE", "DONE"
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
        text5_center(fb, x, SELBAR_Y + 7, SELBTN_W, SEL_LABELS[i],
                     (i == 0) ? UI_ON : UI_FG, 1);
    }
}

/* ---------------------------------------------------------- colour screen */

static const cp_color PREP[CP_PREP_COUNT] = {
    { 0x0000, 255 },   /* black       */
    { 0xFFDF, 255 },   /* white       */
    { 0x0000, 0 },     /* transparent */
    { 0xF800, 255 },   /* red         */
    { 0xFC00, 255 },   /* orange      */
    { 0xFFC0, 255 },   /* yellow      */
    { 0x07C0, 255 },   /* green       */
    { 0x07DF, 255 },   /* cyan        */
    { 0x001F, 255 },   /* blue        */
    { 0x801F, 255 },   /* purple      */
    { 0xF81F, 255 },   /* magenta     */
    { 0xFC1F, 255 },   /* pink        */
    { 0x7BE0, 255 },   /* olive       */
    { 0x451F, 255 },   /* sky         */
    { 0xC618, 255 },   /* light grey  */
    { 0x4208, 255 }    /* dark grey   */
};

void ui_color_prep_get(int i, cp_color *out)
{
    if (i < 0 || i >= CP_PREP_COUNT) {
        out->col = 0;
        out->a = 0;
        return;
    }
    *out = PREP[i];
}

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

static void ui_render_color(cp_app *a)
{
    static const char *LBL_H[3] = { "H", "S", "V" };
    static const char *LBL_R[3] = { "R", "G", "B" };
    uint16_t *fb = plat_fb();
    uint16_t cur = a->ce.a ? col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b) : 0xFFFFu;
    char text[40];
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text5(fb, 10, 8, "COLOR", UI_ACC, 2);
    ui_fill(fb, 238, 6, 74, 22, UI_BG);
    ui_frame(fb, 238, 6, 74, 22, UI_FG);
    text5_center(fb, 238, 10, 74, a->ce.mode == 0 ? "HSV" : "RGB", UI_FG, 2);

    for (i = 1; i <= 3; i++) {
        int y = CS_H_Y + (i - 1) * 32;
        ui_text5(fb, 10, y + 5, a->ce.mode == 0 ? LBL_H[i - 1] : LBL_R[i - 1],
                 UI_DIM, 2);
        color_bar(fb, a, i, y);
        color_mark(fb, a, i, y);
    }

    if (a->ce.a) {
        ui_fill(fb, 10, CS_PREV_Y, CS_PREV_S, CS_PREV_S, cur);
        ui_frame(fb, 9, CS_PREV_Y - 1, CS_PREV_S + 2, CS_PREV_S + 2, UI_FG);
        cp_fmt(text, sizeof(text), "R%d G%d B%d", a->ce.r, a->ce.g, a->ce.b);
        ui_text5(fb, 66, CS_PREV_Y + 8, text, UI_FG, 2);
        ui_text5(fb, 66, CS_PREV_Y + 30, a->ce.mode == 0 ? "HSV BARS" : "0-31 PER CHANNEL",
                 UI_DIM, 1);
    } else {
        cp_color tc;
        tc.col = 0;
        tc.a = 0;
        ui_swatch(fb, 10, CS_PREV_Y, CS_PREV_S, CS_PREV_S, &tc);
        ui_frame(fb, 9, CS_PREV_Y - 1, CS_PREV_S + 2, CS_PREV_S + 2, UI_FG);
        ui_text5(fb, 68, CS_PREV_Y + 8, "TRANSPARENT", UI_FG, 2);
        ui_text5(fb, 68, CS_PREV_Y + 28, "PAINTS ALPHA 0", UI_DIM, 1);
    }

    ui_text5(fb, 10, CS_PREP_Y - 14, "SELECT", UI_DIM, 1);
    for (i = 0; i < CP_PREP_COUNT; i++) {
        int x = 8 + (i % 8) * CS_CELL_W;
        int y = CS_PREP_Y + (i / 8) * CS_CELL_H;
        ui_swatch(fb, x, y, CS_CELL_W - 2, CS_CELL_H - 2, &PREP[i]);
        ui_frame(fb, x - 1, y - 1, CS_CELL_W, CS_CELL_H, UI_DIM);
    }

    ui_text5(fb, 10, CS_SLOT_Y - 14, "MY COLORS", UI_DIM, 1);
    for (i = 0; i < CP_SLOTS; i++) {
        int x = 8 + (i % 8) * CS_CELL_W;
        int y = CS_SLOT_Y + (i / 8) * CS_CELL_H;
        ui_swatch(fb, x, y, CS_CELL_W - 2, CS_CELL_H - 2, &a->pal.slot[i]);
        ui_frame(fb, x - 1, y - 1, CS_CELL_W, CS_CELL_H,
                 (i == a->pal.edit) ? UI_ACC : UI_DIM);
    }

    ui_text5(fb, 10, 344, "TAP A SWATCH TO LOAD IT, OK STORES IT", UI_DIM, 1);
    ui_text5(fb, 10, 356, "INTO THE SELECTED MY COLORS SLOT", UI_DIM, 1);
    ui_text5(fb, 10, 368, "TRANSPARENT PAINTS (ERASES) ALPHA 0", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 8, CS_BTN_Y + 17, 144, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 168, CS_BTN_Y + 17, 144, "OK", 0xFFFF, 2);
}

/* ---------------------------------------------------------- brush screen */

static int brush_get(const cp_app *a, int which)
{
    switch (which) {
    case BR_SIZE: return a->size;
    case BR_SPACING: return a->spacing;
    case BR_OPACITY: return a->opacity;
    case BR_EDGE: return a->aa;
    default: return a->flow;
    }
}

static void ui_render_brush(cp_app *a)
{
    static const char *NAMES[BR_COUNT] = { "SIZE", "SPACING", "OPACITY", "FLOW", "EDGE" };
    uint16_t *fb = plat_fb();
    int i;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text5(fb, 10, 8, "BRUSH", UI_ACC, 2);

    for (i = 0; i < BR_COUNT; i++) {
        int y = BS_ROW_Y0 + i * BS_ROW_H;
        int lo = 0, hi = 1, val = brush_get(a, i);
        int pos;
        char buf[8];

        slider_value_range(i, &lo, &hi);
        ui_text5(fb, 10, y, NAMES[i], a->br_sel == i ? UI_ACC : UI_FG, 2);

        if (i == BR_EDGE) {
            /* a checkbox, not a slider: off = a hard edge, on = anti aliased */
            int on = val ? 1 : 0;
            ui_fill(fb, 8, y + 18, 304, BS_TRACK_H, UI_BG);
            ui_frame(fb, 7, y + 17, 306, BS_TRACK_H + 2, UI_DIM);
            ui_frame(fb, 20, y + 20, BS_TRACK_H - 4, BS_TRACK_H - 4,
                     on ? UI_ON : UI_DIM);
            if (on) {
                ui_fill(fb, 23, y + 23, BS_TRACK_H - 10, BS_TRACK_H - 10, UI_ON);
                ui_text5(fb, 48, y + 20, "ANTI ALIAS", UI_ON, 1);
            } else {
                ui_text5(fb, 48, y + 20, "ANTI ALIAS", UI_DIM, 1);
            }
            ui_text5(fb, 250, y + 20, on ? "ON" : "OFF", on ? UI_ON : UI_DIM, 2);
            continue;
        }

        cp_fmt(buf, sizeof(buf), "%d", val);
        ui_text5(fb, 280, y, buf, UI_FG, 2);

        ui_fill(fb, 8, y + 18, 304, BS_TRACK_H, UI_BG);
        ui_frame(fb, 7, y + 17, 306, BS_TRACK_H + 2, UI_DIM);
        pos = (val - lo) * (304 - 1) / (hi - lo);
        ui_fill(fb, 8, y + 18, pos, BS_TRACK_H, UI_ACC);
        ui_fill(fb, 8 + pos - 3, y + 18, 7, BS_TRACK_H, UI_FG);
    }

    ui_text5(fb, 10, 340, "SIZE = DAB WIDTH IN PIXELS", UI_DIM, 1);
    ui_text5(fb, 10, 352, "SPACING = PIXELS BETWEEN DABS, 1 = SOLID", UI_DIM, 1);
    ui_text5(fb, 10, 364, "OPACITY = CEILING OF ONE STROKE, 0 = ERASE", UI_DIM, 1);
    ui_text5(fb, 10, 376, "FLOW = HOW MUCH EVERY DAB ADDS", UI_DIM, 1);
    ui_text5(fb, 10, 388, "ANTI ALIAS = A HALF TRANSPARENT PIXEL IN THE", UI_DIM, 1);
    ui_text5(fb, 10, 400, "CORNER OF EVERY STEP, OFF = HARD PIXEL EDGES", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 8, CS_BTN_Y + 17, 144, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 168, CS_BTN_Y + 17, 144, "OK", 0xFFFF, 2);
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
    int tx = 14;
    int shown = n;

    ui_fill(fb, 8, FILE_FIELD_Y, 304, 32, UI_BG);
    ui_frame(fb, 7, FILE_FIELD_Y - 1, 306, 34, UI_FG);
    if (n > 24) {                       /* keep the tail visible */
        ui_text5(fb, tx, FILE_FIELD_Y + 9, a->fname + (n - 24), UI_FG, 2);
        shown = 24;
    } else {
        ui_text5(fb, tx, FILE_FIELD_Y + 9, a->fname, UI_FG, 2);
    }
    ui_fill(fb, tx + shown * 12 + 1, FILE_FIELD_Y + 7, 3, 18, UI_ACC);
}

static void ui_render_file(cp_app *a)
{
    static const char *MODE[3] = { "SAVE", "LOAD", "BMP" };
    uint16_t *fb = plat_fb();
    int r, c;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text5(fb, 10, 8, "FILE", UI_ACC, 2);
    ui_text5(fb, 244, 8, MODE[a->file_mode], UI_FG, 2);

    file_field(fb, a);

    for (r = 0; r < 4; r++) {
        int y = FILE_ROW_Y0 + r * FILE_ROW_H;
        for (c = 0; c < 10; c++) {
            int x = c * FILE_CELL_W;
            char label[2];

            ui_fill(fb, x + 1, y + 1, FILE_CELL_W - 2, FILE_ROW_H - 2, UI_BG);
            ui_frame(fb, x, y, FILE_CELL_W, FILE_ROW_H, UI_DIM);
            if (r == 1 && c == 9) {
                text5_center(fb, x, y + 12, FILE_CELL_W,
                             a->file_caps ? "A" : "a", a->file_caps ? UI_ON : UI_DIM, 2);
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
            text5_center(fb, x, y + 12, FILE_CELL_W, label, UI_FG, 2);
        }
    }

    ui_fill(fb, 0, FILE_DEL_Y, SCREEN_W, FILE_DEL_H, UI_BG);
    ui_frame(fb, 0, FILE_DEL_Y, SCREEN_W, FILE_DEL_H, UI_DIM);
    text5_center(fb, 0, FILE_DEL_Y + 12, SCREEN_W, "DEL", UI_FG, 2);

    ui_text5(fb, 10, 300, "QWERTY KEYBOARD, A/a CHANGES THE CASE", UI_DIM, 1);
    ui_text5(fb, 10, 312, "NAME A .BMP TO LOAD IT AS AN IMAGE", UI_DIM, 1);
    ui_text5(fb, 10, 324, "ENTER CONFIRMS ON THE PC KEYBOARD", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_BG);
    ui_frame(fb, 8, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 8, CS_BTN_Y + 17, 144, "CANCEL", UI_FG, 2);

    ui_fill(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_ACC);
    ui_frame(fb, 168, CS_BTN_Y, 144, CS_BTN_H, UI_FG);
    text5_center(fb, 168, CS_BTN_Y + 17, 144, "OK", 0xFFFF, 2);
}

/* ---------------------------------------------------------- shape picker */

#define SH_ROW_Y0 58
#define SH_ROW_H  56
#define SH_CELL_H 48
#define SH_COL_W  148
#define SH_COL2_X 164
#define SH_COL_X(i) ((i) ? SH_COL2_X : 8)

static const char *SHAPE_NAMES[SHAPE_COUNT] = {
    "", "LINE", "SQUARE", "CIRCLE", "RECT", "ELLIPSE",
    "SIMPLE", "ADVANCED", "BEZIER"
};

static const char *SHAPE_SUB[SHAPE_COUNT] = {
    "", "2 PTS", "2 PTS", "2 PTS", "3 PTS", "3 PTS",
    "DITHER 3 PTS", "DITHER 3 PTS", "PEN, N PTS"
};


int ui_shape_hit(int x, int y)
{
    int col, row, idx;

    if (y >= CS_BTN_Y && y < CS_BTN_Y + CS_BTN_H)
        return SHAPE_HIT_CLOSE;
    if (y < SH_ROW_Y0 || x < 8)
        return -1;
    row = (y - SH_ROW_Y0) / SH_ROW_H;
    if (row > 3 || ((y - SH_ROW_Y0) % SH_ROW_H) >= SH_CELL_H)
        return -1;
    if (x >= SH_COL2_X) {
        if (x >= SH_COL2_X + SH_COL_W)
            return -1;
        col = 1;
    } else {
        if (x >= 8 + SH_COL_W)
            return -1;
        col = 0;
    }
    idx = row * 2 + col;
    if (idx >= SHAPE_COUNT - SHAPE_LINE)
        return -1;
    return SHAPE_LINE + idx;
}

static void shape_button(uint16_t *fb, int x, int y, int w, int h, int shape,
                         int active)
{
    ui_fill(fb, x, y, w, h, active ? 0x39E7 : UI_BTN);
    ui_frame(fb, x, y, w, h, active ? UI_ON : UI_DIM);
    text5_center(fb, x, y + 8, w, SHAPE_NAMES[shape], active ? UI_ON : UI_FG, 2);
    text5_center(fb, x, y + 32, w, SHAPE_SUB[shape], UI_DIM, 1);
}

static void ui_render_shape(cp_app *a)
{
    static const char *HELP[SHAPE_COUNT] = {
        "",
        "2 TAPS: START, END",
        "2 TAPS: A CORNER AND THE SIZE",
        "2 TAPS: CENTRE, EDGE",
        "3 TAPS: ONE EDGE, THEN WIDTH",
        "3 TAPS: MAJOR AXIS, THEN WIDTH",
        "2X2 GRID, TWO COLOURS",
        "8X8 GRID, FOUR COLOURS",
        "AS MANY TAPS AS YOU LIKE, DONE ENDS IT"
    };

    uint16_t *fb = plat_fb();
    int s;

    ui_fill(fb, 0, 0, SCREEN_W, SCREEN_H, UI_BG2);
    ui_text5(fb, 10, 8, "SHAPE", UI_ACC, 2);
    ui_text5(fb, 10, 30, "PICK ONE, THEN TAP THE CANVAS", UI_DIM, 1);

    for (s = SHAPE_LINE; s < SHAPE_COUNT; s++) {
        int idx = s - SHAPE_LINE;
        int col = idx % 2, row = idx / 2;
        int x = SH_COL_X(col);
        int y = SH_ROW_Y0 + row * SH_ROW_H;
        shape_button(fb, x, y, SH_COL_W, SH_CELL_H, s, a->shape == s);
    }

    for (s = SHAPE_LINE; s < SHAPE_COUNT; s++) {
        int y = 292 + (s - SHAPE_LINE) * 12;
        ui_text5(fb, 10, y, SHAPE_NAMES[s], UI_DIM, 1);
        ui_text5(fb, 90, y, HELP[s], UI_DIM, 1);
    }
    ui_text5(fb, 10, 396, "DITHER: 3 TAPS, LENGTH THEN WIDTH, READ FROM BOTH", UI_DIM, 1);
    ui_text5(fb, 10, 408, "SIDES, STRIP BY STRIP, AT ANY ANGLE", UI_DIM, 1);
    ui_text5(fb, 10, 424, "BEZIER: TAP A POINT, DRAG TO PULL ITS HANDLES,", UI_DIM, 1);
    ui_text5(fb, 10, 436, "TAP A POINT TO MOVE IT, TAP A HANDLE TO TURN IT.", UI_DIM, 1);
    ui_text5(fb, 10, 448, "THE BAR BELOW THE CANVAS HAS UNDO PT AND DONE", UI_DIM, 1);

    ui_fill(fb, 8, CS_BTN_Y - 2, SCREEN_W - 16, CS_BTN_H, UI_BTN);
    ui_frame(fb, 8, CS_BTN_Y - 2, SCREEN_W - 16, CS_BTN_H, UI_FG);
    text5_center(fb, 8, CS_BTN_Y + 15, SCREEN_W - 16, "BACK TO THE CANVAS",
                 UI_FG, 2);
}

/* --------------------------------------------------------------- toast */

static void draw_toast(cp_app *a, uint16_t *fb)
{
    int w = 288, h = 64;
    int x = (SCREEN_W - w) / 2;
    int y = (VIEW_H - h) / 2;

    ui_fill(fb, x, y, w, h, 0x0000);
    ui_frame(fb, x, y, w, h, UI_FG);
    text5_center(fb, x, y + 10, w, a->toast, UI_FG, 2);
    text5_center(fb, x, y + 38, w, "TAP TO CLOSE", UI_DIM, 1);
}

/* ---------------------------------------------------------------- render */

void ui_render_rect(cp_app *a, int x0, int y0, int x1, int y1)
{
    uint16_t *fb = plat_fb();
    int vy1 = y1 < VIEW_H ? y1 : VIEW_H;

    if (x0 < x1 && y0 < vy1) {
        draw_view_rect(a, fb, x0, y0, x1, vy1);
        draw_sel_marker(a, fb, x0, y0, x1, vy1);
        draw_shape_marks(a, fb, x0, y0, x1, vy1);
        {
            int bx = box_x(a);
            if (x1 > bx && x0 < bx + UI_BOX_W && vy1 > 2 && y0 < 2 + UI_BOX_H)
                draw_menu_box(a, fb);
        }
    }
    if (y1 > VIEW_H && y0 < SCREEN_H)
        draw_bar(a, fb);                 /* the strip is cheap and uniform */
}

void ui_render(cp_app *a)
{
    uint16_t *fb = plat_fb();

    switch (a->screen) {
    case SCREEN_MENU:  ui_render_menu(a);  return;
    case SCREEN_COLOR: ui_render_color(a); return;
    case SCREEN_BRUSH: ui_render_brush(a); return;
    case SCREEN_FILE:  ui_render_file(a);  return;
    case SCREEN_SHAPE: ui_render_shape(a); return;
    default: break;
    }

    draw_view_rect(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_sel_marker(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_shape_marks(a, fb, 0, 0, SCREEN_W, VIEW_H);
    draw_sel_bar(a, fb);
    draw_shape_bar(a, fb);
    draw_menu_box(a, fb);
    draw_bar(a, fb);
    if (a->toast_on)
        draw_toast(a, fb);
}
