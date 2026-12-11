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
    if (shape >= SHAPE_DITHER_SIMPLE && shape < SHAPE_COUNT)
        return 3;                    /* the length ends, then the width */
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
    } else if ((shape == SHAPE_RECT || shape >= SHAPE_DITHER_SIMPLE) && n >= 3) {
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

/* -------------------------------------------------------------- dither */

/* ordered thresholds, the "pattern" dither of the pixel art world */
static const uint8_t BAYER2[4] = { 0, 2, 3, 1 };
static const uint8_t BAYER8[64] = {
     0, 32,  8, 40,  2, 34, 10, 42,
    48, 16, 56, 24, 50, 18, 58, 26,
    12, 44,  4, 36, 14, 46,  6, 38,
    60, 28, 52, 20, 62, 30, 54, 22,
     3, 35, 11, 43,  1, 33,  9, 41,
    51, 19, 59, 27, 49, 17, 57, 25,
    15, 47,  7, 39, 13, 45,  5, 37,
    63, 31, 55, 23, 61, 29, 53, 21
};

/* Clustered dot matrix (the classic 4x4 halftone screen): the levels of this
 * matrix are not a chessboard but a dot that grows into a cross and then
 * closes up, which is the "dots and plus signs" pattern pixel artists use for
 * a gradient.  Rows are shifted by two every other row (a 45 degree screen),
 * so the clusters sit on a diagonal lattice instead of a square grid: regular,
 * but not obviously tiled. */
static const uint8_t CLUSTER4[16] = {
    12,  5,  6, 13,
     4,  0,  1,  7,
    11,  3,  2,  8,
    15, 10,  9, 14
};

/* Threshold for the clustered dot screen.  The matrix alone gives a perfectly
 * mechanical grid; a small stable offset per cell (the same for every pixel of
 * that cell, so it never sparks) loosens the lattice into the scattered dots
 * and plus signs of the reference pattern, while the screen keeps the ramp
 * ordered. */
static int cluster_thr(int x, int y)
{
    int yy = y & 3;
    int xx = (x + ((y >> 1) & 1) * 2) & 3;
    unsigned h = (unsigned)((x >> 2) * 73856093) ^ (unsigned)((y >> 3) * 19349663);
    int t;

    h ^= h >> 13;
    t = CLUSTER4[yy * 4 + xx] * 4 + (int)(h & 7u) * 2 - 7;
    if (t < 0)
        t = 0;
    if (t > 60)
        t = 60;
    return t;
}

static uint16_t lerp565(uint16_t a, uint16_t b, int t)   /* t: 0..256 */
{
    int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
    int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
    int r = ar + ((br - ar) * t) / 256;
    int g = ag + ((bg - ag) * t) / 256;
    int bl = ab + ((bb - ab) * t) / 256;

    if (r < 0)
        r = 0;
    if (r > 31)
        r = 31;
    if (g < 0)
        g = 0;
    if (g > 63)
        g = 63;
    if (bl < 0)
        bl = 0;
    if (bl > 31)
        bl = 31;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* Dither band between two colour areas.
 *
 * The first two taps are the length of the band, the third one its width, so
 * the band can be dropped in at any angle.  Across the width each strip is
 * blended from the colour just above the band to the colour just below it;
 * because the pair is read per strip, a band over several colours blends each
 * strip with its own pair instead of forcing one transition on everything.
 *
 * mode 0 SIMPLE    2x2 ordered, two colours
 * mode 1 PATTERN   random threshold (scattered), two colours
 * mode 2 ADVANCED  8x8 ordered with a mid colour: three layers, tight ramp
 */
static void dither_fill(cp_canvas *c, const int *vis, int layer,
                        const int *xs, const int *ys, int mode)
{
    int cx[4], cy[4];
    int vx, vy, hx, hy, vv, hh2, hlen, wn, i, x, y;
    int minx, miny, maxx, maxy;
    static uint16_t ta[CP_W + 1], tb[CP_W + 1];
    int uhx = 0, uhy = 0;

    if (!rect_corners(xs, ys, cx, cy))
        return;

    vx = cx[1] - cx[0];
    vy = cy[1] - cy[0];                  /* length axis  */
    hx = cx[3] - cx[0];
    hy = cy[3] - cy[0];                  /* width axis   */
    vv = vx * vx + vy * vy;
    hh2 = hx * hx + hy * hy;
    if (vv <= 0 || hh2 <= 0)
        return;

    hlen = (int)isqrt_u32((unsigned long)hh2);
    if (hlen < 1)
        return;
    uhx = hx / hlen;
    uhy = hy / hlen;
    if (uhx == 0 && uhy == 0)
        uhy = 1;

    wn = (int)isqrt_u32((unsigned long)vv);    /* one strip per pixel across */
    if (wn < 1)
        wn = 1;
    if (wn > CP_W)
        wn = CP_W;

    /* one colour pair per strip, read before anything is overwritten */
    for (i = 0; i <= wn; i++) {
        int ox = vx * i / wn;
        int oy = vy * i / wn;
        int ax = cx[0] + ox - 2 * uhx;         /* just above the band */
        int ay = cy[0] + oy - 2 * uhy;
        int bx = cx[3] + ox + 2 * uhx;         /* just below the band */
        int by = cy[3] + oy + 2 * uhy;

        if (ax < 0) ax = 0;
        if (ax >= CP_W) ax = CP_W - 1;
        if (ay < 0) ay = 0;
        if (ay >= CP_H) ay = CP_H - 1;
        if (bx < 0) bx = 0;
        if (bx >= CP_W) bx = CP_W - 1;
        if (by < 0) by = 0;
        if (by >= CP_H) by = CP_H - 1;
        ta[i] = canvas_composite(c, vis, ax, ay);
        tb[i] = canvas_composite(c, vis, bx, by);
    }

    minx = maxx = cx[0];
    miny = maxy = cy[0];
    for (i = 1; i < 4; i++) {
        if (cx[i] < minx) minx = cx[i];
        if (cx[i] > maxx) maxx = cx[i];
        if (cy[i] < miny) miny = cy[i];
        if (cy[i] > maxy) maxy = cy[i];
    }
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > CP_W - 1) maxx = CP_W - 1;
    if (maxy > CP_H - 1) maxy = CP_H - 1;

    for (y = miny; y <= maxy; y++) {
        for (x = minx; x <= maxx; x++) {
            int dx = x - cx[0], dy = y - cy[0];
            int strip = (dx * vx + dy * vy) * 256 / vv;      /* along  */
            int w = (dx * hx + dy * hy) * 256 / hh2;         /* across */
            uint16_t ca, cb, col;
            int si;

            if (strip < 0 || strip > 256 || w < 0 || w > 256)
                continue;
            si = strip * wn / 256;
            if (si > wn)
                si = wn;
            ca = ta[si];
            cb = tb[si];

            if (mode == 2) {
                /* four colour layers (A, 1/3, 2/3, B) picked with an 8x8
                 * matrix: three in between steps, tightly spaced */
                int x3 = w * 3;
                int base = x3 / 256;
                int frac = x3 & 255;
                int thr = BAYER8[(y & 7) * 8 + (x & 7)] * 4;
                int lvl = base + (frac > thr ? 1 : 0);

                if (lvl < 0)
                    lvl = 0;
                if (lvl > 3)
                    lvl = 3;
                col = lerp565(ca, cb, lvl * 256 / 3);
            } else if (mode == 1) {
                /* clustered dot: a dot that grows into a cross, on a 45
                 * degree lattice - regular, but with the scattered dot/plus
                 * look of the reference pattern dither, not white noise */
                int t = (w * 61) / 256;                  /* 0..60 */
                col = (t > cluster_thr(x, y)) ? cb : ca;
            } else {
                /* 2x2 grid, two colours: the coarse retro pattern */
                int m = BAYER2[(y & 1) * 2 + (x & 1)] * 16;   /* 0..48 */
                col = (((w * 64) + 32) / 256 > m) ? cb : ca;
            }
            canvas_set(c, layer, x, y, col);
        }

    }
}

void shape_draw(int shape, cp_canvas *c, int layer, const int *vis,
                uint16_t color, int erase, const int *xs, const int *ys,
                int n, int size)
{
    int i;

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

    case SHAPE_DITHER_SIMPLE:
    case SHAPE_DITHER_PATTERN:
    case SHAPE_DITHER_ADVANCED:
        dither_fill(c, vis, layer, xs, ys, shape - SHAPE_DITHER_SIMPLE);
        break;

    default:
        break;
    }
}
