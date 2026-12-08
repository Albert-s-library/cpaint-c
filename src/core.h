/* core.h - canvas, undo, palette, drawing primitives */
#pragma once

#include "cp.h"

typedef struct {
    uint16_t *col;   /* CP_W * CP_H, RGB565 */
    uint8_t  *msk;   /* CP_W * CP_H, 0xFF = opaque */
} cp_layer;

typedef struct {
    cp_layer l[CP_LAYERS];
    int active;
} cp_canvas;

int  canvas_init(cp_canvas *c);
void canvas_dispose(cp_canvas *c);
void canvas_clear(cp_canvas *c, int layer, uint16_t color);
void canvas_blank(cp_canvas *c, int layer);
void canvas_set(cp_canvas *c, int layer, int x, int y, uint16_t color);
void canvas_unset(cp_canvas *c, int layer, int x, int y);
uint16_t canvas_get(const cp_canvas *c, int layer, int x, int y);
int  canvas_visible(const cp_canvas *c, int layer, int x, int y);
uint16_t canvas_composite(const cp_canvas *c, const int *vis, int x, int y);

/* alpha 0..255; over an empty pixel the colour is written opaque */
void canvas_blend(cp_canvas *c, int layer, int x, int y, uint16_t color, int alpha);

typedef struct {
    cp_layer snap;
    int layer;      /* which layer this snapshot belongs to */
    int valid;
} cp_undo_step;

typedef struct {
    cp_undo_step s[UNDO_MAX_STEPS];
    int n;          /* number of undo steps, newest at n-1 */
    int age;        /* total pushes, for status display */
    cp_undo_step r[UNDO_MAX_STEPS];
    int nr;         /* redo steps, newest at nr-1 */
} cp_undo;

int  undo_init(cp_undo *u);
void undo_dispose(cp_undo *u);
void undo_push(cp_undo *u, const cp_canvas *c);
int  undo_pop(cp_undo *u, cp_canvas *c);
int  redo_pop(cp_undo *u, cp_canvas *c);

typedef struct {
    uint16_t pal[CP_PAL];
    uint16_t recent[CP_RECENT];
    int n_recent;
    uint16_t cur;
} cp_palette;

void palette_reset(cp_palette *p);
void palette_select(cp_palette *p, uint16_t color);     /* current colour only */
void palette_recent_push(cp_palette *p, uint16_t color); /* remember a colour */
void palette_use(cp_palette *p, uint16_t color);         /* select + remember */

/* drawing primitives, all coordinates in canvas space */
void tool_stamp(cp_canvas *c, uint16_t color, int erase, int cx, int cy, int size);
void tool_line(cp_canvas *c, uint16_t color, int erase, int x0, int y0,
               int x1, int y1, int size);
void tool_fill(cp_canvas *c, uint16_t color, int x, int y);
