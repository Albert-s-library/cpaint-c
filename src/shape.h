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
    SHAPE_DITHER_SIMPLE,        /* 2x2 pattern, two colours                */
    SHAPE_DITHER_PATTERN,       /* 4x4 Bayer, two colours                  */
    SHAPE_DITHER_ADVANCED,      /* 4x4 Bayer, three colours (light + dark) */
    SHAPE_COUNT
};

/* how many taps the shape needs: 2 (start/end) or 3 (three vertices) */
int  shape_points(int shape);

/* rectangle covering everything the outline can touch, brush width included */
void shape_bbox(int shape, const int *xs, const int *ys, int n, int pad,
                int *x0, int *y0, int *x1, int *y1);

/* Draw into `layer`.  `vis` is the layer visibility mask, needed by the dither
 * shapes: they read the two colours from the canvas itself. */
void shape_draw(int shape, cp_canvas *c, int layer, const int *vis,
                uint16_t color, int erase, const int *xs, const int *ys,
                int n, int size);
