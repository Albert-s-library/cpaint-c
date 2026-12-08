/* core.c - canvas, undo stack, palette and drawing primitives */
#include <stdlib.h>
#include <string.h>

#include "core.h"

/* ---------------------------------------------------------------- canvas */

int canvas_init(cp_canvas *c)
{
    int i;
    memset(c, 0, sizeof(*c));
    for (i = 0; i < CP_LAYERS; i++) {
        c->l[i].col = (uint16_t *)malloc((size_t)CP_W * CP_H * sizeof(uint16_t));
        c->l[i].msk = (uint8_t *)calloc((size_t)CP_W * CP_H, 1);
        if (!c->l[i].col || !c->l[i].msk) {
            canvas_dispose(c);
            return -1;
        }
    }
    c->active = 0;
    canvas_clear(c, 0, BG_COLOR);   /* paper layer */
    canvas_blank(c, 1);             /* empty transparent layer */
    return 0;
}

void canvas_dispose(cp_canvas *c)
{
    int i;
    for (i = 0; i < CP_LAYERS; i++) {
        free(c->l[i].col);
        free(c->l[i].msk);
        c->l[i].col = NULL;
        c->l[i].msk = NULL;
    }
}

void canvas_clear(cp_canvas *c, int layer, uint16_t color)
{
    cp_layer *L;
    size_t n;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    L = &c->l[layer];
    n = (size_t)CP_W * CP_H;
    while (n--) {
        L->col[n] = color;
        L->msk[n] = 0xFF;
    }
}

void canvas_blank(cp_canvas *c, int layer)
{
    cp_layer *L;
    size_t n;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    L = &c->l[layer];
    n = (size_t)CP_W * CP_H;
    while (n--) {
        L->col[n] = 0;
        L->msk[n] = 0;
    }
}

void canvas_set(cp_canvas *c, int layer, int x, int y, uint16_t color)
{
    cp_layer *L;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    L->col[y * CP_W + x] = color;
    L->msk[y * CP_W + x] = 0xFF;
}

void canvas_unset(cp_canvas *c, int layer, int x, int y)
{
    cp_layer *L;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    L->msk[y * CP_W + x] = 0;
}

uint16_t canvas_get(const cp_canvas *c, int layer, int x, int y)
{
    if (layer < 0 || layer >= CP_LAYERS)
        return 0;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return 0;
    return c->l[layer].col[y * CP_W + x];
}

int canvas_visible(const cp_canvas *c, int layer, int x, int y)
{
    if (layer < 0 || layer >= CP_LAYERS)
        return 0;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return 0;
    return c->l[layer].msk[y * CP_W + x] != 0;
}

uint16_t canvas_composite(const cp_canvas *c, const int *vis, int x, int y)
{
    int i;
    uint16_t col = BG_COLOR;
    for (i = 0; i < CP_LAYERS; i++) {
        if (!vis[i])
            continue;
        if (canvas_visible(c, i, x, y))
            col = c->l[i].col[y * CP_W + x];
    }
    return col;
}

void canvas_blend(cp_canvas *c, int layer, int x, int y, uint16_t color, int alpha)
{
    cp_layer *L;
    size_t i;
    uint16_t d;
    int dr, dg, db, sr, sg, sb, r, g, b;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    i = (size_t)y * CP_W + x;
    if (!L->msk[i] || alpha >= 255) {
        L->col[i] = color;
        L->msk[i] = 0xFF;
        return;
    }
    if (alpha <= 0)
        return;

    d = L->col[i];
    dr = (d >> 11) & 0x1F;
    dg = (d >> 5) & 0x3F;
    db = d & 0x1F;
    sr = (color >> 11) & 0x1F;
    sg = (color >> 5) & 0x3F;
    sb = color & 0x1F;

    r = (sr * alpha + dr * (255 - alpha)) / 255;
    g = (sg * alpha + dg * (255 - alpha)) / 255;
    b = (sb * alpha + db * (255 - alpha)) / 255;
    L->col[i] = (uint16_t)((r << 11) | (g << 5) | b);
}

/* ------------------------------------------------------------------ undo */

static void step_free(cp_undo_step *st)
{
    free(st->snap.col);
    free(st->snap.msk);
    st->snap.col = NULL;
    st->snap.msk = NULL;
    st->valid = 0;
}

static int step_snap(cp_undo_step *st, const cp_canvas *c, int layer)
{
    size_t n = (size_t)CP_W * CP_H;

    st->snap.col = (uint16_t *)malloc(n * sizeof(uint16_t));
    st->snap.msk = (uint8_t *)malloc(n);
    st->layer = layer;
    st->valid = 0;
    if (!st->snap.col || !st->snap.msk) {
        step_free(st);
        return -1;
    }
    memcpy(st->snap.col, c->l[layer].col, n * sizeof(uint16_t));
    memcpy(st->snap.msk, c->l[layer].msk, n);
    st->valid = 1;
    return 0;
}

static void step_restore(const cp_undo_step *st, cp_canvas *c)
{
    size_t n = (size_t)CP_W * CP_H;

    memcpy(c->l[st->layer].col, st->snap.col, n * sizeof(uint16_t));
    memcpy(c->l[st->layer].msk, st->snap.msk, n);
}

int undo_init(cp_undo *u)
{
    memset(u, 0, sizeof(*u));
    return 0;
}

void undo_dispose(cp_undo *u)
{
    int i;
    for (i = 0; i < UNDO_MAX_STEPS; i++) {
        step_free(&u->s[i]);
        step_free(&u->r[i]);
    }
    u->n = 0;
    u->nr = 0;
}

void undo_push(cp_undo *u, const cp_canvas *c)
{
    while (u->nr > 0)
        step_free(&u->r[--u->nr]);     /* a new edit drops the redo branch */

    if (u->n == UNDO_MAX_STEPS) {
        step_free(&u->s[0]);
        memmove(&u->s[0], &u->s[1], (UNDO_MAX_STEPS - 1) * sizeof(u->s[0]));
        u->n--;
    }
    if (step_snap(&u->s[u->n], c, c->active) == 0) {
        u->n++;
        u->age++;
    }
}

int undo_pop(cp_undo *u, cp_canvas *c)
{
    cp_undo_step *st;

    if (u->n <= 0)
        return 0;
    st = &u->s[u->n - 1];
    if (!st->valid) {
        u->n--;
        return 0;
    }

    /* remember the current state so redo can come back to it */
    if (u->nr == UNDO_MAX_STEPS) {
        step_free(&u->r[0]);
        memmove(&u->r[0], &u->r[1], (UNDO_MAX_STEPS - 1) * sizeof(u->r[0]));
        u->nr--;
    }
    if (step_snap(&u->r[u->nr], c, st->layer) == 0)
        u->nr++;

    step_restore(st, c);
    step_free(st);
    u->n--;
    return 1;
}

int redo_pop(cp_undo *u, cp_canvas *c)
{
    cp_undo_step *st;

    if (u->nr <= 0)
        return 0;
    st = &u->r[u->nr - 1];
    if (!st->valid) {
        u->nr--;
        return 0;
    }
    if (u->n == UNDO_MAX_STEPS) {
        step_free(&u->s[0]);
        memmove(&u->s[0], &u->s[1], (UNDO_MAX_STEPS - 1) * sizeof(u->s[0]));
        u->n--;
    }
    if (step_snap(&u->s[u->n], c, st->layer) == 0)
        u->n++;

    step_restore(st, c);
    step_free(st);
    u->nr--;
    return 1;
}

/* --------------------------------------------------------------- palette */

void palette_reset(cp_palette *p)
{
    /* 5-bit channels (0..31), i.e. RGB555 expanded into RGB565 */
    static const uint16_t pal[CP_PAL] = {
        0x0000, /* black     0,0,0      */
        0xFFDF, /* white     31,31,31  */
        0xF800, /* red       31,0,0    */
        0x07C0, /* green     0,31,0    */
        0x001F, /* blue      0,0,31    */
        0xFFC0, /* yellow    31,31,0   */
        0x07DF, /* cyan      0,31,31   */
        0xF81F  /* magenta   31,0,31   */
    };
    int i;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < CP_PAL; i++)
        p->pal[i] = pal[i];
    for (i = 0; i < CP_RECENT; i++)
        p->recent[i] = 0;
    p->n_recent = 0;
    p->cur = pal[0];
}

void palette_select(cp_palette *p, uint16_t color)
{
    p->cur = color;
}

void palette_use(cp_palette *p, uint16_t color)
{
    palette_select(p, color);
    palette_recent_push(p, color);
}

void palette_recent_push(cp_palette *p, uint16_t color)
{
    int i, found = -1;

    for (i = 0; i < p->n_recent; i++) {
        if (p->recent[i] == color) {
            found = i;
            break;
        }
    }
    if (found == 0)
        return;                 /* already the newest */
    if (found > 0) {            /* move to front */
        memmove(&p->recent[1], &p->recent[0], (size_t)found * sizeof(uint16_t));
        p->recent[0] = color;
        return;
    }
    for (i = CP_RECENT - 1; i > 0; i--)
        p->recent[i] = p->recent[i - 1];
    p->recent[0] = color;
    if (p->n_recent < CP_RECENT)
        p->n_recent++;
}

/* --------------------------------------------------------------- drawing */

void tool_stamp(cp_canvas *c, uint16_t color, int erase, int cx, int cy, int size)
{
    int dx, dy;
    int half = (size - 1) / 2;
    for (dy = 0; dy < size; dy++) {
        for (dx = 0; dx < size; dx++) {
            int x = cx - half + dx;
            int y = cy - half + dy;
            if (erase)
                canvas_unset(c, c->active, x, y);
            else
                canvas_set(c, c->active, x, y, color);
        }
    }
}

void tool_line(cp_canvas *c, uint16_t color, int erase, int x0, int y0,
               int x1, int y1, int size)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1;
    int sy = dy < 0 ? -1 : 1;
    int err, e2;

    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    err = dx - dy;

    for (;;) {
        tool_stamp(c, color, erase, x0, y0, size);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* span-based flood fill: bounded stack, no recursion */
typedef struct {
    int xl, xr, y;
} fill_span;

#define FILL_STACK 384

void tool_fill(cp_canvas *c, uint16_t color, int x, int y)
{
    cp_layer *L = &c->l[c->active];
    fill_span stack[FILL_STACK];
    int sp = 0;
    uint8_t seed_m;
    uint16_t seed_c;
    unsigned long budget;

    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    seed_m = L->msk[y * CP_W + x];
    seed_c = L->col[y * CP_W + x];

    /* filling with the colour that is already there would never terminate:
     * every filled pixel would still match the seed */
    if (seed_m == 0xFF && seed_c == color)
        return;

    budget = (unsigned long)CP_W * CP_H * 4;

    {
        int xl = x, xr = x;
        while (xl > 0 && L->msk[y * CP_W + xl - 1] == seed_m &&
               L->col[y * CP_W + xl - 1] == seed_c)
            xl--;
        while (xr < CP_W - 1 && L->msk[y * CP_W + xr + 1] == seed_m &&
               L->col[y * CP_W + xr + 1] == seed_c)
            xr++;
        stack[sp].xl = xl;
        stack[sp].xr = xr;
        stack[sp].y = y;
        sp++;
    }

    while (sp > 0 && budget-- > 0) {
        fill_span s = stack[--sp];
        int d, nx;

        for (d = -1; d <= 1; d += 2) {
            int ny = s.y + d;
            if (ny < 0 || ny >= CP_H)
                continue;
            nx = s.xl;
            while (nx <= s.xr) {
                if (L->msk[ny * CP_W + nx] == seed_m &&
                    L->col[ny * CP_W + nx] == seed_c) {
                    int a = nx, b = nx;
                    while (a > 0 && L->msk[ny * CP_W + a - 1] == seed_m &&
                           L->col[ny * CP_W + a - 1] == seed_c)
                        a--;
                    while (b < CP_W - 1 && L->msk[ny * CP_W + b + 1] == seed_m &&
                           L->col[ny * CP_W + b + 1] == seed_c)
                        b++;
                    if (sp < FILL_STACK) {
                        stack[sp].xl = a;
                        stack[sp].xr = b;
                        stack[sp].y = ny;
                        sp++;
                    }
                    nx = b + 1;
                } else {
                    nx++;
                }
            }
        }
        /* paint this span after its neighbours were queued */
        for (nx = s.xl; nx <= s.xr; nx++) {
            L->col[s.y * CP_W + nx] = color;
            L->msk[s.y * CP_W + nx] = 0xFF;
        }
    }
}
