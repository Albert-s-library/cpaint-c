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

/* One undoable edit.  A step is either a rectangle of one layer (a stroke) or
 * a whole "layer operation" (merge / swap / clear): the layer snapshots plus
 * the state those layers were in, so undo really puts the document back the
 * way it was.  active < 0 / vis < 0 mean "this step does not touch it". */
typedef struct {
    cp_snap s[CP_LAYERS];
    int n;
    int active;             /* layer that was active, or -1             */
    int vis;                /* visibility bitmask (bit i = layer i), -1 */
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

/* Record every layer inside a rectangle as ONE step, together with the layer
 * state (active layer + visibility mask).  All or nothing: on failure the
 * stack is untouched and -1 comes back, so the caller must not change the
 * canvas either - a half recorded merge is exactly the kind of step that made
 * undo restore the layers in the wrong order. */
int  undo_push_layers(cp_undo *u, const cp_canvas *c,
                      int x0, int y0, int x1, int y1, int vis_mask);

/* bbox of everything that has a non zero alpha on `layer`;
 * returns 0 when the layer is completely empty */
int  undo_layer_bbox(const cp_canvas *c, int layer,
                     int *x0, int *y0, int *x1, int *y1);
/* bbox of everything on `layer` that is not the plain sheet
 * (BG_COLOR at full alpha); 0 when the layer is untouched paper */
int  undo_layer_ink_bbox(const cp_canvas *c, int layer,
                         int *x0, int *y0, int *x1, int *y1);

int  undo_pop(cp_undo *u, cp_canvas *c, int *vis);
int  redo_pop(cp_undo *u, cp_canvas *c, int *vis);
void undo_reset(cp_undo *u);            /* forget every step (new document) */

/* ------------------------------------------------------------- palette */

void palette_reset(cp_palette *p);
const cp_color *palette_cur(const cp_palette *p);
void palette_select(cp_palette *p, int slot);
int  palette_find(const cp_palette *p, uint16_t color, int alpha);
void palette_store(cp_palette *p, uint16_t color, int alpha);  /* into edit slot */
int  palette_is_user(const cp_palette *p, int slot);

/* -------------------------------------------------------------- drawing */

void tool_stamp(cp_canvas *c, int layer, uint16_t color, int erase,
                int cx, int cy, int size);
void tool_line(cp_canvas *c, int layer, uint16_t color, int erase,
               int x0, int y0, int x1, int y1, int size);
void tool_fill(cp_canvas *c, int layer, uint16_t color, int alpha, int x, int y);

/* erase one pixel with `cov` of strength (255 = punch a hole / repaint paper) */
void canvas_erase_cov(cp_canvas *c, int layer, int x, int y, int cov);

/* While a coverage sink is set, the dabs write their coverage into it instead
 * of touching the canvas.  The shape tool draws its outline through the same
 * mask the stroke engine uses, so both share one anti alias pass. */
void tool_cov_sink(uint8_t *cov);
