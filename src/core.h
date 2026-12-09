/* core.h - canvas, undo, palette, drawing primitives */
#pragma once

#include "cp.h"

/* A layer is an RGB565 colour plane plus a per-pixel alpha plane (0..255).
 * alpha 0 = fully transparent (the paper shows through), 255 = opaque. */
typedef struct {
    uint16_t *col;   /* CP_W * CP_H, RGB565 */
    uint8_t  *a;     /* CP_W * CP_H, 0..255 */
} cp_layer;

typedef struct {
    cp_layer l[CP_LAYERS];
    int active;
} cp_canvas;

/* a colour cell: transparency is just alpha 0 */
typedef struct {
    uint16_t col;
    uint8_t  a;
} cp_color;

typedef struct {
    cp_color slot[CP_SLOTS];
    int cur;        /* selected slot */
    int edit;       /* slot that PICK / the colour screen writes into */
} cp_palette;

int  canvas_init(cp_canvas *c);
void canvas_dispose(cp_canvas *c);
void canvas_clear(cp_canvas *c, int layer, uint16_t color);   /* opaque fill */
void canvas_blank(cp_canvas *c, int layer);                   /* transparent  */
void canvas_set(cp_canvas *c, int layer, int x, int y, uint16_t color);
void canvas_erase(cp_canvas *c, int layer, int x, int y);
uint16_t canvas_get(const cp_canvas *c, int layer, int x, int y);
int  canvas_alpha_at(const cp_canvas *c, int layer, int x, int y);
int  canvas_visible(const cp_canvas *c, int layer, int x, int y);

/* one composited pixel / a rectangle of composited pixels (RGB565, opaque) */
uint16_t canvas_composite(const cp_canvas *c, const int *vis, int x, int y);
void canvas_composite_rect(const cp_canvas *c, const int *vis, uint16_t *dst,
                           int x0, int y0, int x1, int y1);

/* "over" a colour with coverage `cov` (0..255) on top of (dc,da) */
void canvas_over(uint16_t sc, int cov, uint16_t dc, int da,
                 uint16_t *out_c, uint8_t *out_a);

/* raw rectangle copy / paste inside one layer (used by the selection) */
void canvas_read_rect(const cp_canvas *c, int layer, int x, int y, int w, int h,
                      uint16_t *col, uint8_t *a);
void canvas_write_rect(cp_canvas *c, int layer, int x, int y, int w, int h,
                       const uint16_t *col, const uint8_t *a);
void canvas_clear_rect(cp_canvas *c, int layer, int x0, int y0, int x1, int y1);

/* ---------------------------------------------------------------- undo */

typedef struct {
    int layer;
    int x0, y0, x1, y1;
    uint16_t *col;
    uint8_t  *a;
} cp_snap;

typedef struct {
    cp_snap s[CP_LAYERS];
    int n;
} cp_undo_step;

typedef struct {
    cp_undo_step u[UNDO_MAX_STEPS];
    int n;                  /* newest at n-1 */
    cp_undo_step r[UNDO_MAX_STEPS];
    int nr;
    int age;                /* total pushes, for the status display */

    /* gesture buffer: the active layer as it was before the current stroke */
    cp_layer pre;
    int pre_layer;
    int pre_valid;
    int pre_x0, pre_y0, pre_x1, pre_y1;   /* bbox touched so far */
} cp_undo;

int  undo_init(cp_undo *u);
void undo_dispose(cp_undo *u);

void undo_begin(cp_undo *u, const cp_canvas *c);        /* start a gesture   */
void undo_touch(cp_undo *u, int x0, int y0, int x1, int y1);
void undo_commit(cp_undo *u, const cp_canvas *c);       /* push the bbox     */
void undo_abort(cp_undo *u);

void undo_push_rect(cp_undo *u, const cp_canvas *c, int layer,
                    int x0, int y0, int x1, int y1);
void undo_push_both(cp_undo *u, const cp_canvas *c);    /* flatten / merge  */

int  undo_pop(cp_undo *u, cp_canvas *c);
int  redo_pop(cp_undo *u, cp_canvas *c);

/* ------------------------------------------------------------- palette */

void palette_reset(cp_palette *p);
const cp_color *palette_cur(const cp_palette *p);
void palette_select(cp_palette *p, int slot);
void palette_store(cp_palette *p, uint16_t color, int alpha);  /* into edit slot */
int  palette_is_user(const cp_palette *p, int slot);

/* -------------------------------------------------------------- drawing */

void tool_stamp(cp_canvas *c, int layer, uint16_t color, int erase,
                int cx, int cy, int size);
void tool_line(cp_canvas *c, int layer, uint16_t color, int erase,
               int x0, int y0, int x1, int y1, int size);
void tool_fill(cp_canvas *c, int layer, uint16_t color, int alpha, int x, int y);
/* rotate the alpha+colour block inside [x0,x1)x[y0,y1) by 90 degrees,
 * `tmp` must hold at least (x1-x0)*(y1-y0) entries of both planes */
void tool_rotate90(cp_canvas *c, int layer, int x0, int y0, int x1, int y1,
                   uint16_t *tmp_col, uint8_t *tmp_a);
