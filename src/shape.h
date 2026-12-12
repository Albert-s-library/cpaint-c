/* shape.h - line / square / circle / rectangle / ellipse outlines
 *
 * The bar's last cell opens the shape picker; the tool then collects two or
 * three taps on the canvas and draws the outline in one go.
 */
#pragma once

#include "cp.h"
#include "core.h"

enum {
    SHAPE_NONE = 0,
    SHAPE_LINE = 1,
    SHAPE_SQUARE,
    SHAPE_CIRCLE,
    SHAPE_RECT,
    SHAPE_ELLIPSE,
    SHAPE_DITHER_SIMPLE,        /* 2x2 grid, two colours                    */
    SHAPE_DITHER_ADVANCED,      /* 8x8 grid, four colour layers             */
    SHAPE_BEZIER,               /* pen tool: unlimited anchors and handles  */
    SHAPE_COUNT
};

/* how many taps the shape needs: 2 (start/end) or 3 (three vertices);
 * the bezier keeps taking anchors until it is finished */
int  shape_points(int shape);

/* rectangle covering everything the outline can touch, brush width included */
void shape_bbox(int shape, const int *xs, const int *ys, int n, int pad,
                int *x0, int *y0, int *x1, int *y1);

/* Draw into `layer`.  `vis` is the layer visibility mask (kept for the
 * signature: the dither shapes used to read the colours from the canvas). */
void shape_draw(int shape, cp_canvas *c, int layer, const int *vis,
                uint16_t color, int erase, const int *xs, const int *ys,
                int n, int size);
