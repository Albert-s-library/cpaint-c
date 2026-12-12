/* shape.c - outline geometry for the shape tool plus the dither fill.
 *
 * Integer only: the calculator has no FPU.  Circles and ellipses are sampled
 * with a 64 entry Q15 cosine table and joined with the normal Bresenham
 * stroke, which is plenty for a 160x240 canvas and keeps this file small.
 */
#include <stdlib.h>

#include "shape.h"

/* cos(2*pi*i/64) in Q15 (32767 = 1.0) */
static const int16_t COS64[64] = {
     32767,  32609,  32137,  31356,  30273,  28898,  27245,  25329,
     23170,  20787,  18204,  15446,  12539,   9512,   6393,   3212,
         0,  -3212,  -6393,  -9512, -12539, -15446, -18204, -20787,
    -23170, -25329, -27245, -28898, -30273, -31356, -32137, -32609,
    -32767, -32609, -32137, -31356, -30273, -28898, -27245, -25329,
    -23170, -20787, -18204, -15446, -12539,  -9512,  -6393,  -3212,
         0,   3212,   6393,   9512,  12539,  15446,  18204,  20787,
     23170,  25329,  27245,  28898,  30273,  31356,  32137,  32609
};

static int16_t sin64(int i)
{
    return COS64[(i + 48) & 63];       /* sin(x) = cos(x - 90 deg) */
}

/* integer square root, no division (SH4 has no divider) */
static unsigned long isqrt_u32(unsigned long v)
{
    unsigned long r = 0;
    unsigned long bit = 1ul << 30;

    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

int shape_points(int shape)
{
    if (shape == SHAPE_RECT || shape == SHAPE_ELLIPSE)
        return 3;
    if (shape == SHAPE_BEZIER)
        return 2;                    /* two anchors make a line, more curve */
    return 2;
}

/* ------------------------------------------------------------- helpers */

static void box_add(int *x0, int *y0, int *x1, int *y1, int x, int y)
{
    if (x < *x0) *x0 = x;
    if (y < *y0) *y0 = y;
    if (x > *x1) *x1 = x;
    if (y > *y1) *y1 = y;
}

/* the four corners of SHAPE_RECT: p0 and p1 are one edge, p2 fixes the height
 * (the part of p1->p2 perpendicular to that edge) */
static int rect_corners(const int *xs, const int *ys, int *cx, int *cy)
{
    int vx = xs[1] - xs[0], vy = ys[1] - ys[0];
    int wx = xs[2] - xs[1], wy = ys[2] - ys[1];
    int vv = vx * vx + vy * vy;
    int dot, hx, hy;

    if (vv == 0)
        return 0;
    dot = wx * vx + wy * vy;
    hx = wx - vx * dot / vv;
    hy = wy - vy * dot / vv;
    cx[0] = xs[0];           cy[0] = ys[0];
    cx[1] = xs[1];           cy[1] = ys[1];
    cx[2] = xs[1] + hx;      cy[2] = ys[1] + hy;
    cx[3] = xs[0] + hx;      cy[3] = ys[0] + hy;
    return 1;
}

/* centre, semi axes and orientation of the ellipse through three points:
 * p0-p1 is the major axis, p2 fixes how far it bulges out */
static void ellipse_axes(const int *xs, const int *ys, int *cx, int *cy,
                         int *a, int *b, int *ct, int *st)
{
    int vx = xs[1] - xs[0], vy = ys[1] - ys[0];
    int wx = xs[2] - xs[0], wy = ys[2] - ys[0];
    int len = (int)isqrt_u32((unsigned long)(vx * vx + vy * vy));

    *cx = (xs[0] + xs[1]) / 2;
    *cy = (ys[0] + ys[1]) / 2;
    if (len < 1) {
        *a = 1;
        *b = 1;
        *ct = 32767;
        *st = 0;
        return;
    }
    *a = len / 2;
    {
        int d = (vx * wy - vy * wx) / len;
        if (d < 0)
            d = -d;
        *b = d;
    }
    *ct = (int)(((long)vx << 15) / len);
    *st = (int)(((long)vy << 15) / len);
}

void shape_bbox(int shape, const int *xs, const int *ys, int n, int pad,
                int *x0, int *y0, int *x1, int *y1)
{
    int i, bx0 = xs[0], by0 = ys[0], bx1 = xs[0], by1 = ys[0];

    if (shape == SHAPE_CIRCLE) {
        int dx = xs[1] - xs[0], dy = ys[1] - ys[0];
        int r = (int)isqrt_u32((unsigned long)(dx * dx + dy * dy));
        bx0 = xs[0] - r; by0 = ys[0] - r;
        bx1 = xs[0] + r; by1 = ys[0] + r;
    } else if (shape == SHAPE_ELLIPSE) {
        int cx, cy, a, b, ct, st, hw, hh;

        ellipse_axes(xs, ys, &cx, &cy, &a, &b, &ct, &st);
        if (ct < 0) ct = -ct;
        if (st < 0) st = -st;
        /* support function of the rotated ellipse, plus a pixel of slack */
        hw = (int)(((long)a * ct + (long)b * st) >> 15) + 1;
        hh = (int)(((long)a * st + (long)b * ct) >> 15) + 1;
        bx0 = cx - hw; by0 = cy - hh;
        bx1 = cx + hw; by1 = cy + hh;
    } else if (shape == SHAPE_RECT && n >= 3) {
        int cx[4], cy[4];
        if (rect_corners(xs, ys, cx, cy)) {
            bx0 = cx[0]; by0 = cy[0]; bx1 = cx[0]; by1 = cy[0];
            for (i = 1; i < 4; i++)
                box_add(&bx0, &by0, &bx1, &by1, cx[i], cy[i]);
        } else {
            for (i = 0; i < n; i++)
                box_add(&bx0, &by0, &bx1, &by1, xs[i], ys[i]);
        }
    } else if (shape == SHAPE_SQUARE) {
        int dx = xs[1] - xs[0], dy = ys[1] - ys[0];
        int side = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        box_add(&bx0, &by0, &bx1, &by1,
                xs[0] + (dx < 0 ? -side : side), ys[0] + (dy < 0 ? -side : side));
    } else {
        for (i = 0; i < n; i++)
            box_add(&bx0, &by0, &bx1, &by1, xs[i], ys[i]);
    }

    *x0 = bx0 - pad;
    *y0 = by0 - pad;
    *x1 = bx1 + pad + 1;
    *y1 = by1 + pad + 1;
}

/* ---------------------------------------------------------------- draw */

/* sample the ellipse and join the samples with the normal stroke */
static void draw_arc(cp_canvas *c, int layer, uint16_t color, int erase,
                     int cx, int cy, int a, int b, int ct, int st, int size)
{
    int i, n, px = 0, py = 0, sx = 0, sy = 0;

    if (a < 1)
        a = 1;
    if (b < 1)
        b = 1;
    n = 32 + a + b;
    if (n > 192)
        n = 192;

    for (i = 0; i <= n; i++) {
        int idx = (i * 64) / n;            /* 0..64: the last sample closes it */
        long ex = ((long)a * COS64[idx & 63]) >> 15;
        long ey = ((long)b * sin64(idx & 63)) >> 15;
        px = cx + (int)((ex * ct - ey * st) >> 15);
        py = cy + (int)((ex * st + ey * ct) >> 15);
        if (i > 0)
            tool_line(c, layer, color, erase, sx, sy, px, py, size);
        sx = px;
        sy = py;
    }
}

void shape_draw(int shape, cp_canvas *c, int layer, const int *vis,
                uint16_t color, int erase, const int *xs, const int *ys,
                int n, int size)
{
    int i;

    (void)vis;                       /* the dither shapes are gone */
    if (n < shape_points(shape))
        return;

    switch (shape) {
    case SHAPE_LINE:
        tool_line(c, layer, color, erase, xs[0], ys[0], xs[1], ys[1], size);
        break;

    case SHAPE_SQUARE: {
        int dx = xs[1] - xs[0], dy = ys[1] - ys[0];
        int side = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        int ex = xs[0] + (dx < 0 ? -side : side);
        int ey = ys[0] + (dy < 0 ? -side : side);
        tool_line(c, layer, color, erase, xs[0], ys[0], ex, ys[0], size);
        tool_line(c, layer, color, erase, ex, ys[0], ex, ey, size);
        tool_line(c, layer, color, erase, ex, ey, xs[0], ey, size);
        tool_line(c, layer, color, erase, xs[0], ey, xs[0], ys[0], size);
        break;
    }

    case SHAPE_CIRCLE: {
        int dx = xs[1] - xs[0], dy = ys[1] - ys[0];
        int r = (int)isqrt_u32((unsigned long)(dx * dx + dy * dy));
        if (r < 1) {
            tool_stamp(c, layer, color, erase, xs[0], ys[0], size);
            break;
        }
        draw_arc(c, layer, color, erase, xs[0], ys[0], r, r, 32767, 0, size);
        break;
    }

    case SHAPE_RECT: {
        int cx[4], cy[4];
        if (!rect_corners(xs, ys, cx, cy))
            break;                          /* the first two points coincide */
        for (i = 0; i < 4; i++) {
            int j = (i + 1) & 3;
            tool_line(c, layer, color, erase, cx[i], cy[i], cx[j], cy[j], size);
        }
        break;
    }

    case SHAPE_ELLIPSE: {
        int cx, cy, a, b, ct, st;
        ellipse_axes(xs, ys, &cx, &cy, &a, &b, &ct, &st);
        draw_arc(c, layer, color, erase, cx, cy, a, b, ct, st, size);
        break;
    }

    default:
        break;
    }
}
