/* app.c - event handling and the drawing state machine */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "app.h"
#include "color.h"
#include "fileio.h"
#include "ui.h"

static const int ZOOMS[] = {2, 3, 4, 6, 8};
#define ZOOM_COUNT ((int)(sizeof(ZOOMS) / sizeof(ZOOMS[0])))

static int clamp_int(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void set_status(cp_app *a, const char *msg)
{
    snprintf(a->status, sizeof(a->status), "%s", msg);
}

void app_mark_full(cp_app *a)
{
    a->full_dirty = 1;
    a->rect_valid = 0;
    a->dirty = 1;
}

void app_mark_rect(cp_app *a, int x0, int y0, int x1, int y1)
{
    if (a->full_dirty) {
        a->dirty = 1;
        return;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > VIEW_H) y1 = VIEW_H;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (!a->rect_valid) {
        a->rect_valid = 1;
        a->rx0 = x0; a->ry0 = y0; a->rx1 = x1; a->ry1 = y1;
    } else {
        if (x0 < a->rx0) a->rx0 = x0;
        if (y0 < a->ry0) a->ry0 = y0;
        if (x1 > a->rx1) a->rx1 = x1;
        if (y1 > a->ry1) a->ry1 = y1;
    }
    a->dirty = 1;
}

void app_toast(cp_app *a, const char *msg)
{
    snprintf(a->toast, sizeof(a->toast), "%s", msg);
    a->toast_on = 1;
    app_mark_full(a);
}


void app_mark_canvas(cp_app *a, int cx0, int cy0, int cx1, int cy1)
{
    int z = a->zoom > 0 ? a->zoom : 1;
    int x0 = cx0 * z - a->pan_x;
    int y0 = cy0 * z - a->pan_y;
    int x1 = cx1 * z - a->pan_x;
    int y1 = cy1 * z - a->pan_y;

    if (x1 <= 0 || y1 <= 0 || x0 >= SCREEN_W || y0 >= VIEW_H)
        return;
    /* the status box lives in the top-left corner: redraw everything then */
    if (x0 < 140 && y0 < 36) {
        app_mark_full(a);
        return;
    }
    app_mark_rect(a, x0, y0, x1, y1);
}

static void clamp_pan(cp_app *a)
{
    int max_x = CP_W * a->zoom - SCREEN_W;
    int max_y = CP_H * a->zoom - VIEW_H;

    if (max_x < 0)
        max_x = 0;
    if (max_y < 0)
        max_y = 0;
    a->pan_x = clamp_int(a->pan_x, 0, max_x);
    a->pan_y = clamp_int(a->pan_y, 0, max_y);
}

static void set_zoom_index(cp_app *a, int idx)
{
    int cx, cy;

    idx = (idx + ZOOM_COUNT) % ZOOM_COUNT;
    cx = (SCREEN_W / 2 + a->pan_x) / a->zoom;
    cy = (VIEW_H / 2 + a->pan_y) / a->zoom;
    a->zoom = ZOOMS[idx];
    a->pan_x = cx * a->zoom - SCREEN_W / 2;
    a->pan_y = cy * a->zoom - VIEW_H / 2;
    clamp_pan(a);
}

int app_init(cp_app *a)
{
    memset(a, 0, sizeof(*a));
    if (canvas_init(&a->cv) != 0)
        return -1;
    undo_init(&a->undo);
    palette_reset(&a->pal);

    a->cov = (uint8_t *)calloc((size_t)CP_W * CP_H, 1);
    if (!a->cov) {
        canvas_dispose(&a->cv);
        return -1;
    }

    a->screen = SCREEN_MAIN;
    a->tool = TOOL_PENCIL;
    a->zoom = 2;
    a->cv.active = 0;
    a->vis[0] = 1;
    a->vis[1] = 1;
    a->size = 1;
    a->spacing = 1;
    a->opacity = 100;
    a->flow = 100;
    a->br_sel = BR_SIZE;
    a->br_drag = -1;
    a->help = 1;

    app_load_config(a);   /* colour memory + brush + zoom */
    clamp_pan(a);
    set_status(a, "READY");
    a->dirty = 1;
    a->full_dirty = 1;
    return 0;
}

void app_dispose(cp_app *a)
{
    free(a->cov);
    a->cov = NULL;
    undo_dispose(&a->undo);
    canvas_dispose(&a->cv);
}

/* --------------------------------------------------------------- colour */

static void ce_sync_from_hsv(cp_app *a)
{
    col_hsv_to_rgb555(a->ce.h, a->ce.s, a->ce.v, &a->ce.r, &a->ce.g, &a->ce.b);
}

static void ce_sync_from_rgb(cp_app *a)
{
    uint16_t c = col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b);
    col_rgb565_to_hsv(c, &a->ce.h, &a->ce.s, &a->ce.v);
}

void app_color_open(cp_app *a)
{
    col_565_to_rgb555(a->pal.cur, &a->ce.r, &a->ce.g, &a->ce.b);
    col_rgb565_to_hsv(a->pal.cur, &a->ce.h, &a->ce.s, &a->ce.v);
    a->ce.mode = 0;
    a->screen = SCREEN_COLOR;
    a->ce_drag = 0;
    a->help = 0;
    set_status(a, "COLOR SCREEN");
    a->dirty = 1;
}

void app_color_apply(cp_app *a)
{
    palette_use(&a->pal, col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b));
    a->screen = SCREEN_MAIN;
    set_status(a, "COLOR SET");
    a->dirty = 1;
}

void app_brush_open(cp_app *a)
{
    a->screen = SCREEN_BRUSH;
    a->br_sel = BR_SIZE;
    a->br_drag = -1;
    a->help = 0;
    set_status(a, "BRUSH SCREEN");
    a->dirty = 1;
}

static void brush_set(cp_app *a, int which, int value)
{
    switch (which) {
    case BR_SIZE:    a->size = clamp_int(value, 1, 16); break;
    case BR_SPACING: a->spacing = clamp_int(value, 1, 16); break;
    case BR_OPACITY: a->opacity = clamp_int(value, 0, 100); break;
    case BR_FLOW:    a->flow = clamp_int(value, 0, 100); break;
    }
}

/* x position on a colour bar -> value in 0..max */
static int bar_to_value(int x, int max)
{
    int v = x - CS_BAR_X;
    if (v < 0)
        v = 0;
    if (v >= CS_BAR_W)
        v = CS_BAR_W - 1;
    return v * max / (CS_BAR_W - 1);
}

static void color_set_from_x(cp_app *a, int bar, int x)
{
    if (a->ce.mode == 0) {
        int v = bar_to_value(x, 255);
        if (bar == CH_HUE)
            a->ce.h = v;
        else if (bar == CH_SAT)
            a->ce.s = v;
        else
            a->ce.v = v;
        ce_sync_from_hsv(a);
    } else {
        int v = bar_to_value(x, 31);
        if (bar == CH_HUE)
            a->ce.r = v;
        else if (bar == CH_SAT)
            a->ce.g = v;
        else
            a->ce.b = v;
        ce_sync_from_rgb(a);
    }
}

static void color_toggle_mode(cp_app *a)
{
    a->ce.mode = !a->ce.mode;
    if (a->ce.mode == 0)
        ce_sync_from_rgb(a);       /* HSV bars now follow the RGB triple */
    else
        ce_sync_from_hsv(a);       /* RGB bars now follow hue/sat/val   */
}

static void color_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_EXE: app_color_apply(a); return;
        case K_BACK:
            a->screen = SCREEN_MAIN;
            a->dirty = 1;
            return;
        case K_0: color_toggle_mode(a); break;
        case K_LEFT:
        case K_RIGHT: {
            int d = ev->key == K_RIGHT ? 1 : -1;
            if (a->ce.mode == 0)
                a->ce.h = clamp_int(a->ce.h + d * 4, 0, 255);
            else
                a->ce.r = clamp_int(a->ce.r + d, 0, 31);
            break;
        }
        case K_UP:
        case K_DOWN: {
            int d = ev->key == K_UP ? 1 : -1;
            if (a->ce.mode == 0)
                a->ce.v = clamp_int(a->ce.v + d * 4, 0, 255);
            else
                a->ce.g = clamp_int(a->ce.g + d, 0, 31);
            break;
        }
        case K_ADD:
        case K_SUB: {
            int d = ev->key == K_ADD ? 1 : -1;
            if (a->ce.mode == 0)
                a->ce.s = clamp_int(a->ce.s + d * 8, 0, 255);
            else
                a->ce.b = clamp_int(a->ce.b + d, 0, 31);
            break;
        }
        default:
            return;
        }
        if (a->ce.mode == 0)
            ce_sync_from_hsv(a);
        else
            ce_sync_from_rgb(a);
        a->dirty = 1;
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int slot = ui_color_swatch(ev->x, ev->y);
        if (slot >= 0) {
            uint16_t c;
            if (slot >= CP_PAL) {
                if (slot - CP_PAL >= a->pal.n_recent)
                    return;
                c = a->pal.recent[slot - CP_PAL];
            } else {
                c = a->pal.pal[slot];
            }
            col_565_to_rgb555(c, &a->ce.r, &a->ce.g, &a->ce.b);
            col_rgb565_to_hsv(c, &a->ce.h, &a->ce.s, &a->ce.v);
            a->ce_drag = 0;
            a->dirty = 1;
            return;
        }
        switch (ui_color_hit(ev->x, ev->y)) {
        case CH_HUE:
        case CH_SAT:
        case CH_VAL:
            a->ce_drag = ui_color_hit(ev->x, ev->y);
            color_set_from_x(a, a->ce_drag, ev->x);
            break;
        case CH_MODE:
            color_toggle_mode(a);
            break;
        case CH_OK:
            app_color_apply(a);
            return;
        case CH_CANCEL:
            a->screen = SCREEN_MAIN;
            break;
        default:
            return;
        }
        a->dirty = 1;
        return;
    }

    if (ev->dir == KEYDIR_HELD && a->ce_drag) {
        color_set_from_x(a, a->ce_drag, ev->x);
        a->dirty = 1;
    } else if (ev->dir == KEYDIR_UP) {
        a->ce_drag = 0;
    }
}

static void brush_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_EXE:
        case K_BACK:
            a->screen = SCREEN_MAIN;
            a->dirty = 1;
            return;
        case K_UP:
            a->br_sel = clamp_int(a->br_sel - 1, 0, BR_COUNT - 1);
            break;
        case K_DOWN:
            a->br_sel = clamp_int(a->br_sel + 1, 0, BR_COUNT - 1);
            break;
        case K_LEFT:
        case K_RIGHT: {
            int step = (a->br_sel >= BR_OPACITY) ? 5 : 1;
            int v = a->br_sel == BR_SIZE ? a->size :
                    a->br_sel == BR_SPACING ? a->spacing :
                    a->br_sel == BR_OPACITY ? a->opacity : a->flow;
            brush_set(a, a->br_sel, v + (ev->key == K_RIGHT ? step : -step));
            break;
        }
        default:
            return;
        }
        a->dirty = 1;
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int hit = ui_brush_hit(ev->x, ev->y);
        if (hit >= 0 && hit < BR_COUNT) {
            a->br_drag = hit;
            a->br_sel = hit;
            brush_set(a, hit, ui_brush_value(hit, ev->x));
        } else if (hit == CH_OK || hit == CH_CANCEL) {
            a->screen = SCREEN_MAIN;
        }
        a->dirty = 1;
        return;
    }
    if (ev->dir == KEYDIR_HELD && a->br_drag >= 0) {
        brush_set(a, a->br_drag, ui_brush_value(a->br_drag, ev->x));
        a->dirty = 1;
    } else if (ev->dir == KEYDIR_UP) {
        a->br_drag = -1;
    }
}

/* ------------------------------------------------------------- file dialog */

static int has_bmp_suffix(const char *s)
{
    size_t n = strlen(s);
    if (n < 4)
        return 0;
    return s[n - 4] == '.' &&
           tolower((unsigned char)s[n - 3]) == 'b' &&
           tolower((unsigned char)s[n - 2]) == 'm' &&
           tolower((unsigned char)s[n - 1]) == 'p';
}

void app_file_open(cp_app *a, int mode)
{
    const char *def = mode == FILE_BMP ? "cpaint.bmp" : "cpaint.cpc";

    a->file_mode = mode;
    a->file_fresh = 1;
    strncpy(a->fname, def, sizeof(a->fname) - 1);
    a->fname[sizeof(a->fname) - 1] = 0;
    a->screen = SCREEN_FILE;
    a->help = 0;
    a->dirty = 1;
}

static void fname_backspace(cp_app *a)
{
    size_t n = strlen(a->fname);
    a->file_fresh = 0;
    if (n)
        a->fname[n - 1] = 0;
}

static void fname_add(cp_app *a, int ch)
{
    size_t n;
    if (a->file_fresh) {       /* typing replaces the suggested name */
        a->fname[0] = 0;
        a->file_fresh = 0;
    }
    n = strlen(a->fname);
    if (ch >= 32 && ch < 127 && n + 1 < sizeof(a->fname)) {
        a->fname[n] = (char)ch;
        a->fname[n + 1] = 0;
    }
}

void app_file_apply(cp_app *a)
{
    int ok = -1;

    if (a->fname[0] == 0) {
        set_status(a, "NO NAME");
        a->dirty = 1;
        return;
    }

    /* flash writes can take a moment: show progress and push it out first */
    app_toast(a, a->file_mode == FILE_LOAD ? "LOADING..." : "SAVING...");
    app_render(a);

    switch (a->file_mode) {
    case FILE_SAVE:
        ok = app_save_project(a, a->fname);
        break;
    case FILE_LOAD:
        if (has_bmp_suffix(a->fname))
            ok = app_load_bmp(a, a->fname);
        else
            ok = app_load_project(a, a->fname);
        break;
    case FILE_BMP:
        ok = app_export_bmp(a, a->fname);
        break;
    }
    a->screen = SCREEN_MAIN;
    if (ok == 0) {
        char msg[40];
        const char *verb = a->file_mode == FILE_LOAD ? "LOADED"
                         : (a->file_mode == FILE_BMP ? "BMP SAVED" : "SAVED");
        snprintf(msg, sizeof(msg), "%s %.18s", verb, a->fname);
        set_status(a, "OK");
        app_toast(a, msg);
    } else {
        set_status(a, "FILE FAIL");
        app_toast(a, "FILE FAIL");
    }
    a->dirty = 1;
}

static void file_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_CHAR:
            fname_add(a, ev->ch);
            break;
        case K_BACK:
            fname_backspace(a);
            break;
        case K_EXE:
            app_file_apply(a);
            return;
        case K_CLEAR:
            a->screen = SCREEN_MAIN;
            break;
        default:
            return;
        }
        a->dirty = 1;
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int ch = 0;
        switch (ui_file_hit(ev->x, ev->y, &ch)) {
        case FH_CHAR:
            fname_add(a, ch);
            break;
        case FH_DEL:
            fname_backspace(a);
            break;
        case FH_OK:
            app_file_apply(a);
            return;
        case FH_CANCEL:
            a->screen = SCREEN_MAIN;
            break;
        default:
            return;
        }
        a->dirty = 1;
    }
}

/* ---------------------------------------------------------------- keys */

static void main_key(cp_app *a, int key)
{
    if (a->help) {
        a->help = 0;
        a->dirty = 1;
        if (key == K_0)
            return;
    }

    switch (key) {
    case K_1: a->tool = TOOL_PENCIL; set_status(a, "PENCIL"); break;
    case K_2: a->tool = TOOL_ERASER; set_status(a, "ERASER"); break;
    case K_3: a->tool = TOOL_FILL;   set_status(a, "FILL");   break;
    case K_4: a->tool = TOOL_PICK;   set_status(a, "PICK");   break;
    case K_5: a->tool = TOOL_PAN;    set_status(a, "PAN");    break;

    case K_ADD:  brush_set(a, BR_SIZE, a->size + 1); set_status(a, "BRUSH UP"); break;
    case K_SUB:  brush_set(a, BR_SIZE, a->size - 1); set_status(a, "BRUSH DOWN"); break;

    case K_EXE: {
        int i, idx = 0;
        for (i = 0; i < ZOOM_COUNT; i++)
            if (ZOOMS[i] == a->zoom)
                idx = i;
        set_zoom_index(a, idx + 1);
        set_status(a, "ZOOM");
        break;
    }

    case K_LEFT  : a->pan_x -= 8; clamp_pan(a); break;
    case K_RIGHT : a->pan_x += 8; clamp_pan(a); break;
    case K_UP    : a->pan_y -= 8; clamp_pan(a); break;
    case K_DOWN  : a->pan_y += 8; clamp_pan(a); break;

    case K_Z:
        set_status(a, undo_pop(&a->undo, &a->cv) ? "UNDO OK" : "NO UNDO");
        break;
    case K_REDO:
        set_status(a, redo_pop(&a->undo, &a->cv) ? "REDO OK" : "NO REDO");
        break;
    case K_X:
        a->cv.active = 1 - a->cv.active;
        set_status(a, "LAYER SWAP");
        break;
    case K_Y:
        a->vis[a->cv.active] = !a->vis[a->cv.active];
        set_status(a, "VIS TOGGLE");
        break;

    case K_6: app_file_open(a, FILE_SAVE); return;
    case K_7: app_file_open(a, FILE_LOAD); return;
    case K_8: app_file_open(a, FILE_BMP); return;
    case K_9:
        undo_push(&a->undo, &a->cv);
        canvas_blank(&a->cv, a->cv.active);
        set_status(a, "LAYER CLEAR");
        break;
    case K_0:
        a->help = 1;
        set_status(a, "HELP");
        break;
    case K_CLEAR:
        a->quit = 1;
        return;
    default:
        return;
    }
    a->dirty = 1;
}

/* -------------------------------------------------------------- strokes */

static void stroke_stamp(cp_app *a, int cx, int cy)
{
    int s = a->size;
    int half = (s - 1) / 2;
    int step = a->flow * 255 / 100;
    int cap = a->opacity * 255 / 100;
    int dx, dy;

    for (dy = 0; dy < s; dy++) {
        for (dx = 0; dx < s; dx++) {
            int x = cx - half + dx;
            int y = cy - half + dy;
            size_t i;
            int old, nw;

            if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
                continue;
            i = (size_t)y * CP_W + x;
            if (a->tool == TOOL_ERASER) {
                a->cv.l[a->cv.active].msk[i] = 0;
                continue;
            }
            old = a->cov[i];
            nw = old + step;
            if (nw > cap)
                nw = cap;
            if (nw <= old)
                continue;
            canvas_blend(&a->cv, a->cv.active, x, y, a->pal.cur, nw - old);
            a->cov[i] = (uint8_t)nw;
        }
    }
    app_mark_canvas(a, cx - half, cy - half, cx - half + s, cy - half + s);
}

static void stroke_begin(cp_app *a, int cx, int cy)
{
    undo_push(&a->undo, &a->cv);
    app_mark_full(a);          /* refresh the status line / undo counter once */
    memset(a->cov, 0, (size_t)CP_W * CP_H);
    a->drawing = 1;
    a->stroke_step = 0;
    a->last_cx = cx;
    a->last_cy = cy;
    stroke_stamp(a, cx, cy);
}

static void stroke_extend(cp_app *a, int x1, int y1)
{
    int x0 = a->last_cx, y0 = a->last_cy;
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1;
    int sy = dy < 0 ? -1 : 1;
    int err, e2;
    int counter = a->stroke_step;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;

    for (;;) {
        int nx, ny;
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        nx = x0;
        ny = y0;
        counter++;
        if (counter >= a->spacing) {
            stroke_stamp(a, nx, ny);
            counter = 0;
        }
    }
    a->stroke_step = counter;
    a->last_cx = x1;
    a->last_cy = y1;
}

/* -------------------------------------------------------------- touches */

static void touch_main(cp_app *a, int sx, int sy, int phase)
{
    int cx, cy;

    if (phase == KEYDIR_DOWN && sy >= VIEW_H) {
        int btn = ui_bar_button(sx, sy);
        int slot = ui_bar_swatch(sx, sy);

        if (btn == BTN_PEN)   { a->tool = TOOL_PENCIL; set_status(a, "PENCIL"); }
        else if (btn == BTN_ERASE) { a->tool = TOOL_ERASER; set_status(a, "ERASER"); }
        else if (btn == BTN_FILL)  { a->tool = TOOL_FILL;   set_status(a, "FILL"); }
        else if (btn == BTN_PICK)  { a->tool = TOOL_PICK;   set_status(a, "PICK"); }
        else if (btn == BTN_PAN)   { a->tool = TOOL_PAN;    set_status(a, "PAN"); }
        else if (btn == BTN_BRUSH) { app_brush_open(a); }
        else if (btn == BTN_COLOR) { app_color_open(a); }
        else if (slot >= 0) {
            if (slot < CP_PAL)
                palette_select(&a->pal, a->pal.pal[slot]);   /* select only */
            else if (slot - CP_PAL < a->pal.n_recent)
                palette_select(&a->pal, a->pal.recent[slot - CP_PAL]);
            set_status(a, "COLOR");
        }
        a->dirty = 1;
        return;
    }

    if (sy >= VIEW_H)
        return;

    ui_screen_to_canvas(a, sx, sy, &cx, &cy);

    if (a->tool == TOOL_PAN) {
        if (phase == KEYDIR_DOWN) {
            a->last_sx = sx;
            a->last_sy = sy;
            a->drawing = 1;
        } else if (a->drawing) {
            a->pan_x -= sx - a->last_sx;
            a->pan_y -= sy - a->last_sy;
            a->last_sx = sx;
            a->last_sy = sy;
            clamp_pan(a);
            if (phase == KEYDIR_UP)
                a->drawing = 0;
        }
        a->dirty = 1;
        return;
    }

    if (cx < 0 || cx >= CP_W || cy < 0 || cy >= CP_H) {
        if (a->tool == TOOL_PICK || a->tool == TOOL_FILL ||
            phase == KEYDIR_DOWN || phase == KEYDIR_UP) {
            a->drawing = 0;
            return;
        }
        cx = clamp_int(cx, 0, CP_W - 1);
        cy = clamp_int(cy, 0, CP_H - 1);
    }

    if (a->tool == TOOL_PICK) {
        if (phase == KEYDIR_DOWN) {
            if (a->vis[0] && a->cv.l[0].msk[cy * CP_W + cx]) {
                palette_use(&a->pal, a->cv.l[0].col[cy * CP_W + cx]);
                set_status(a, "PICKED");
            } else if (a->vis[1] && a->cv.l[1].msk[cy * CP_W + cx]) {
                palette_use(&a->pal, a->cv.l[1].col[cy * CP_W + cx]);
                set_status(a, "PICKED");
            }
            a->dirty = 1;
        }
        return;
    }

    if (a->tool == TOOL_FILL) {
        if (phase == KEYDIR_DOWN) {
            cp_layer *L = &a->cv.l[a->cv.active];
            size_t i = (size_t)cy * CP_W + cx;
            if (L->msk[i] == 0xFF && L->col[i] == a->pal.cur) {
                set_status(a, "FILL SAME");      /* nothing to do */
                a->dirty = 1;
                return;
            }
            undo_push(&a->undo, &a->cv);
            tool_fill(&a->cv, a->pal.cur, cx, cy);
            set_status(a, "FILLED");
            a->dirty = 1;
        }
        return;
    }

    if (phase == KEYDIR_DOWN) {
        stroke_begin(a, cx, cy);
        a->dirty = 1;
    } else if (a->drawing && (phase == KEYDIR_HELD || phase == KEYDIR_UP)) {
        stroke_extend(a, cx, cy);
        a->dirty = 1;
    }
    if (phase == KEYDIR_UP)
        a->drawing = 0;
}

void app_event(cp_app *a, const cp_event *ev)
{
    if (!ev)
        return;

    if (a->toast_on) {
        /* the confirmation box swallows input until the user taps/keys once */
        if (ev->type == EV_KEY ||
            (ev->type == EV_TOUCH && ev->dir == KEYDIR_DOWN)) {
            a->toast_on = 0;
            app_mark_full(a);
        }
        return;
    }

    if (a->screen == SCREEN_COLOR) {
        color_screen_event(a, ev);
        return;
    }
    if (a->screen == SCREEN_BRUSH) {
        brush_screen_event(a, ev);
        return;
    }
    if (a->screen == SCREEN_FILE) {
        file_screen_event(a, ev);
        return;
    }

    if (ev->type == EV_KEY) {
        if (ev->dir == KEYDIR_DOWN)
            main_key(a, ev->key);
        return;
    }
    if (ev->type != EV_TOUCH)
        return;

    if (a->help) {
        a->help = 0;
        a->dirty = 1;
    }
    if (ev->dir == KEYDIR_DOWN) {
        touch_main(a, ev->x, ev->y, KEYDIR_DOWN);
        return;
    }
    if (ev->y >= VIEW_H)
        return;
    if (ev->dir == KEYDIR_HELD)
        touch_main(a, ev->x, ev->y, KEYDIR_HELD);
    else if (ev->dir == KEYDIR_UP)
        touch_main(a, ev->x, ev->y, KEYDIR_UP);
}

/* -------------------------------------------------------------- render */

void app_render_only(cp_app *a)
{
    ui_render(a);
}

void app_render(cp_app *a)
{
    if (a->full_dirty || !a->rect_valid)
        ui_render(a);
    else
        ui_render_view_rect(a, a->rx0, a->ry0, a->rx1, a->ry1);

    plat_present();
    a->dirty = 0;
    a->full_dirty = 0;
    a->rect_valid = 0;
}
