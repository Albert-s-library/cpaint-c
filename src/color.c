/* color.c - integer colour maths (no FPU needed) */
#include <string.h>

#include "color.h"

/* h, s, v (0..255) -> r, g, b (0..255) */
static void hsv_to_rgb255(int h, int s, int v, int *r, int *g, int *b)
{
    int region, rem, p, q, t, rr, gg, bb;

    if (h < 0) h = 0;
    if (h > 255) h = 255;
    if (s < 0) s = 0;
    if (s > 255) s = 255;
    if (v < 0) v = 0;
    if (v > 255) v = 255;

    if (s == 0) {
        rr = gg = bb = v;
        *r = rr; *g = gg; *b = bb;
        return;
    }

    region = h / 43;
    if (region > 5)
        region = 5;
    rem = (h - region * 43) * 6;
    p = v * (255 - s) / 255;
    q = v * (255 - s * rem / 255) / 255;
    t = v * (255 - s * (255 - rem) / 255) / 255;

    switch (region) {
    case 0: rr = v; gg = t; bb = p; break;
    case 1: rr = q; gg = v; bb = p; break;
    case 2: rr = p; gg = v; bb = t; break;
    case 3: rr = p; gg = q; bb = v; break;
    case 4: rr = t; gg = p; bb = v; break;
    default: rr = v; gg = p; bb = q; break;
    }
    *r = rr;
    *g = gg;
    *b = bb;
}

uint16_t col_rgb555_to_565(int r, int g, int b)
{
    if (r < 0) r = 0;
    if (r > 31) r = 31;
    if (g < 0) g = 0;
    if (g > 31) g = 31;
    if (b < 0) b = 0;
    if (b > 31) b = 31;
    /* green 5 -> 6 bits by duplicating the top bit into the LSB */
    return (uint16_t)((r << 11) | (g << 6) | ((g >> 4) << 5) | b);
}

void col_565_to_rgb555(uint16_t c, int *r, int *g, int *b)
{
    *r = (c >> 11) & 0x1F;
    *g = ((c >> 5) & 0x3F) >> 1;
    *b = c & 0x1F;
}

void col_hsv_to_rgb555(int h, int s, int v, int *r, int *g, int *b)
{
    int rr, gg, bb;
    hsv_to_rgb255(h, s, v, &rr, &gg, &bb);
    *r = rr >> 3;
    *g = gg >> 3;
    *b = bb >> 3;
}

void col_rgb565_to_hsv(uint16_t c, int *h, int *s, int *v)
{
    int r5 = (c >> 11) & 0x1F;
    int g6 = (c >> 5) & 0x3F;
    int b5 = c & 0x1F;
    int r = (r5 << 3) | (r5 >> 2);
    int g = (g6 << 2) | (g6 >> 4);
    int b = (b5 << 3) | (b5 >> 2);
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    int d = mx - mn;

    *v = mx;
    *s = mx ? (d * 255 / mx) : 0;

    if (d == 0) {
        *h = 0;
        return;
    }
    if (mx == r)
        *h = 43 * (g - b) / d;
    else if (mx == g)
        *h = 85 + 43 * (b - r) / d;
    else
        *h = 171 + 43 * (r - g) / d;
    if (*h < 0)
        *h += 256;
    if (*h > 255)
        *h = 255;
}
