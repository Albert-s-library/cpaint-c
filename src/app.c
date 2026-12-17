/* app.c - event handling and the drawing state machine */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "app.h"
#include "sfmt.h"
#include "color.h"
#include "fileio.h"
#include "ui.h"

static const int ZOOMS[] = {2, 3, 4, 6, 8, 16};
#define ZOOM_COUNT ((int)(sizeof(ZOOMS) / sizeof(ZOOMS[0])))

/* anti alias pass and coverage flush: defined with the stroke engine, also
 * used by the shape tool (which rasterises its outline into the same mask) */
static void aa_apply(cp_app *a, int layer, uint16_t color, int erase,
                     int x0, int y0, int x1, int y1);
static void cov_flush(cp_app *a, int layer, uint16_t color, int erase,
                      int x0, int y0, int x1, int y1);

static int clamp_int(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* ---------------------------------------------------------------- dirty */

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
    if (y1 > SCREEN_H) y1 = SCREEN_H;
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

static void comp_mark(cp_app *a, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > CP_W) x1 = CP_W;
    if (y1 > CP_H) y1 = CP_H;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (!a->comp_dirty) {
        a->comp_dirty = 1;
        a->cx0 = x0; a->cy0 = y0; a->cx1 = x1; a->cy1 = y1;
    } else {
        if (x0 < a->cx0) a->cx0 = x0;
        if (y0 < a->cy0) a->cy0 = y0;
        if (x1 > a->cx1) a->cx1 = x1;
        if (y1 > a->cy1) a->cy1 = y1;
    }
}

void app_invalidate_all(cp_app *a)
{
    comp_mark(a, 0, 0, CP_W, CP_H);
    a->maps_dirty = 1;
    app_mark_full(a);
}

/* the status box prints the undo/redo counters, so it has to be repainted
 * whenever they move (a stroke commit changes them without touching it).
 * It keeps its own damage flag: folding it into the stroke rectangle would
 * turn a few hundred pixels of push into a full band across the screen. */
void app_mark_box(cp_app *a)
{
    if (a->full_dirty)
        return;                   /* a full redraw covers it anyway */
    a->box_dirty = 1;
    a->dirty = 1;
}

/* the menu is where the battery is shown, so the reading is taken here */
void app_menu_open(cp_app *a)
{
    a->screen = SCREEN_MENU;
    a->bat_cv = plat_battery_cv();
    app_mark_full(a);
}

/* Casio's own curve: 3.47 / 3.83 / 4.29 / 4.75 V -> 0 / 33 / 67 / 100 %.
 * Piecewise linear so a half empty pack reads half empty, and a pack the OS
 * calls 67 % at 4.29 V does not show up as "nearly empty" here. */
int app_battery_percent(int cv)
{
    if (cv <= BAT_L0_CV)
        return 0;
    if (cv >= BAT_L3_CV)
        return 100;
    if (cv > BAT_L2_CV)
        return 67 + (cv - BAT_L2_CV) * 33 / (BAT_L3_CV - BAT_L2_CV);
    if (cv > BAT_L1_CV)
        return 33 + (cv - BAT_L1_CV) * 34 / (BAT_L2_CV - BAT_L1_CV);
    return (cv - BAT_L0_CV) * 33 / (BAT_L1_CV - BAT_L0_CV);
}

void app_toast(cp_app *a, const char *msg)
{
    cp_fmt(a->toast, sizeof(a->toast), "%s", msg);
    a->toast_on = 1;
    a->toast_ticks = TOAST_TICKS;
    app_mark_full(a);
}

/* the confirmation box hides itself, no tap needed */
void app_tick(cp_app *a)
{
    if (!a->toast_on)
        return;
    if (--a->toast_ticks > 0)
        return;
    a->toast_on = 0;
    app_mark_full(a);
}

void app_mark_canvas(cp_app *a, int cx0, int cy0, int cx1, int cy1)
{
    int z = a->zoom > 0 ? a->zoom : 1;
    int x0, y0, x1, y1;

    comp_mark(a, cx0, cy0, cx1, cy1);

    /* a marquee floats over the canvas without its own backing store */
    if (a->sel_state != SEL_NONE) {
        app_mark_full(a);
        return;
    }

    x0 = cx0 * z - a->pan_x;
    y0 = cy0 * z - a->pan_y;
    x1 = cx1 * z - a->pan_x;
    y1 = cy1 * z - a->pan_y;
    if (x1 <= 0 || y1 <= 0 || x0 >= SCREEN_W || y0 >= VIEW_H)
        return;
    app_mark_rect(a, x0, y0, x1, y1);
}

/* ----------------------------------------------------------------- maps */

static void update_maps(cp_app *a)
{
    int i;
    int z = a->zoom > 0 ? a->zoom : 1;

    for (i = 0; i < SCREEN_W; i++) {
        int c = (i + a->pan_x) / z;
        a->mapx[i] = (c >= 0 && c < CP_W) ? (int16_t)c : (int16_t)-1;
    }
    for (i = 0; i < VIEW_H; i++) {
        int c = (i + a->pan_y) / z;
        a->mapy[i] = (c >= 0 && c < CP_H) ? (int16_t)c : (int16_t)-1;
    }
    a->maps_dirty = 0;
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
    a->maps_dirty = 1;
    app_mark_full(a);
}

static int zoom_index(const cp_app *a)
{
    int i;
    for (i = 0; i < ZOOM_COUNT; i++)
        if (ZOOMS[i] == a->zoom)
            return i;
    return 0;
}

/* ------------------------------------------------------------ palette */

static const cp_color *cur_col(const cp_app *a)
{
    return palette_cur(&a->pal);
}

static int cur_transparent(const cp_app *a)
{
    return cur_col(a)->a == 0 || a->opacity == 0;
}

/* ---------------------------------------------------------------- init */

int app_init(cp_app *a)
{
    size_t n = (size_t)CP_W * CP_H;

    memset(a, 0, sizeof(*a));
    if (canvas_init(&a->cv) != 0)
        return -1;
    if (undo_init(&a->undo) != 0) {
        canvas_dispose(&a->cv);
        return -1;
    }
    palette_reset(&a->pal);

    a->cache = (uint16_t *)malloc(n * sizeof(uint16_t));
    a->cov = (uint8_t *)calloc(n, 1);
    a->mapx = (int16_t *)malloc(SCREEN_W * sizeof(int16_t));
    a->mapy = (int16_t *)malloc(VIEW_H * sizeof(int16_t));
    a->clip_col = (uint16_t *)malloc(n * sizeof(uint16_t));
    a->clip_a = (uint8_t *)malloc(n);
    a->grab_col = (uint16_t *)malloc(n * sizeof(uint16_t));
    a->grab_a = (uint8_t *)malloc(n);
    if (!a->cache || !a->cov || !a->mapx || !a->mapy ||
        !a->clip_col || !a->clip_a || !a->grab_col || !a->grab_a) {
        app_dispose(a);
        return -1;
    }

    a->screen = SCREEN_MAIN;
    a->tool = TOOL_PENCIL;
    a->zoom = 2;                   /* always start at the smallest zoom */
    a->pan_x = 0;
    a->pan_y = 0;
    a->cv.active = 0;              /* layer 1 */
    a->vis[0] = 1;
    a->vis[1] = 1;
    a->size = 1;
    a->spacing = 1;
    a->opacity = 100;
    a->flow = 100;
    a->aa = 0;
    a->br_sel = BR_SIZE;
    a->br_drag = -1;
    a->box_side = 0;
    a->rep_key = -1;
    a->undo_key = -1;
    a->shape = SHAPE_NONE;
    a->sp_n = 0;
    a->bz_n = 0;
    a->bz_drag = -1;
    a->bz_handle = 0;
    a->bat_cv = -1;                /* sampled the first time the menu opens */

    app_load_config(a);            /* colours only, nothing else          */
    a->maps_dirty = 1;
    comp_mark(a, 0, 0, CP_W, CP_H);
    app_mark_full(a);
    return 0;
}

void app_dispose(cp_app *a)
{
    free(a->cache);
    free(a->cov);
    free(a->mapx);
    free(a->mapy);
    free(a->clip_col);
    free(a->clip_a);
    free(a->grab_col);
    free(a->grab_a);
    a->cache = NULL;
    a->cov = NULL;
    a->mapx = NULL;
    a->mapy = NULL;
    a->clip_col = NULL;
    a->clip_a = NULL;
    a->grab_col = NULL;
    a->grab_a = NULL;
    undo_dispose(&a->undo);
    canvas_dispose(&a->cv);
}

/* --------------------------------------------------------------- colour */

static void ce_sync_from_hsv(cp_app *a)
{
    col_hsv_to_rgb555(a->ce.h, a->ce.s, a->ce.v, &a->ce.r, &a->ce.g, &a->ce.b);
    /*
     * White, grey and black have no hue (and black has no saturation), so
     * several HSV values paint the same RGB colour.  Pick the same fixed
     * default as RGB -> HSV: red.  Without this the HSV bars would keep a
     * stale hue for an achromatic colour.
     */
    if (a->ce.r == a->ce.g && a->ce.g == a->ce.b) {
        a->ce.h = 0;
        a->ce.s = 0;
    }
}

static void ce_sync_from_rgb(cp_app *a)
{
    uint16_t c = col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b);
    col_rgb565_to_hsv(c, &a->ce.h, &a->ce.s, &a->ce.v);
}

void app_color_open(cp_app *a)
{
    const cp_color *c = cur_col(a);
    uint16_t col = c->a ? c->col : a->pal.slot[0].col;

    col_565_to_rgb555(col, &a->ce.r, &a->ce.g, &a->ce.b);
    col_rgb565_to_hsv(col, &a->ce.h, &a->ce.s, &a->ce.v);
    a->ce.a = c->a ? ALPHA_OPAQUE : 0;
    a->ce.mode = 0;
    a->screen = SCREEN_COLOR;
    a->ce_drag = 0;
    app_mark_full(a);
}

void app_color_apply(cp_app *a)
{
    palette_store(&a->pal, col_rgb555_to_565(a->ce.r, a->ce.g, a->ce.b), a->ce.a);
    a->screen = SCREEN_MAIN;
    app_mark_full(a);
}

static void ce_sync(cp_app *a)
{
    if (a->ce.mode == 0)
        ce_sync_from_hsv(a);
    else
        ce_sync_from_rgb(a);
}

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
    a->ce.a = ALPHA_OPAQUE;
    if (a->ce.mode == 0) {
        int v = bar_to_value(x, 255);
        if (bar == CH_HUE)
            a->ce.h = v;
        else if (bar == CH_SAT)
            a->ce.s = v;
        else
            a->ce.v = v;
    } else {
        int v = bar_to_value(x, 31);
        if (bar == CH_HUE)
            a->ce.r = v;
        else if (bar == CH_SAT)
            a->ce.g = v;
        else
            a->ce.b = v;
    }
    ce_sync(a);
}

static void color_toggle_mode(cp_app *a)
{
    a->ce.mode = !a->ce.mode;
    /*
     * RGB (r,g,b) is the colour that gets stored; HSV is only a view of it.
     * Converting the other way on every switch would round RGB -> HSV -> RGB
     * through 5-bit channels and slowly move the colour, so only refresh the
     * HSV bars when entering HSV mode.  ce_sync() keeps RGB current whenever
     * HSV is actually edited.
     */
    if (a->ce.mode == 0)
        ce_sync_from_rgb(a);
}

static void color_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        int key = ev->key;
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (key) {
        case K_EXE: app_color_apply(a); return;
        case K_BACK:
            a->screen = SCREEN_MAIN;
            app_mark_full(a);
            return;
        case K_0: color_toggle_mode(a); break;
        case K_LEFT:
        case K_RIGHT: {
            int d = (key == K_RIGHT) ? 1 : -1;
            a->ce.a = ALPHA_OPAQUE;
            if (a->ce.mode == 0)
                a->ce.h = clamp_int(a->ce.h + d * 4, 0, 255);
            else
                a->ce.r = clamp_int(a->ce.r + d, 0, 31);
            break;
        }
        case K_UP:
        case K_DOWN: {
            int d = (key == K_UP) ? 1 : -1;
            a->ce.a = ALPHA_OPAQUE;
            if (a->ce.mode == 0)
                a->ce.v = clamp_int(a->ce.v + d * 4, 0, 255);
            else
                a->ce.g = clamp_int(a->ce.g + d, 0, 31);
            break;
        }
        case K_ADD:
        case K_SUB: {
            int d = (key == K_ADD) ? 1 : -1;
            a->ce.a = ALPHA_OPAQUE;
            if (a->ce.mode == 0)
                a->ce.s = clamp_int(a->ce.s + d * 8, 0, 255);
            else
                a->ce.b = clamp_int(a->ce.b + d, 0, 31);
            break;
        }
        case K_CLEAR:
            a->screen = SCREEN_MAIN;
            app_mark_full(a);
            return;
        default:
            return;
        }
        ce_sync(a);
        app_mark_full(a);
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int slot = ui_color_slot(ev->x, ev->y);
        int prep = ui_color_prep_at(ev->x, ev->y);
        if (slot >= 0 || prep >= 0) {
            cp_color c;
            if (prep >= 0)
                ui_color_prep_get(prep, &c);
            else
                c = a->pal.slot[slot];
            col_565_to_rgb555(c.col, &a->ce.r, &a->ce.g, &a->ce.b);
            col_rgb565_to_hsv(c.col, &a->ce.h, &a->ce.s, &a->ce.v);
            a->ce.a = c.a ? ALPHA_OPAQUE : 0;
            a->ce_drag = 0;
            app_mark_full(a);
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
        app_mark_full(a);
        return;
    }

    if (ev->dir == KEYDIR_HELD && a->ce_drag) {
        color_set_from_x(a, a->ce_drag, ev->x);
        app_mark_full(a);
    } else if (ev->dir == KEYDIR_UP) {
        a->ce_drag = 0;
    }
}

/* --------------------------------------------------------------- brush */

void app_brush_open(cp_app *a)
{
    a->screen = SCREEN_BRUSH;
    a->br_sel = BR_SIZE;
    a->br_drag = -1;
    app_mark_full(a);
}

static void brush_set(cp_app *a, int which, int value)
{
    switch (which) {
    case BR_SIZE:    a->size = clamp_int(value, 1, 16); break;
    case BR_SPACING: a->spacing = clamp_int(value, 1, 16); break;
    case BR_OPACITY: a->opacity = clamp_int(value, 0, 100); break;
    case BR_FLOW:    a->flow = clamp_int(value, 0, 100); break;
    case BR_EDGE:    a->aa = value ? 1 : 0; break;
    }
}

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

static void brush_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_EXE:
        case K_BACK:
        case K_CLEAR:
            a->screen = SCREEN_MAIN;
            app_mark_full(a);
            return;
        case K_UP:
            a->br_sel = clamp_int(a->br_sel - 1, 0, BR_COUNT - 1);
            break;
        case K_DOWN:
            a->br_sel = clamp_int(a->br_sel + 1, 0, BR_COUNT - 1);
            break;
        case K_LEFT:
        case K_RIGHT: {
            int step;
            int v;
            if (a->br_sel == BR_EDGE) {
                brush_set(a, BR_EDGE, a->aa ? 0 : 1);
                break;
            }
            step = (a->br_sel >= BR_OPACITY) ? 5 : 1;
            v = brush_get(a, a->br_sel);
            brush_set(a, a->br_sel, v + (ev->key == K_LEFT ? -step : step));
            break;
        }
        default:
            return;
        }
        app_mark_full(a);
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int hit = ui_brush_hit(ev->x, ev->y);
        if (hit == CH_BR_TOGGLE) {
            a->br_sel = BR_EDGE;
            a->br_drag = -1;
            brush_set(a, BR_EDGE, a->aa ? 0 : 1);
            app_mark_full(a);
            return;
        }
        if (hit >= 0 && hit < BR_COUNT) {
            a->br_drag = hit;
            a->br_sel = hit;
            brush_set(a, hit, ui_brush_value(hit, ev->x));
        } else if (hit == CH_OK || hit == CH_CANCEL) {
            a->screen = SCREEN_MAIN;
        }
        app_mark_full(a);
        return;
    }
    if (ev->dir == KEYDIR_HELD && a->br_drag >= 0) {
        brush_set(a, a->br_drag, ui_brush_value(a->br_drag, ev->x));
        app_mark_full(a);
    } else if (ev->dir == KEYDIR_UP) {
        a->br_drag = -1;
    }
}

/* ----------------------------------------------------------- file dialog */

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
    const char *def = (mode == FILE_BMP) ? "cpaint.bmp" : "cpaint.cpc";

    a->file_mode = mode;
    a->file_fresh = 1;
    a->file_caps = 0;
    strncpy(a->fname, def, sizeof(a->fname) - 1);
    a->fname[sizeof(a->fname) - 1] = 0;
    a->screen = SCREEN_FILE;
    app_mark_full(a);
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
        app_mark_full(a);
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
        /* a freshly opened document has no history of its own */
        if (ok == 0)
            undo_reset(&a->undo);
        break;
    case FILE_BMP:
        ok = app_export_bmp(a, a->fname);
        break;
    }

    a->screen = SCREEN_MAIN;
    app_invalidate_all(a);             /* the whole picture may have changed */
    if (ok == 0) {
        /* the progress box did its job: it closes itself immediately, no tap
         * and no "saved" reminder in the way of the next stroke */
        a->toast_on = 0;
        a->toast_ticks = 0;
        a->toast[0] = 0;
    } else {
        const char *why = "FILE FAIL";
        if (a->file_mode == FILE_LOAD && has_bmp_suffix(a->fname)) {
            if (ok == BMP_EFMT)
                why = "BMP FORMAT";
            else if (ok == BMP_EBIG)
                why = "BMP TOO BIG";
            else if (ok == BMP_EOPEN)
                why = "BMP OPEN";
        }
        app_toast(a, why);             /* an error stays a moment (or a tap) */
    }
    app_render(a);                     /* show the loaded picture right away */
    app_mark_full(a);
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
        app_mark_full(a);
        return;
    }

    if (ev->dir == KEYDIR_DOWN) {
        int ch = 0;
        switch (ui_file_hit(a, ev->x, ev->y, &ch)) {
        case FH_CHAR:
            fname_add(a, ch);
            break;
        case FH_DEL:
            fname_backspace(a);
            break;
        case FH_CAPS:
            a->file_caps = !a->file_caps;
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
        app_mark_full(a);
    }
}

/* -------------------------------------------------------------- shapes */

void app_shape_open(cp_app *a)
{
    a->screen = SCREEN_SHAPE;
    a->sp_n = 0;
    app_mark_full(a);
}

void app_shape_select(cp_app *a, int shape)
{
    if (shape < SHAPE_NONE || shape >= SHAPE_COUNT)
        return;
    a->shape = shape;
    a->sp_n = 0;
    a->bz_n = 0;                   /* a new pen starts from nothing */
    a->bz_drag = -1;
    a->bz_handle = 0;
    a->screen = SCREEN_MAIN;
    app_mark_full(a);
}

static void shape_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_EXE:
        case K_BACK:
        case K_CLEAR:
        case K_0:
            a->screen = SCREEN_MAIN;
            app_mark_full(a);
            return;
        default:
            return;
        }
    }
    if (ev->dir != KEYDIR_DOWN)
        return;
    {
        int hit = ui_shape_hit(ev->x, ev->y);

        if (hit == SHAPE_HIT_CLOSE)
            app_shape_select(a, SHAPE_NONE);
        else if (hit >= SHAPE_LINE && hit < SHAPE_COUNT)
            app_shape_select(a, hit);
    }
}

/* one tap of the shape tool: the last tap draws the outline */
/* ------------------------------------------------------------ pen tool */

/* nearest anchor within 
 canvas pixels, or -1 */
static int bez_find(const cp_app *a, int cx, int cy, int r)
{
    int i, best = -1, bd = r * r + 1;

    for (i = 0; i < a->bz_n; i++) {
        int dx = a->bz_x[i] - cx, dy = a->bz_y[i] - cy;
        int d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* nearest handle end (anchor + handle) within 
, or -1 */
static int bez_find_handle(const cp_app *a, int cx, int cy, int r)
{
    int i, best = -1, bd = r * r + 1;

    for (i = 0; i < a->bz_n; i++) {
        int dx = a->bz_x[i] + a->bz_hx[i] - cx;
        int dy = a->bz_y[i] + a->bz_hy[i] - cy;
        int d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* one cubic at parameter t (0..256), de Casteljau so nothing overflows:
 * the obvious w0..w3 weights overflow a 32 bit long on the calculator */
static int bez_point(int p0, int c1, int c2, int p3, int t)
{
    int a = p0 + ((c1 - p0) * t >> 8);
    int b = c1 + ((c2 - c1) * t >> 8);
    int c = c2 + ((p3 - c2) * t >> 8);
    int d = a + ((b - a) * t >> 8);
    int e = b + ((c - b) * t >> 8);

    return d + ((e - d) * t >> 8);
}

/* sample one cubic segment into the coverage mask */
static void bez_segment(cp_app *a, int i, int color, int erase, int layer)
{
    int x0 = a->bz_x[i], y0 = a->bz_y[i];
    int x1 = a->bz_x[i + 1], y1 = a->bz_y[i + 1];
    int c1x = x0 + a->bz_hx[i], c1y = y0 + a->bz_hy[i];
    int c2x = x1 - a->bz_hx[i + 1], c2y = y1 - a->bz_hy[i + 1];
    int px = x0, py = y0, k, steps;

    /* sample by the length of the control polygon, not the chord: a tight
     * bend has a long arc over a short distance, and sampling it by the chord
     * cuts the corner and makes the curve look chopped off */
    steps = (abs(c1x - x0) + abs(c1y - y0) +
             abs(c2x - c1x) + abs(c2y - c1y) +
             abs(x1 - c2x) + abs(y1 - c2y)) / 3;
    steps += 4;
    if (steps < 8)
        steps = 8;
    if (steps > 160)
        steps = 160;
    for (k = 1; k <= steps; k++) {
        int t = k * 256 / steps;                 /* 0..256 */
        int nx = bez_point(x0, c1x, c2x, x1, t);
        int ny = bez_point(y0, c1y, c2y, y1, t);

        tool_line(&a->cv, layer, color, erase, px, py, nx, ny, a->size);
        px = nx;
        py = ny;
    }
}

/* the tap that a bezier anchor or handle takes */
static void bezier_event(cp_app *a, int cx, int cy, int phase)
{
    int hit;

    if (phase == KEYDIR_DOWN) {
        hit = bez_find_handle(a, cx, cy, 4);
        if (hit >= 0) {                       /* grab a handle         */
            a->bz_drag = hit;
            a->bz_handle = 1;
            return;
        }
        hit = bez_find(a, cx, cy, 4);
        if (hit >= 0) {                       /* move an existing point */
            if (a->bz_last == hit && a->bz_n >= 2) {
                /* tapping the last anchor again finishes the path */
                app_shape_bezier_finish(a);
                a->shape = SHAPE_NONE;
                app_mark_full(a);
                return;
            }
            a->bz_drag = hit;
            a->bz_handle = 0;
            a->bz_last = hit;
            return;
        }
        if (a->bz_n < CP_BEZ) {
            int i = a->bz_n++;
            a->bz_x[i] = clamp_int(cx, 0, CP_W - 1);
            a->bz_y[i] = clamp_int(cy, 0, CP_H - 1);
            a->bz_hx[i] = 0;
            a->bz_hy[i] = 0;
            a->bz_drag = i;
            a->bz_last = i;
            a->bz_handle = 1;                 /* dragging pulls the handle */
            app_mark_full(a);
        }
        return;
    }

    if (phase == KEYDIR_HELD || phase == KEYDIR_UP) {
        int i = a->bz_drag;

        if (i < 0 || i >= a->bz_n) {
            if (phase == KEYDIR_UP)
                a->bz_drag = -1;
            return;
        }
        if (a->bz_handle) {
            int hx = cx - a->bz_x[i], hy = cy - a->bz_y[i];
            if (hx * hx + hy * hy >= 16) {    /* a real pull, not a shaky tap */
                a->bz_hx[i] = hx;
                a->bz_hy[i] = hy;
            }
        } else {
            a->bz_x[i] = clamp_int(cx, 0, CP_W - 1);
            a->bz_y[i] = clamp_int(cy, 0, CP_H - 1);
        }
        if (phase == KEYDIR_UP) {
            a->bz_drag = -1;
            a->bz_handle = 0;
        }
        app_mark_full(a);
    }
}

/* rasterise the whole path, once, as one undo step */
/* returns 1 when something was drawn */
int app_shape_bezier_finish(cp_app *a)
{
    int i, x0 = 0, y0 = 0, x1 = 0, y1 = 0, layer = a->cv.active;
    uint16_t color = cur_col(a)->col;
    int erase = (a->tool == TOOL_ERASER) || cur_transparent(a);

    if (a->bz_n < 2) {
        app_toast(a, "PEN: 2 POINTS FIRST");
        return 0;
    }
    if (!a->vis[layer]) {
        app_toast(a, "LAYER HIDDEN");
        return 0;
    }

    /* The cubic stays inside the hull of its four control points, and each
     * anchor is used twice: as the outgoing handle (+h) of one segment and as
     * the incoming handle (-h) of the previous one.  Both have to be in the
     * box, otherwise a sharp bend bulges outside it and the flush clips the
     * curve, which is what made bent segments come out short. */
    for (i = 0; i < a->bz_n; i++) {
        int ax = a->bz_x[i], ay = a->bz_y[i];
        int hx = ax + a->bz_hx[i], hy = ay + a->bz_hy[i];
        int gx = ax - a->bz_hx[i], gy = ay - a->bz_hy[i];
        if (i == 0) {
            x0 = x1 = ax;
            y0 = y1 = ay;
        }
        if (ax < x0) x0 = ax;
        if (ay < y0) y0 = ay;
        if (ax > x1) x1 = ax;
        if (ay > y1) y1 = ay;
        if (hx < x0) x0 = hx;
        if (hy < y0) y0 = hy;
        if (hx > x1) x1 = hx;
        if (hy > y1) y1 = hy;
        if (gx < x0) x0 = gx;
        if (gy < y0) y0 = gy;
        if (gx > x1) x1 = gx;
        if (gy > y1) y1 = gy;
    }
    x0 -= a->size + 2;
    y0 -= a->size + 2;
    x1 += a->size + 2;
    y1 += a->size + 2;
    undo_push_rect(&a->undo, &a->cv, layer, x0, y0, x1, y1);

    memset(a->cov, 0, (size_t)CP_W * CP_H);
    tool_cov_sink(a->cov);
    for (i = 0; i + 1 < a->bz_n; i++)
        bez_segment(a, i, color, erase, layer);
    tool_cov_sink(NULL);
    cov_flush(a, layer, color, erase, x0, y0, x1, y1);
    aa_apply(a, layer, color, erase, x0, y0, x1, y1);
    {
        /* if the path changed nothing the pen looks broken: say why.  The
         * usual cause is a transparent colour, which erases instead of
         * painting, or drawing with the colour of the layer underneath */
        const cp_layer *L = &a->cv.l[layer];
        int changed = 0, xx, yy;

        for (yy = y0; yy < y1 && !changed; yy++)
            for (xx = x0; xx < x1; xx++) {
                size_t k = (size_t)yy * CP_W + xx;
                if (L->col[k] != a->undo.pre.col[k] ||
                    L->a[k] != a->undo.pre.a[k]) {
                    changed = 1;
                    break;
                }
            }
        if (!changed)
            app_toast(a, erase ? "COLOUR IS TRANSPARENT: IT ERASES"
                               : "NOTHING DRAWN: TRY ANOTHER COLOUR");
    }
    undo_commit(&a->undo, &a->cv);

    a->bz_n = 0;
    a->bz_drag = -1;
    a->bz_last = -1;
    a->shape = SHAPE_NONE;
    /* the path was written straight into the layers, so the cached composite
     * has to be thrown away over that rectangle: app_mark_full only pushes
     * the UI, and the screen would keep showing the old picture until
     * something else invalidated the canvas */
    app_mark_canvas(a, x0, y0, x1, y1);
    app_mark_full(a);
    return 1;
}

/* the small bar under the canvas while a shape tool is active */
void app_shape_bar(cp_app *a, int action)
{
    if (a->shape == SHAPE_NONE)
        return;
    if (action == 0) {                        /* undo the last point */
        if (a->shape == SHAPE_BEZIER) {
            if (a->bz_n > 0)
                a->bz_n--;
            a->bz_drag = -1;
        } else if (a->sp_n > 0) {
            a->sp_n--;
        }
        app_mark_full(a);
        return;
    }
    if (a->shape == SHAPE_BEZIER) {
        if (!app_shape_bezier_finish(a))
            return;                /* keep the points, the toast explains */
    }
    a->sp_n = 0;
    a->shape = SHAPE_NONE;
    app_mark_full(a);
}

static void shape_tap(cp_app *a, int cx, int cy)
{
    int need = shape_points(a->shape);
    int xs[3], ys[3], i;
    int x0, y0, x1, y1;
    const cp_color *c = cur_col(a);
    int erase = (a->tool == TOOL_ERASER) || cur_transparent(a);

    if (!a->vis[a->cv.active])
        return;                        /* a hidden layer is never written to */
    if (a->sp_n >= need)
        a->sp_n = 0;
    a->sp_x[a->sp_n] = clamp_int(cx, 0, CP_W - 1);
    a->sp_y[a->sp_n] = clamp_int(cy, 0, CP_H - 1);
    a->sp_n++;
    if (a->sp_n < need) {
        app_mark_full(a);              /* show the taps placed so far */
        return;
    }
    for (i = 0; i < need; i++) {
        xs[i] = a->sp_x[i];
        ys[i] = a->sp_y[i];
    }
    shape_bbox(a->shape, xs, ys, need, a->size, &x0, &y0, &x1, &y1);
    undo_push_rect(&a->undo, &a->cv, a->cv.active, x0 - 2, y0 - 2, x1 + 2, y1 + 2);

    /* the outline is rasterised into the coverage mask first, so the same
     * anti alias pass the pencil uses can soften it */
    memset(a->cov, 0, (size_t)CP_W * CP_H);
    tool_cov_sink(a->cov);
    shape_draw(a->shape, &a->cv, a->cv.active, a->vis, c->col, erase,
               xs, ys, need, a->size);
    tool_cov_sink(NULL);
    cov_flush(a, a->cv.active, c->col, erase, x0, y0, x1, y1);
    aa_apply(a, a->cv.active, c->col, erase, x0, y0, x1, y1);

    a->sp_n = 0;
    app_mark_box(a);                   /* the box shows the tap counter */
    app_invalidate_all(a);
}

/* ---------------------------------------------------------------- tools */

void app_tool_select(cp_app *a, int tool)
{
    int had_sel;

    if (tool < 0 || tool >= TOOL_COUNT)
        return;
    had_sel = a->sel_state != SEL_NONE;
    a->tool = tool;
    a->shape = SHAPE_NONE;             /* the row 1 tools leave shape mode */
    a->sp_n = 0;
    if (tool == TOOL_SELECT || !had_sel) {
        /* nothing on the canvas changes: only the tool strip is repainted */
        app_mark_rect(a, 0, VIEW_H, SCREEN_W, SCREEN_H);
        return;
    }
    /* Leaving the selection tool: the marquee goes away with it, and a block
     * that is still floating becomes a normal undo step instead of a pending
     * one.  This has to repaint the canvas - only marking the tool strip left
     * the marquee on screen until something else forced a full redraw. */
    if (a->sel_state == SEL_FLOAT)
        undo_commit(&a->undo, &a->cv);
    a->sel_state = SEL_NONE;
    a->sel_drag = 0;
    app_mark_full(a);
}

/* ------------------------------------------------------------- strokes */

/* ------------------------------------------------------- anti aliasing
 *
 * Selective anti aliasing in the pixel art sense: an AA pixel sits in the
 * corner of a staircase step, it is half transparent so it blends with the
 * colour underneath, flat edges and the inside of a filled block get nothing.
 *
 *   EDGE 1  one pixel per step, alternating down the line: right, left, right
 *   EDGE 2  one 50% pixel in every inner corner of every step
 *
 * The mask is the stroke coverage buffer: 1 = painted, 2 = AA pixel. */
#define AA_EDGE_COV 128         /* 50% */
#define AA_INK 96               /* coverage above this counts as painted */

static void aa_put(cp_app *a, int layer, uint16_t color, int erase,
                   int x, int y, int cov)
{
    uint8_t *m = a->cov;
    cp_layer *L;

    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    if (m[(size_t)y * CP_W + x] != 0)
        return;                     /* never overwrite the stroke itself */
    m[(size_t)y * CP_W + x] = 2;
    if (erase) {
        canvas_erase_cov(&a->cv, layer, x, y, cov);
        return;
    }
    L = &a->cv.l[layer];
    {
        size_t i = (size_t)y * CP_W + x;
        uint16_t oc;
        uint8_t oa;
        canvas_over(color, cov, L->col[i], L->a[i], &oc, &oa);
        L->col[i] = oc;
        L->a[i] = oa;
    }
}

static void aa_apply(cp_app *a, int layer, uint16_t color, int erase,
                     int x0, int y0, int x1, int y1)
{
    uint8_t *m = a->cov;
    int level = a->aa ? 2 : 0;
    int x, y;

    if (level <= 0)
        return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > CP_W) x1 = CP_W;
    if (y1 > CP_H) y1 = CP_H;

    /* mask: 1 where the stroke painted something */
    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * CP_W;
        for (x = x0; x < x1; x++)
            m[row + x] = (m[row + x] > AA_INK) ? 1 : 0;
    }

    for (y = y0 - 1; y <= y1; y++) {
        for (x = x0 - 1; x <= x1; x++) {
            int n, s, w, e;

            if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
                continue;
            if (m[(size_t)y * CP_W + x] != 0)
                continue;
#define AA_P(px, py) \
    (((px) < 0 || (px) >= CP_W || (py) < 0 || (py) >= CP_H) \
        ? 0 : m[(size_t)(py) * CP_W + (px)] == 1)
            n = AA_P(x, y - 1);
            s = AA_P(x, y + 1);
            w = AA_P(x - 1, y);
            e = AA_P(x + 1, y);
            if (!((n || s) && (w || e)))
                continue;                   /* not a step corner */
            if (n && s)
                continue;
            if (w && e)
                continue;
            if ((n && w && AA_P(x - 1, y - 1)) ||
                (n && e && AA_P(x + 1, y - 1)) ||
                (s && w && AA_P(x - 1, y + 1)) ||
                (s && e && AA_P(x + 1, y + 1)))
                continue;                   /* inside a filled block */
#undef AA_P

            aa_put(a, layer, color, erase, x, y, AA_EDGE_COV);
        }
    }
}
/* paint the coverage mask into the layer (used by the shape tool, whose
 * outline is rasterised into the mask first) */
static void cov_flush(cp_app *a, int layer, uint16_t color, int erase,
                      int x0, int y0, int x1, int y1)
{
    int x, y;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > CP_W) x1 = CP_W;
    if (y1 > CP_H) y1 = CP_H;
    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * CP_W;
        for (x = x0; x < x1; x++) {
            int c = a->cov[row + x];
            if (!c)
                continue;
            if (erase) {
                canvas_erase_cov(&a->cv, layer, x, y, c);
            } else {
                uint16_t oc;
                uint8_t oa;
                cp_layer *L = &a->cv.l[layer];
                canvas_over(color, c, L->col[row + x], L->a[row + x], &oc, &oa);
                L->col[row + x] = oc;
                L->a[row + x] = oa;
            }
        }
    }
}

static void stroke_put(cp_app *a, int cx, int cy)
{
    int s = a->size;
    int half = (s - 1) / 2;
    int step = a->flow * 255 / 100;
    int cap = a->opacity * 255 / 100;
    int erase = (a->tool == TOOL_ERASER) || cur_transparent(a);
    uint16_t color = cur_col(a)->col;
    int dx, dy;
    int layer = a->cv.active;
    cp_layer *L = &a->cv.l[layer];
    const cp_layer *P = a->undo.pre_valid ? &a->undo.pre : &a->cv.l[layer];

    if (s < 1)
        s = 1;
    for (dy = 0; dy < s; dy++) {
        int y = cy - half + dy;
        if (y < 0 || y >= CP_H)
            continue;
        for (dx = 0; dx < s; dx++) {
            int x = cx - half + dx;
            size_t i;
            int old, nw;

            if (x < 0 || x >= CP_W)
                continue;
            i = (size_t)y * CP_W + x;
            if (erase) {
                canvas_erase(&a->cv, layer, x, y);   /* paper on the sheet */
                a->cov[i] = 255;
                continue;
            }
            old = a->cov[i];
            nw = old + step;
            if (nw > cap)
                nw = cap;
            if (nw <= old)
                continue;
            a->cov[i] = (uint8_t)nw;
            if (nw >= 255 || P->a[i] == 0) {
                L->col[i] = color;
                L->a[i] = (uint8_t)nw;
            } else {
                uint16_t oc;
                uint8_t oa;
                canvas_over(color, nw, P->col[i], P->a[i], &oc, &oa);
                L->col[i] = oc;
                L->a[i] = oa;
            }
        }
    }
    undo_touch(&a->undo, cx - half, cy - half, cx + s - half, cy + s - half);
    app_mark_canvas(a, cx - half, cy - half, cx + s - half, cy + s - half);
}

/* Bresenham walk between two canvas points honouring the stroke spacing.
 *
 * The distance counter lives on the stroke, not on the call: a stroke is fed
 * to this in many short pieces (every sample of the smoothing curve), and a
 * per-call counter stamped the first pixel of *every* piece - which is why
 * raising SPACING changed nothing. */
static void stroke_seg(cp_app *a, int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1;
    int sy = dy < 0 ? -1 : 1;
    int err, e2;
    int step = a->spacing > 0 ? a->spacing : 1;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;

    for (;;) {
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
        if (++a->spacing_acc >= step) {
            stroke_put(a, x0, y0);
            a->spacing_acc = 0;
        }
    }
}

/* quadratic Bezier a -> b with control c, sampled into short segments */
static void stroke_quad(cp_app *a, int ax, int ay, int cx, int cy, int bx, int by)
{
    int dist = (abs(ax - bx) + abs(ay - by));
    int steps = dist < 2 ? 2 : dist;
    int i;
    int px = ax, py = ay;

    if (steps > 64)
        steps = 64;
    for (i = 1; i <= steps; i++) {
        int t = i * 256 / steps;
        int u = 256 - t;
        int x = (u * u * ax + 2 * u * t * cx + t * t * bx) >> 16;
        int y = (u * u * ay + 2 * u * t * cy + t * t * by) >> 16;
        stroke_seg(a, px, py, x, y);
        px = x;
        py = y;
    }
}

static void stroke_sample(cp_app *a, int x, int y)
{
    if (!a->have_mid) {
        int mx = (a->lb_x + x) / 2;
        int my = (a->lb_y + y) / 2;
        stroke_seg(a, a->lb_x, a->lb_y, mx, my);
        a->mid_x = mx;
        a->mid_y = my;
        a->have_mid = 1;
    } else {
        int mx = (a->lb_x + x) / 2;
        int my = (a->lb_y + y) / 2;
        stroke_quad(a, a->mid_x, a->mid_y, a->lb_x, a->lb_y, mx, my);
        a->mid_x = mx;
        a->mid_y = my;
    }
    a->lb_x = x;
    a->lb_y = y;
}

static void traj_push(cp_app *a, int x, int y)
{
    if (a->traj_n >= TRAJ_MAX) {
        /* keep the queue bounded, never lose a sample: paint the oldest now */
        cp_pt p = a->traj[0];
        memmove(&a->traj[0], &a->traj[1], (size_t)(TRAJ_MAX - 1) * sizeof(cp_pt));
        a->traj_n--;
        stroke_sample(a, p.x, p.y);
    }
    a->traj[a->traj_n].x = (int16_t)x;
    a->traj[a->traj_n].y = (int16_t)y;
    a->traj_n++;
}

int app_pending(const cp_app *a)
{
    return a->traj_n > 0 || a->stroke_ended;
}

void app_pump(cp_app *a, int budget)
{
    while (budget-- > 0 && a->traj_n > 0) {
        cp_pt p = a->traj[0];
        a->traj_n--;
        memmove(&a->traj[0], &a->traj[1], (size_t)a->traj_n * sizeof(cp_pt));
        stroke_sample(a, p.x, p.y);
    }
    if (a->traj_n == 0 && a->stroke_ended) {
        int before = a->undo.n;
        if (a->have_mid)
            stroke_seg(a, a->mid_x, a->mid_y, a->lb_x, a->lb_y);
        if (a->aa > 0) {
            /* soften the outline after the stroke is complete: the pass needs
             * the whole coverage mask, not one dab at a time */
            int x0 = a->undo.pre_x0, y0 = a->undo.pre_y0;
            int x1 = a->undo.pre_x1, y1 = a->undo.pre_y1;
            int layer = a->cv.active;
            uint16_t color = cur_col(a)->col;
            int erase = (a->tool == TOOL_ERASER) || cur_transparent(a);

            aa_apply(a, layer, color, erase, x0, y0, x1, y1);
            undo_touch(&a->undo, x0 - 2, y0 - 2, x1 + 2, y1 + 2);
            app_mark_canvas(a, x0 - 2, y0 - 2, x1 + 2, y1 + 2);
        }
        undo_commit(&a->undo, &a->cv);
        a->stroke_ended = 0;
        a->drawing = 0;
        a->have_mid = 0;
        if (a->undo.n != before)      /* the counters in the box moved */
            app_mark_box(a);
    }
}

/* A hidden layer is never written to: the stroke is simply ignored. */
static int stroke_begin(cp_app *a, int cx, int cy)
{
    if (!a->vis[a->cv.active])
        return 0;
    undo_begin(&a->undo, &a->cv);
    memset(a->cov, 0, (size_t)CP_W * CP_H);
    a->traj_n = 0;
    a->stroke_ended = 0;
    a->drawing = 1;
    a->have_mid = 0;
    a->spacing_acc = 0;             /* spacing counts from the start of a stroke */
    a->lb_x = cx;
    a->lb_y = cy;
    stroke_put(a, cx, cy);
    return 1;
}

/* ------------------------------------------------------------ selection */

static void sel_reset(cp_app *a)
{
    if (a->sel_state == SEL_FLOAT) {
        app_mark_full(a);
    }
    a->sel_state = SEL_NONE;
    a->sel_drag = 0;
    app_mark_full(a);
}

static void sel_norm(cp_app *a, int x0, int y0, int x1, int y1)
{
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
    x0 = clamp_int(x0, 0, CP_W - 1);
    y0 = clamp_int(y0, 0, CP_H - 1);
    x1 = clamp_int(x1, 0, CP_W - 1);
    y1 = clamp_int(y1, 0, CP_H - 1);
    a->sel_x0 = x0;
    a->sel_y0 = y0;
    a->sel_x1 = x1 + 1;
    a->sel_y1 = y1 + 1;
}

static void sel_rect(cp_app *a, int *x0, int *y0, int *x1, int *y1)
{
    if (a->sel_state == SEL_FLOAT) {
        *x0 = a->clip_ox;
        *y0 = a->clip_oy;
        *x1 = a->clip_ox + a->clip_w;
        *y1 = a->clip_oy + a->clip_h;
    } else {
        *x0 = a->sel_x0;
        *y0 = a->sel_y0;
        *x1 = a->sel_x1;
        *y1 = a->sel_y1;
    }
}

static void sel_copy(cp_app *a)
{
    int x0, y0, x1, y1;
    sel_rect(a, &x0, &y0, &x1, &y1);
    if (x1 <= x0 || y1 <= y0)
        return;
    a->clip_w = x1 - x0;
    a->clip_h = y1 - y0;
    canvas_read_rect(&a->cv, a->cv.active, x0, y0, a->clip_w, a->clip_h,
                     a->clip_col, a->clip_a);
    a->clip_valid = 1;
    a->clip_ox = x0;
    a->clip_oy = y0;
    app_mark_full(a);
}

static void sel_clear(cp_app *a)
{
    int x0, y0, x1, y1;
    sel_rect(a, &x0, &y0, &x1, &y1);
    if (x1 <= x0 || y1 <= y0)
        return;
    undo_push_rect(&a->undo, &a->cv, a->cv.active, x0, y0, x1, y1);
    canvas_clear_rect(&a->cv, a->cv.active, x0, y0, x1, y1);
    if (a->sel_state == SEL_FLOAT)
        a->sel_state = SEL_NONE;
    app_invalidate_all(a);
}

static void sel_paste(cp_app *a)
{
    int x, y;

    if (!a->clip_valid || a->clip_w <= 0 || a->clip_h <= 0)
        return;
    if (a->sel_state == SEL_FLOAT) {          /* settle whatever is floating */
        undo_commit(&a->undo, &a->cv);
        a->sel_state = SEL_NONE;
    }
    x = a->clip_ox + 8;                      /* land it visibly offset */
    y = a->clip_oy + 8;
    if (x + a->clip_w > CP_W) x = CP_W - a->clip_w;
    if (y + a->clip_h > CP_H) y = CP_H - a->clip_h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    undo_begin(&a->undo, &a->cv);
    canvas_read_rect(&a->cv, a->cv.active, x, y, a->clip_w, a->clip_h,
                     a->grab_col, a->grab_a);
    canvas_write_rect(&a->cv, a->cv.active, x, y, a->clip_w, a->clip_h,
                      a->clip_col, a->clip_a);
    undo_touch(&a->undo, x, y, x + a->clip_w, y + a->clip_h);

    a->clip_ox = x;
    a->clip_oy = y;
    a->sel_x0 = x;
    a->sel_y0 = y;
    a->sel_x1 = x + a->clip_w;
    a->sel_y1 = y + a->clip_h;
    a->sel_state = SEL_FLOAT;                /* the marquee follows the copy */
    a->sel_drag = 0;
    app_invalidate_all(a);
}

static void sel_lift(cp_app *a, int px, int py)
{
    int x0, y0, x1, y1;

    sel_rect(a, &x0, &y0, &x1, &y1);
    if (x1 <= x0 || y1 <= y0)
        return;

    undo_begin(&a->undo, &a->cv);
    a->clip_w = x1 - x0;
    a->clip_h = y1 - y0;
    canvas_read_rect(&a->cv, a->cv.active, x0, y0, a->clip_w, a->clip_h,
                     a->clip_col, a->clip_a);
    canvas_clear_rect(&a->cv, a->cv.active, x0, y0, x1, y1);
    undo_touch(&a->undo, x0, y0, x1, y1);
    a->clip_valid = 1;

    a->clip_ox = x0;
    a->clip_oy = y0;
    /* the source area is transparent now: that is the background to restore */
    canvas_read_rect(&a->cv, a->cv.active, a->clip_ox, a->clip_oy,
                     a->clip_w, a->clip_h, a->grab_col, a->grab_a);
    canvas_write_rect(&a->cv, a->cv.active, a->clip_ox, a->clip_oy,
                      a->clip_w, a->clip_h, a->clip_col, a->clip_a);
    undo_touch(&a->undo, a->clip_ox, a->clip_oy,
               a->clip_ox + a->clip_w, a->clip_oy + a->clip_h);

    a->sel_state = SEL_FLOAT;
    a->sel_grab_x = px;
    a->sel_grab_y = py;
    app_invalidate_all(a);
}

static void sel_move_to(cp_app *a, int nx, int ny)
{
    if (a->sel_state != SEL_FLOAT)
        return;
    if (nx == a->clip_ox && ny == a->clip_oy)
        return;
    /* put the background back, then drop the block at the new spot */
    canvas_write_rect(&a->cv, a->cv.active, a->clip_ox, a->clip_oy,
                      a->clip_w, a->clip_h, a->grab_col, a->grab_a);
    canvas_read_rect(&a->cv, a->cv.active, nx, ny,
                     a->clip_w, a->clip_h, a->grab_col, a->grab_a);
    canvas_write_rect(&a->cv, a->cv.active, nx, ny,
                      a->clip_w, a->clip_h, a->clip_col, a->clip_a);
    a->clip_ox = nx;
    a->clip_oy = ny;
    undo_touch(&a->undo, nx, ny, nx + a->clip_w, ny + a->clip_h);
    app_invalidate_all(a);
}

void app_sel_bar(cp_app *a, int action)
{
    switch (action) {
    case SB_MOVE:
        if (a->sel_state != SEL_FLOAT)
            sel_lift(a, a->sel_x0, a->sel_y0);
        break;
    case SB_COPY:  sel_copy(a); break;
    case SB_CUT:
        sel_copy(a);
        sel_clear(a);
        break;
    case SB_DEL:   sel_clear(a); break;
    case SB_PASTE: sel_paste(a); break;
    case SB_DONE:
        if (a->sel_state == SEL_FLOAT) {
            undo_commit(&a->undo, &a->cv);
            a->sel_state = SEL_READY;
        }
        sel_reset(a);
        break;
    default:
        break;
    }
}

/* -------------------------------------------------------------- layers */

static void layer_clear(cp_app *a)
{
    undo_push_rect(&a->undo, &a->cv, a->cv.active, 0, 0, CP_W, CP_H);
    canvas_blank(&a->cv, a->cv.active);
    app_invalidate_all(a);
}

/* the visibility of both layers packed into one int (see cp_undo_step.vis) */
static int vis_mask(const cp_app *a)
{
    int i, m = 0;

    for (i = 0; i < CP_LAYERS; i++)
        if (a->vis[i])
            m |= 1 << i;
    return m;
}

/* MERGE: press the top layer onto the bottom one, exactly what the screen
 * shows, and record it as ONE undoable step.
 *
 * Two details matter for a sane history:
 *  - the step is all or nothing (see undo_push_layers): a half recorded merge
 *    would bring the layers back in the wrong order;
 *  - an empty top layer merges nothing, so it must not burn an undo step.
 *    That was the "undo looks like it skipped the merge" bug: the merge was
 *    in the history but undoing it changed nothing, so the picture seemed to
 *    reorder itself one step late. */
static void layer_merge(cp_app *a)
{
    cp_layer *bot = &a->cv.l[0];
    const cp_layer *top = &a->cv.l[CP_LAYERS - 1];
    int x0, y0, x1, y1, x, y, n = CP_LAYERS - 1;
    int w;
    /* one row at a time, in static storage: the device stack is small */
    static uint16_t cbuf[CP_W];
    static uint8_t abuf[CP_W];

    if (CP_LAYERS < 2)
        return;
    if (!undo_layer_bbox(&a->cv, n, &x0, &y0, &x1, &y1))
        return;                                  /* nothing to merge */
    if (undo_push_layers(&a->undo, &a->cv, x0, y0, x1, y1, vis_mask(a)) != 0)
        return;                                  /* out of memory: leave it alone */

    w = x1 - x0;
    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * CP_W + x0;
        const uint16_t *tc = top->col + row;
        const uint8_t *ta = top->a + row;
        const uint16_t *bc = bot->col + row;
        const uint8_t *ba = bot->a + row;
        for (x = 0; x < w; x++) {
            uint16_t cc;
            uint8_t aa;
            if (ta[x] == 0) {                /* transparent: keep the bottom */
                cbuf[x] = bc[x];
                abuf[x] = ba[x];
                continue;
            }
            canvas_over(tc[x], ta[x], bc[x], ba[x], &cc, &aa);
            cbuf[x] = cc;
            abuf[x] = aa;
        }
        canvas_write_rect(&a->cv, 0, x0, y, w, 1, cbuf, abuf);
    }
    canvas_clear_rect(&a->cv, n, x0, y0, x1, y1);  /* the top layer is now empty */
    a->cv.active = 0;
    a->vis[n] = 1;                                 /* ready to be drawn on again */
    app_invalidate_all(a);
}

/* SWITCH (the menu button): exchange what the two layers hold.
 *
 * The bottom layer is the opaque sheet, the top one is the overlay, so a raw
 * buffer exchange would drop the sheet on top of the drawing and the screen
 * would go white.  Exchange the *content* instead: the sheet stays at the
 * bottom, the old top drawing is flattened onto it, and the old bottom
 * drawing moves up into the overlay.  The picture only changes where the two
 * drawings overlap (the one that was underneath is now on top), which is
 * exactly what swapping two layers looks like. */
static void layer_swap(cp_app *a)
{
    cp_layer *bot = &a->cv.l[0];
    cp_layer *top = &a->cv.l[1];
    int x0, y0, x1, y1, ax0, ay0, ax1, ay1, x, y, w;
    static uint16_t bc[CP_W], tc[CP_W];
    static uint8_t ba[CP_W], ta[CP_W];

    if (CP_LAYERS < 2)
        return;
    /* only what either layer actually holds has to be exchanged */
    if (!undo_layer_bbox(&a->cv, 1, &x0, &y0, &x1, &y1)) {
        x0 = CP_W; y0 = CP_H; x1 = 0; y1 = 0;
    }
    if (undo_layer_ink_bbox(&a->cv, 0, &ax0, &ay0, &ax1, &ay1)) {
        if (x1 <= x0) {
            x0 = ax0; y0 = ay0; x1 = ax1; y1 = ay1;
        } else {
            if (ax0 < x0) x0 = ax0;
            if (ay0 < y0) y0 = ay0;
            if (ax1 > x1) x1 = ax1;
            if (ay1 > y1) y1 = ay1;
        }
    }
    if (x0 >= x1 || y0 >= y1)
        return;                                  /* nothing on either layer */
    if (undo_push_layers(&a->undo, &a->cv, x0, y0, x1, y1, vis_mask(a)) != 0)
        return;

    w = x1 - x0;
    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * CP_W + x0;
        for (x = 0; x < w; x++) {
            size_t i = row + x;
            uint16_t pc = bot->col[i];       /* what the sheet held */
            uint8_t pa = bot->a[i];
            uint16_t tc2 = top->col[i];      /* what the overlay held */
            uint8_t ta2 = top->a[i];

            /* new sheet: the old overlay flattened onto the paper */
            if (ta2 == 0) {
                bc[x] = BG_COLOR;
                ba[x] = ALPHA_OPAQUE;
            } else {
                uint16_t oc;
                uint8_t oa;
                canvas_over(tc2, ta2, BG_COLOR, ALPHA_OPAQUE, &oc, &oa);
                bc[x] = oc;
                ba[x] = oa;
            }
            /* new overlay: the old sheet's drawing, paper filtered out */
            if (pa == ALPHA_OPAQUE && pc == BG_COLOR) {
                tc[x] = 0;
                ta[x] = 0;
            } else {
                tc[x] = pc;
                ta[x] = pa;
            }
        }
        canvas_write_rect(&a->cv, 0, x0, y, w, 1, bc, ba);
        canvas_write_rect(&a->cv, 1, x0, y, w, 1, tc, ta);
    }
    app_invalidate_all(a);
}

/* the layer the next stroke lands on */
static void layer_select(cp_app *a, int layer)
{
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (a->cv.active == layer)
        return;
    a->cv.active = layer;
    app_mark_full(a);
}

/* X: show or hide the active layer.  Nothing else changes - a hidden layer is
 * simply never written to (see stroke_begin / the fill tool). */
static void layer_hide(cp_app *a)
{
    a->vis[a->cv.active] = !a->vis[a->cv.active];
    app_invalidate_all(a);
}

static void menu_action(cp_app *a, int act)
{
    switch (act) {
    case MI_SWAP:
        a->box_side = !a->box_side;
        app_mark_full(a);
        break;
    case MI_CLOSE:
        a->screen = SCREEN_MAIN;
        app_mark_full(a);
        break;
    case MI_L1:
    case MI_L2:
        layer_select(a, (act == MI_L2) ? 1 : 0);
        break;
    case MI_EYE1:
    case MI_EYE2: {
        int l = (act == MI_EYE2) ? 1 : 0;
        a->vis[l] = !a->vis[l];
        app_invalidate_all(a);
        break;
    }
    case MI_CLEAR:  layer_clear(a); break;
    case MI_MERGE:  layer_merge(a); break;
    case MI_SWITCH: layer_swap(a); break;   /* exchange the two layers' content */
    case MI_EXIT:
        a->quit = 1;
        break;
    default:
        break;
    }
}

void app_menu_action(cp_app *a, int act)
{
    menu_action(a, act);
}

void app_sel_move_to(cp_app *a, int nx, int ny)
{
    sel_move_to(a, nx, ny);
}

/* ----------------------------------------------------------------- keys */

/* A missed key release must not leave the one-press-one-step lock armed
 * forever: pressing any other key proves the old press is over. */
static void undo_key_unlock(cp_app *a, int key)
{
    if (a->undo_key >= 0 && a->undo_key != key)
        a->undo_key = -1;
}

void app_repeat(cp_app *a, int key)
{
    if (a->screen != SCREEN_MAIN)
        return;
    switch (key) {
    case K_LEFT:  a->pan_x -= 8; clamp_pan(a); a->maps_dirty = 1; app_mark_full(a); break;
    case K_RIGHT: a->pan_x += 8; clamp_pan(a); a->maps_dirty = 1; app_mark_full(a); break;
    case K_UP:    a->pan_y -= 8; clamp_pan(a); a->maps_dirty = 1; app_mark_full(a); break;
    case K_DOWN:  a->pan_y += 8; clamp_pan(a); a->maps_dirty = 1; app_mark_full(a); break;
    case K_ADD:   brush_set(a, BR_SIZE, a->size + 1); app_mark_full(a); break;
    case K_SUB:   brush_set(a, BR_SIZE, a->size - 1); app_mark_full(a); break;
    default: break;
    }
}

static int key_repeatable(int key)
{
    return key == K_LEFT || key == K_RIGHT || key == K_UP || key == K_DOWN ||
           key == K_ADD || key == K_SUB;
}

static void main_key(cp_app *a, int key)
{
    switch (key) {
    case K_1: app_tool_select(a, TOOL_PENCIL); return;
    case K_2: app_tool_select(a, TOOL_ERASER); return;
    case K_3: app_tool_select(a, TOOL_FILL);   return;
    case K_4: app_tool_select(a, TOOL_PICK);   return;
    case K_5: app_tool_select(a, TOOL_SELECT); return;
    case K_6: app_tool_select(a, TOOL_PAN);    return;

    case K_ADD: brush_set(a, BR_SIZE, a->size + 1); break;
    case K_SUB: brush_set(a, BR_SIZE, a->size - 1); break;

    case K_EXE:
    case K_BACK:
        /* finishing the pen comes first: EXE would otherwise just zoom */
        if (a->shape == SHAPE_BEZIER) {
            if (!app_shape_bezier_finish(a))
                return;
            a->shape = SHAPE_NONE;
            app_mark_full(a);
            return;
        }
        set_zoom_index(a, zoom_index(a) + 1);
        break;

    case K_LEFT:  a->pan_x -= 8; clamp_pan(a); a->maps_dirty = 1; break;
    case K_RIGHT: a->pan_x += 8; clamp_pan(a); a->maps_dirty = 1; break;
    case K_UP:    a->pan_y -= 8; clamp_pan(a); a->maps_dirty = 1; break;
    case K_DOWN:  a->pan_y += 8; clamp_pan(a); a->maps_dirty = 1; break;

    case K_Z:
        undo_key_unlock(a, K_Z);
        /* one press, one step: a repeat event from the same held key is not
         * a second undo.  A stroke in flight is finished first. */
        if (a->undo_key == K_Z || a->drawing || app_pending(a))
            return;
        a->undo_key = K_Z;
        if (undo_pop(&a->undo, &a->cv, a->vis)) {
            app_invalidate_all(a);
        }
        break;
    case K_CARET:
    case K_REDO:
        undo_key_unlock(a, key);
        if (a->undo_key == key || a->drawing || app_pending(a))
            return;
        a->undo_key = key;
        if (redo_pop(&a->undo, &a->cv, a->vis)) {
            app_invalidate_all(a);
        }
        break;
    case K_EQUALS: layer_select(a, 1 - a->cv.active); return;
    case K_X:      layer_hide(a); return;

    case K_7: app_file_open(a, FILE_SAVE); return;
    case K_8: app_file_open(a, FILE_LOAD); return;
    case K_9: app_file_open(a, FILE_BMP); return;

    case K_0:
    case K_CLEAR:                  /* the power switch lives in the menu */
        app_menu_open(a);
        return;
    default:
        return;
    }
    app_mark_full(a);
}

/* --------------------------------------------------------------- touches */

static void touch_main(cp_app *a, int sx, int sy, int phase)
{
    int cx, cy;

    if (sy >= VIEW_H) {
        if (phase != KEYDIR_DOWN)
            return;
        {
            int btn = ui_bar_button(sx, sy);
            int slot = ui_bar_swatch(sx, sy);
            if (slot >= 0) {
                palette_select(&a->pal, slot);
                app_mark_rect(a, 0, VIEW_H, SCREEN_W, SCREEN_H);
                return;
            }
            if (ui_bar_shape(sx, sy)) {     /* the last cell: shape picker */
                app_shape_open(a);
                return;
            }
            if (btn < 0)
                return;
            switch (btn) {
            case BTN_PEN:   app_tool_select(a, TOOL_PENCIL); return;
            case BTN_ERASE: app_tool_select(a, TOOL_ERASER); return;
            case BTN_FILL:  app_tool_select(a, TOOL_FILL);   return;
            case BTN_PICK:  app_tool_select(a, TOOL_PICK);   return;
            case BTN_SEL:   app_tool_select(a, TOOL_SELECT); return;
            case BTN_PAN:   app_tool_select(a, TOOL_PAN);    return;
            case BTN_BRUSH: app_brush_open(a); return;
            case BTN_COLOR: app_color_open(a); return;
            default: return;
            }
        }
    }

    if (phase == KEYDIR_DOWN) {
        if (ui_box_hit(a, sx, sy)) {
            app_menu_open(a);
            return;
        }
        if (a->sel_state != SEL_NONE) {
            int sact = ui_sel_hit(sx, sy);
            if (sact != SB_NONE) {
                app_sel_bar(a, sact);
                return;
            }
        }
        if (a->shape != SHAPE_NONE) {
            int bact = ui_sbar_hit(sx, sy);
            if (bact >= 0) {
                app_shape_bar(a, bact);
                return;
            }
        }
    }

    ui_screen_to_canvas(a, sx, sy, &cx, &cy);

    /* the shape tool takes over the canvas: every tap is a vertex */
    if (a->shape != SHAPE_NONE) {
        if (a->shape == SHAPE_BEZIER)
            bezier_event(a, cx, cy, phase);
        else if (phase == KEYDIR_DOWN)
            shape_tap(a, cx, cy);
        return;
    }

    if (a->tool == TOOL_PAN) {
        if (phase == KEYDIR_DOWN) {
            a->sel_drag = 1;
            a->sel_grab_x = sx;
            a->sel_grab_y = sy;
            a->pan_gx = sx;
            a->pan_gy = sy;
        } else if (a->sel_drag) {
            a->pan_x -= sx - a->pan_gx;
            a->pan_y -= sy - a->pan_gy;
            a->pan_gx = sx;
            a->pan_gy = sy;
            clamp_pan(a);
            a->maps_dirty = 1;
            if (phase == KEYDIR_UP)
                a->sel_drag = 0;
            app_mark_full(a);
        }
        return;
    }

    if (a->tool == TOOL_SELECT) {
        if (phase == KEYDIR_DOWN) {
            if ((a->sel_state == SEL_READY || a->sel_state == SEL_FLOAT) &&
                cx >= a->sel_x0 && cx < a->sel_x1 &&
                cy >= a->sel_y0 && cy < a->sel_y1) {
                if (a->sel_state != SEL_FLOAT)
                    sel_lift(a, cx, cy);
                a->sel_drag = 2;
                a->sel_grab_x = cx;
                a->sel_grab_y = cy;
            } else {
                a->sel_state = SEL_BAND;
                a->sel_drag = 1;
                a->sel_x0 = clamp_int(cx, 0, CP_W - 1);
                a->sel_y0 = clamp_int(cy, 0, CP_H - 1);
                a->sel_x1 = a->sel_x0 + 1;
                a->sel_y1 = a->sel_y0 + 1;
                a->sel_grab_x = cx;
                a->sel_grab_y = cy;
                app_mark_full(a);
            }
            return;
        }
        if (phase == KEYDIR_HELD) {
            if (a->sel_drag == 1) {
                sel_norm(a, a->sel_grab_x, a->sel_grab_y, cx, cy);
                app_mark_full(a);
            } else if (a->sel_drag == 2) {
                int nx = a->clip_ox + (cx - a->sel_grab_x);
                int ny = a->clip_oy + (cy - a->sel_grab_y);
                a->sel_grab_x = cx;
                a->sel_grab_y = cy;
                nx = clamp_int(nx, -a->clip_w + 1, CP_W - 1);
                ny = clamp_int(ny, -a->clip_h + 1, CP_H - 1);
                sel_move_to(a, nx, ny);
            }
            return;
        }
        if (phase == KEYDIR_UP) {
            if (a->sel_drag == 1) {
                sel_norm(a, a->sel_grab_x, a->sel_grab_y, cx, cy);
                a->sel_state = SEL_READY;
                a->sel_drag = 0;
            } else if (a->sel_drag == 2) {
                a->sel_drag = 0;
                /* keep the marquee on the dropped block */
                a->sel_x0 = a->clip_ox;
                a->sel_y0 = a->clip_oy;
                a->sel_x1 = a->clip_ox + a->clip_w;
                a->sel_y1 = a->clip_oy + a->clip_h;
            }
            app_mark_full(a);
            return;
        }
        return;
    }

    if (cx < 0 || cx >= CP_W || cy < 0 || cy >= CP_H) {
        if (a->tool == TOOL_PICK || a->tool == TOOL_FILL ||
            phase == KEYDIR_DOWN || phase == KEYDIR_UP)
            return;
        cx = clamp_int(cx, 0, CP_W - 1);
        cy = clamp_int(cy, 0, CP_H - 1);
    }

    if (a->tool == TOOL_PICK) {
        if (phase == KEYDIR_DOWN) {
            int l;
            for (l = CP_LAYERS - 1; l >= 0; l--) {
                if (!a->vis[l])
                    continue;
                if (canvas_alpha_at(&a->cv, l, cx, cy) > 0) {
                    uint16_t c = canvas_get(&a->cv, l, cx, cy);
                    int slot = palette_find(&a->pal, c, ALPHA_OPAQUE);

                    /* a colour that is already in the bar is just selected:
                     * picking it must not overwrite the slot being edited */
                    if (slot >= 0)
                        palette_select(&a->pal, slot);
                    else
                        palette_store(&a->pal, c, ALPHA_OPAQUE);
                    app_mark_full(a);
                    return;
                }
            }
            {
                int slot = palette_find(&a->pal, 0, 0);   /* transparent */
                if (slot >= 0) {
                    palette_select(&a->pal, slot);
                    app_mark_full(a);
                    return;
                }
            }
        }
        return;
    }

    if (a->tool == TOOL_FILL) {
        if (phase == KEYDIR_DOWN) {
            const cp_color *c = cur_col(a);
            int al = c->a ? ALPHA_OPAQUE : 0;
            cp_layer *L;
            size_t i;
            if (!a->vis[a->cv.active])
                return;
            L = &a->cv.l[a->cv.active];
            i = (size_t)cy * CP_W + cx;
            if (L->a[i] == al && (al == 0 || L->col[i] == c->col)) {
     /* nothing to do */
                return;
            }
            undo_push_rect(&a->undo, &a->cv, a->cv.active, 0, 0, CP_W, CP_H);
            tool_fill(&a->cv, a->cv.active, c->col, al, cx, cy);
            app_invalidate_all(a);
        }
        return;
    }

    if (phase == KEYDIR_DOWN) {
        if (!stroke_begin(a, cx, cy))
            return;
        traj_push(a, cx, cy);
    } else if (a->drawing && (phase == KEYDIR_HELD || phase == KEYDIR_UP)) {
        traj_push(a, cx, cy);
        if (phase == KEYDIR_UP)
            a->stroke_ended = 1;
    }
    if (phase == KEYDIR_UP)
        a->drawing = 0;
}

static void menu_screen_event(cp_app *a, const cp_event *ev)
{
    if (ev->type == EV_KEY) {
        if (ev->dir != KEYDIR_DOWN)
            return;
        switch (ev->key) {
        case K_EXE:
        case K_BACK:
        case K_CLEAR:
        case K_0:
            a->screen = SCREEN_MAIN;
            app_mark_full(a);
            return;
        default:
            return;
        }
    }
    if (ev->dir == KEYDIR_DOWN) {
        int act = ui_menu_hit(a, ev->x, ev->y);
        if (act != MI_NONE)
            menu_action(a, act);
    }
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

    if (a->screen == SCREEN_MENU) {
        menu_screen_event(a, ev);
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
    if (a->screen == SCREEN_SHAPE) {
        shape_screen_event(a, ev);
        return;
    }

    if (ev->type == EV_KEY) {
        if (ev->dir == KEYDIR_DOWN) {
            /* A key that is already down must not fire twice: a held or
             * bouncing z would undo two or three steps at once, which looks
             * exactly like the app undoing on its own.  The latch is released
             * by the key-up event, and - on platforms that can answer it - by
             * Input_IsAnyKeyDown() going false, in case the firmware never
             * sends the release. */
            if (a->undo_key >= 0 && plat_key_down_known() && !plat_any_key_down())
                a->undo_key = -1;
            main_key(a, ev->key);
            if (key_repeatable(ev->key)) {
                a->rep_key = ev->key;
                a->rep_ticks = 0;
            }
        } else if (ev->dir == KEYDIR_UP) {
            if (a->rep_key == ev->key)
                a->rep_key = -1;
            if (a->undo_key == ev->key)
                a->undo_key = -1;
        }
        return;
    }
    if (ev->type != EV_TOUCH)
        return;

    /* touching the canvas proves the key press is over, even if the firmware
     * never delivered its release: otherwise the undo latch stays armed and
     * the next z does nothing */
    if (ev->dir == KEYDIR_DOWN)
        a->undo_key = -1;

    if (ev->dir == KEYDIR_DOWN) {
        a->rep_key = -1;
        touch_main(a, ev->x, ev->y, KEYDIR_DOWN);
        return;
    }
    if (ev->dir == KEYDIR_HELD)
        touch_main(a, ev->x, ev->y, KEYDIR_HELD);
    else if (ev->dir == KEYDIR_UP)
        touch_main(a, ev->x, ev->y, KEYDIR_UP);
}

/* -------------------------------------------------------------- render */

void app_render_only(cp_app *a)
{
    if (a->comp_dirty) {
        canvas_composite_rect(&a->cv, a->vis, a->cache, a->cx0, a->cy0, a->cx1, a->cy1);
        a->comp_dirty = 0;
    }
    if (a->maps_dirty)
        update_maps(a);
    ui_render(a);
}

static void rect_union(int *x0, int *y0, int *x1, int *y1,
                       int bx0, int by0, int bx1, int by1)
{
    if (*x1 <= bx0 || *x0 >= bx1 || *y1 <= by0 || *y0 >= by1)
        return;
    if (bx0 < *x0) *x0 = bx0;
    if (by0 < *y0) *y0 = by0;
    if (bx1 > *x1) *x1 = bx1;
    if (by1 > *y1) *y1 = by1;
}

/* The MENU box and the button bar are always drawn as a whole: grow the
 * damage rectangle so the pushed window covers them. */
static void expand_rect(cp_app *a, int *x0, int *y0, int *x1, int *y1)
{
    {
        int bx0, by0, bx1, by1;
        ui_box_rect(a, &bx0, &by0, &bx1, &by1);
        rect_union(x0, y0, x1, y1, bx0, by0, bx1, by1);
    }
    if (*y1 > VIEW_H) {          /* the toolbar is redrawn as one strip */
        *x0 = 0;
        *x1 = SCREEN_W;
        if (*y0 > VIEW_H)
            *y0 = VIEW_H;
        *y1 = SCREEN_H;
    }
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > SCREEN_W) *x1 = SCREEN_W;
    if (*y1 > SCREEN_H) *y1 = SCREEN_H;
}

void app_render(cp_app *a)
{
    if (a->comp_dirty) {
        canvas_composite_rect(&a->cv, a->vis, a->cache, a->cx0, a->cy0, a->cx1, a->cy1);
        a->comp_dirty = 0;
    }
    if (a->maps_dirty)
        update_maps(a);

    /* nothing precise was marked: redraw everything (the safe fallback) */
    if (a->full_dirty || (!a->rect_valid && !a->box_dirty)) {
        ui_render(a);
        plat_present();
        a->box_dirty = 0;
    } else {
        /* the counters live in their own small rectangle: push it first, so
         * the last push of the frame is still the one the stroke asked for */
        if (a->box_dirty) {
            int bx0, by0, bx1, by1;
            ui_box_rect(a, &bx0, &by0, &bx1, &by1);
            ui_render_rect(a, bx0, by0, bx1, by1);
            plat_present_rect(bx0, by0, bx1, by1);
            a->box_dirty = 0;
        }
        if (a->rect_valid) {
            int x0 = a->rx0, y0 = a->ry0, x1 = a->rx1, y1 = a->ry1;
            expand_rect(a, &x0, &y0, &x1, &y1);
            ui_render_rect(a, x0, y0, x1, y1);
            plat_present_rect(x0, y0, x1, y1);
        }
    }
    a->dirty = 0;
    a->full_dirty = 0;
    a->rect_valid = 0;
}
