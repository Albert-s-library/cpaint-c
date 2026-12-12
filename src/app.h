/* app.h - application state and entry points */
#pragma once

#include "cp.h"
#include "core.h"
#include "plat.h"
#include "shape.h"

enum { SCREEN_MAIN = 0, SCREEN_MENU, SCREEN_COLOR, SCREEN_BRUSH, SCREEN_FILE,
       SCREEN_SHAPE };
enum { FILE_SAVE = 0, FILE_LOAD, FILE_BMP };

enum { BR_SIZE = 0, BR_SPACING, BR_OPACITY, BR_FLOW, BR_EDGE, BR_COUNT };

/* selection states */
enum { SEL_NONE = 0, SEL_BAND, SEL_READY, SEL_FLOAT };

#define TRAJ_MAX 48
#define TOAST_TICKS 30          /* ~1.2 s of idle before a toast hides itself */

typedef struct {
    int16_t x, y;
} cp_pt;

typedef struct {
    int mode;        /* 0 = HSV bars, 1 = RGB 0..31 bars */
    int h, s, v;     /* 0..255 */
    int r, g, b;     /* 0..31  */
    int a;           /* 255 opaque, 0 = the transparent colour */
} cp_cedit;

typedef struct {
    cp_canvas cv;
    cp_undo undo;
    cp_palette pal;

    uint16_t *cache;        /* CP_W*CP_H composite cache             */
    uint8_t  *cov;          /* CP_W*CP_H stroke coverage              */
    int16_t  *mapx;         /* SCREEN_W: screen x -> canvas x (or -1) */
    int16_t  *mapy;         /* VIEW_H  : screen y -> canvas y (or -1) */
    int maps_dirty;

    int comp_dirty;         /* canvas rect that needs recompositing   */
    int cx0, cy0, cx1, cy1;

    int screen;
    int box_side;           /* the MENU box: 0 = top left, 1 = top right */

    int tool;
    int zoom;               /* 2, 3, 4, 6, 8 */
    int pan_x, pan_y;

    int vis[CP_LAYERS];

    int size, spacing, opacity, flow;
    int aa;                 /* 0..3 soft edge rings around every dab */
    int spacing_acc;        /* px walked since the last dab (spacing) */

    #define CP_BEZ 32

    /* shape tool: the outline that is being placed, and the taps so far */
    int shape;              /* SHAPE_* or SHAPE_NONE */
    int sp_x[3], sp_y[3];
    int sp_n;

    /* pen tool: anchors with one symmetric handle each (0/0 = a corner) */
    int bz_n;
    int bz_x[CP_BEZ], bz_y[CP_BEZ];
    int bz_hx[CP_BEZ], bz_hy[CP_BEZ];
    int bz_drag;            /* -1, or the anchor being dragged           */
    int bz_handle;          /* 1 while the drag pulls that anchor's handle */
    int bz_last;            /* the anchor placed last (a second tap closes) */

    cp_cedit ce;
    int ce_drag;

    int br_sel, br_drag;

    int file_mode, file_fresh, file_caps;
    char fname[24];

    /* selection */
    int sel_state;
    int sel_x0, sel_y0, sel_x1, sel_y1;
    int sel_drag;           /* 0 none, 1 band, 2 move       */
    int sel_grab_x, sel_grab_y;
    int clip_valid;
    int clip_w, clip_h;
    int clip_ox, clip_oy;
    uint16_t *clip_col;
    uint8_t  *clip_a;
    uint16_t *grab_col;
    uint8_t  *grab_a;

    /* stroke */
    int drawing;
    int lb_x, lb_y;         /* last sample                      */
    int pan_gx, pan_gy;     /* pan drag anchor                  */
    int mid_x, mid_y, have_mid;
    int sbx0, sby0, sbx1, sby1;
    cp_pt traj[TRAJ_MAX];
    int traj_n;
    int stroke_ended;
    int rep_key, rep_ticks;
    int undo_key;           /* undo key held down, -1 when released */

    int dirty;
    int full_dirty;
    int rect_valid;
    int rx0, ry0, rx1, ry1;
    int box_dirty;          /* the status box alone needs a repaint */

    int quit;
    int toast_on;
    int toast_ticks;
    char toast[40];

    int bat_cv;             /* battery voltage in cV, -1 unknown; refreshed
                             * every time the menu opens */
} cp_app;

int  app_init(cp_app *a);
void app_dispose(cp_app *a);
void app_event(cp_app *a, const cp_event *ev);
void app_render(cp_app *a);        /* draw + present */
void app_render_only(cp_app *a);   /* draw into framebuffer, no present */
void app_pump(cp_app *a, int budget);
void app_tick(cp_app *a);          /* call when the main loop is idle */
int  app_pending(const cp_app *a);
void app_repeat(cp_app *a, int key);

void app_mark_full(cp_app *a);
void app_mark_rect(cp_app *a, int x0, int y0, int x1, int y1);
void app_mark_canvas(cp_app *a, int cx0, int cy0, int cx1, int cy1);
void app_mark_box(cp_app *a);      /* the status box (undo/redo counters) */
void app_invalidate_all(cp_app *a);
void app_toast(cp_app *a, const char *msg);

void app_menu_open(cp_app *a);     /* opens the menu and samples the battery */
void app_color_open(cp_app *a);
void app_color_apply(cp_app *a);
void app_brush_open(cp_app *a);
void app_file_open(cp_app *a, int mode);
void app_file_apply(cp_app *a);
void app_shape_open(cp_app *a);            /* the shape picker page        */
void app_shape_select(cp_app *a, int shape);
void app_shape_bar(cp_app *a, int action);   /* 0 = undo point, 1 = done     */
int  app_shape_bezier_finish(cp_app *a);    /* 1 when the path was drawn     */

void app_sel_bar(cp_app *a, int action);
void app_sel_move_to(cp_app *a, int nx, int ny);
void app_menu_action(cp_app *a, int action);
void app_tool_select(cp_app *a, int tool);

/* battery: Casio's four levels as a percentage (see cp.h for the curve) */
int  app_battery_percent(int cv);

int  app_save_config(cp_app *a);
int  app_load_config(cp_app *a);
int  app_save_project(cp_app *a, const char *name);
int  app_load_project(cp_app *a, const char *name);
int  app_export_bmp(cp_app *a, const char *name);
