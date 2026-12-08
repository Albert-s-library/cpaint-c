/* app.h - application state and entry points */
#pragma once

#include "cp.h"
#include "core.h"
#include "plat.h"

enum { SCREEN_MAIN = 0, SCREEN_COLOR, SCREEN_BRUSH, SCREEN_FILE };
enum { FILE_SAVE = 0, FILE_LOAD, FILE_BMP };

enum {
    BR_SIZE = 0,
    BR_SPACING,
    BR_OPACITY,
    BR_FLOW,
    BR_COUNT
};

typedef struct {
    int mode;        /* 0 = HSV bars, 1 = RGB 0..31 bars */
    int h, s, v;     /* 0..255 */
    int r, g, b;     /* 0..31 */
} cp_cedit;

typedef struct {
    cp_canvas cv;
    cp_undo undo;
    cp_palette pal;

    int screen;

    int tool;
    int zoom;              /* 2, 3, 4, 6, 8 */
    int pan_x, pan_y;

    int vis[CP_LAYERS];

    /* brush settings, see the BRUSH screen */
    int size;              /* 1..16 px */
    int spacing;           /* 1..16 px */
    int opacity;           /* 0..100 % */
    int flow;              /* 0..100 % */

    /* colour screen state */
    cp_cedit ce;
    int ce_drag;           /* 0 none, CH_HUE / CH_SAT / CH_VAL */

    /* brush screen state */
    int br_sel;
    int br_drag;           /* slider index or -1 */

    /* file dialog */
    int file_mode;         /* FILE_* */
    int file_fresh;        /* first typed character replaces the default name */
    char fname[24];

    int dirty;
    int full_dirty;        /* whole screen needs a redraw */
    int rect_valid;        /* otherwise only this viewport rect changed */
    int rx0, ry0, rx1, ry1;
    int quit;
    int help;
    int toast_on;          /* modal "saved" confirmation */
    char toast[40];

    int drawing;
    int last_cx, last_cy;
    int last_sx, last_sy;
    int stroke_step;       /* spacing accumulator */
    uint8_t *cov;          /* per-pixel coverage of the current stroke */

    char status[64];
} cp_app;

int  app_init(cp_app *a);
void app_dispose(cp_app *a);
void app_event(cp_app *a, const cp_event *ev);
void app_render(cp_app *a);        /* draw + present */
void app_render_only(cp_app *a);   /* draw into framebuffer, no present */

void app_mark_full(cp_app *a);
void app_mark_rect(cp_app *a, int x0, int y0, int x1, int y1);
void app_mark_canvas(cp_app *a, int cx0, int cy0, int cx1, int cy1);
void app_toast(cp_app *a, const char *msg);

void app_color_open(cp_app *a);
void app_color_apply(cp_app *a);
void app_brush_open(cp_app *a);
void app_file_open(cp_app *a, int mode);
void app_file_apply(cp_app *a);

int  app_save_config(cp_app *a);
int  app_load_config(cp_app *a);
int  app_save_project(cp_app *a, const char *name);
int  app_load_project(cp_app *a, const char *name);
int  app_export_bmp(cp_app *a, const char *name);
