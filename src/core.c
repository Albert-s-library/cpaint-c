/* core.c - canvas (alpha layers), undo stack, palette and drawing primitives */
#include <stdlib.h>
#include <string.h>

#include "core.h"

/* --------------------------------------------------------------- helpers */

/* exact x/255 for 0 <= x <= 65535 */
static inline int div255(int x)
{
    return (x + 1 + (x >> 8)) >> 8;
}

/* Layer 0 is the sheet of paper.  Erasing it must paint the paper colour, not
 * punch a transparent hole: the hole looks identical on screen (there is
 * nothing behind the sheet) but it splits the layer into two "colours", and
 * the fill tool then stops at its border - the "erase once, fill, and the fill
 * leaves a hole" bug.  Keeping the sheet opaque also keeps the merge, the
 * layer exchange and the fill tool working on a single notion of "empty". */
static inline int layer_is_sheet(int layer)
{
    return layer == 0;
}

/* set one pixel of `layer` to "empty" */
static inline void layer_erase_px(cp_layer *L, int layer, size_t i)
{
    if (layer_is_sheet(layer)) {
        L->col[i] = BG_COLOR;
        L->a[i] = ALPHA_OPAQUE;
    } else {
        L->a[i] = 0;
    }
}

/* When this is set the dabs only record coverage into it: the shape tool
 * uses that to draw into the same mask the stroke engine uses, so both get
 * the same anti aliasing pass (see app.c). */
static uint8_t *g_cov_sink;

void tool_cov_sink(uint8_t *cov)
{
    g_cov_sink = cov;
}

/* ---------------------------------------------------------------- canvas */

int canvas_init(cp_canvas *c)
{
    int i;
    memset(c, 0, sizeof(*c));
    for (i = 0; i < CP_LAYERS; i++) {
        c->l[i].col = (uint16_t *)malloc((size_t)CP_W * CP_H * sizeof(uint16_t));
        c->l[i].a = (uint8_t *)calloc((size_t)CP_W * CP_H, 1);
        if (!c->l[i].col || !c->l[i].a) {
            canvas_dispose(c);
            return -1;
        }
    }
    c->active = 0;
    canvas_clear(c, 0, BG_COLOR);   /* layer 1 = the paper */
    canvas_blank(c, 1);             /* layer 2 starts empty  */
    return 0;
}

void canvas_dispose(cp_canvas *c)
{
    int i;
    for (i = 0; i < CP_LAYERS; i++) {
        free(c->l[i].col);
        free(c->l[i].a);
        c->l[i].col = NULL;
        c->l[i].a = NULL;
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
        L->a[n] = ALPHA_OPAQUE;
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
    if (layer_is_sheet(layer)) {         /* the sheet goes back to white paper */
        while (n--) {
            L->col[n] = BG_COLOR;
            L->a[n] = ALPHA_OPAQUE;
        }
        return;
    }
    memset(L->a, 0, (size_t)CP_W * CP_H);
}

void canvas_set(cp_canvas *c, int layer, int x, int y, uint16_t color)
{
    cp_layer *L;
    size_t i;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    i = (size_t)y * CP_W + x;
    L->col[i] = color;
    L->a[i] = ALPHA_OPAQUE;
}

void canvas_erase(cp_canvas *c, int layer, int x, int y)
{
    cp_layer *L;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    layer_erase_px(L, layer, (size_t)y * CP_W + x);
}

/* Erase with a strength: 255 punches the usual hole (or gives the sheet its
 * paper back), less than that fades the pixel towards "empty", which is how a
 * soft brush edge erases softly instead of eating a hard ring. */
void canvas_erase_cov(cp_canvas *c, int layer, int x, int y, int cov)
{
    cp_layer *L;
    size_t i;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    if (cov <= 0)
        return;
    if (cov >= ALPHA_OPAQUE) {
        canvas_erase(c, layer, x, y);
        return;
    }
    L = &c->l[layer];
    i = (size_t)y * CP_W + x;
    if (layer_is_sheet(layer)) {
        uint16_t oc;
        uint8_t oa;
        canvas_over(BG_COLOR, cov, L->col[i], L->a[i], &oc, &oa);
        L->col[i] = oc;
        L->a[i] = oa;
    } else {
        L->a[i] = (uint8_t)((L->a[i] * (255 - cov)) / 255);
    }
}

uint16_t canvas_get(const cp_canvas *c, int layer, int x, int y)
{
    if (layer < 0 || layer >= CP_LAYERS)
        return 0;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return 0;
    return c->l[layer].col[(size_t)y * CP_W + x];
}

int canvas_alpha_at(const cp_canvas *c, int layer, int x, int y)
{
    if (layer < 0 || layer >= CP_LAYERS)
        return 0;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return 0;
    return c->l[layer].a[(size_t)y * CP_W + x];
}

int canvas_visible(const cp_canvas *c, int layer, int x, int y)
{
    return canvas_alpha_at(c, layer, x, y) > 0;
}

void canvas_over(uint16_t sc, int cov, uint16_t dc, int da,
                 uint16_t *out_c, uint8_t *out_a)
{
    if (cov <= 0) {
        *out_c = dc;
        *out_a = (uint8_t)(da < 0 ? 0 : (da > 255 ? 255 : da));
        return;
    }
    if (cov >= 255) {
        *out_c = sc;
        *out_a = ALPHA_OPAQUE;
        return;
    }
    if (da <= 0) {
        *out_c = sc;
        *out_a = (uint8_t)cov;
        return;
    }
    {
        int ia = 255 - cov;
        int r = div255((((sc >> 11) & 0x1F) * cov) + (((dc >> 11) & 0x1F) * ia));
        int g = div255((((sc >> 5) & 0x3F) * cov) + (((dc >> 5) & 0x3F) * ia));
        int b = div255(((sc & 0x1F) * cov) + ((dc & 0x1F) * ia));
        int na = da + div255(da * ia);
        if (na > 255)
            na = 255;
        *out_c = (uint16_t)((r << 11) | (g << 5) | b);
        *out_a = (uint8_t)na;
    }
}

uint16_t canvas_composite(const cp_canvas *c, const int *vis, int x, int y)
{
    int i;
    uint16_t out = BG_COLOR;

    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return BG_COLOR;
    for (i = 0; i < CP_LAYERS; i++) {
        const cp_layer *L = &c->l[i];
        size_t k = (size_t)y * CP_W + x;
        int a;
        if (!vis[i])
            continue;
        a = L->a[k];
        if (a == 0)
            continue;
        if (a == ALPHA_OPAQUE) {
            out = L->col[k];
            continue;
        }
        {
            uint16_t cc;
            uint8_t aa;
            canvas_over(L->col[k], a, out, 255, &cc, &aa);
            out = cc;
        }
    }
    return out;
}

void canvas_composite_rect(const cp_canvas *c, const int *vis, uint16_t *dst,
                           int x0, int y0, int x1, int y1)
{
    int x, y, i;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > CP_W) x1 = CP_W;
    if (y1 > CP_H) y1 = CP_H;
    if (x0 >= x1 || y0 >= y1)
        return;

    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * CP_W;
        for (x = x0; x < x1; x++) {
            uint16_t out = BG_COLOR;
            size_t k = row + x;
            for (i = 0; i < CP_LAYERS; i++) {
                const cp_layer *L = &c->l[i];
                int a;
                if (!vis[i])
                    continue;
                a = L->a[k];
                if (a == 0)
                    continue;
                if (a == ALPHA_OPAQUE) {
                    out = L->col[k];
                    continue;
                }
                {
                    uint16_t cc;
                    uint8_t aa;
                    canvas_over(L->col[k], a, out, 255, &cc, &aa);
                    out = cc;
                }
            }
            dst[k] = out;
        }
    }
}

void canvas_read_rect(const cp_canvas *c, int layer, int x, int y, int w, int h,
                      uint16_t *col, uint8_t *a)
{
    int j;
    const cp_layer *L;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    L = &c->l[layer];
    for (j = 0; j < h; j++) {
        int sy = y + j;
        int jj;
        if (sy < 0 || sy >= CP_H)
            continue;
        for (jj = 0; jj < w; jj++) {
            int sx = x + jj;
            size_t di = (size_t)j * w + jj;
            if (sx < 0 || sx >= CP_W) {
                col[di] = 0;
                a[di] = 0;
                continue;
            }
            col[di] = L->col[(size_t)sy * CP_W + sx];
            a[di] = L->a[(size_t)sy * CP_W + sx];
        }
    }
}

void canvas_write_rect(cp_canvas *c, int layer, int x, int y, int w, int h,
                       const uint16_t *col, const uint8_t *a)
{
    int j, jj;
    cp_layer *L;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    L = &c->l[layer];
    for (j = 0; j < h; j++) {
        int sy = y + j;
        if (sy < 0 || sy >= CP_H)
            continue;
        for (jj = 0; jj < w; jj++) {
            int sx = x + jj;
            size_t di = (size_t)j * w + jj;
            if (sx < 0 || sx >= CP_W)
                continue;
            L->col[(size_t)sy * CP_W + sx] = col[di];
            L->a[(size_t)sy * CP_W + sx] = a[di];
        }
    }
}

void canvas_clear_rect(cp_canvas *c, int layer, int x0, int y0, int x1, int y1)
{
    cp_layer *L;
    int x, y;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > CP_W) x1 = CP_W;
    if (y1 > CP_H) y1 = CP_H;
    L = &c->l[layer];
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            layer_erase_px(L, layer, (size_t)y * CP_W + x);
}

/* ------------------------------------------------------------------ undo */

static void step_free(cp_undo_step *st)
{
    int i;
    for (i = 0; i < st->n; i++) {
        free(st->s[i].col);
        free(st->s[i].a);
        st->s[i].col = NULL;
        st->s[i].a = NULL;
    }
    st->n = 0;
}

int undo_init(cp_undo *u)
{
    memset(u, 0, sizeof(*u));
    u->pre.col = (uint16_t *)malloc((size_t)CP_W * CP_H * sizeof(uint16_t));
    u->pre.a = (uint8_t *)malloc((size_t)CP_W * CP_H);
    if (!u->pre.col || !u->pre.a) {
        free(u->pre.col);
        free(u->pre.a);
        u->pre.col = NULL;
        u->pre.a = NULL;
        return -1;
    }
    u->pre_layer = -1;
    return 0;
}

void undo_dispose(cp_undo *u)
{
    int i;
    for (i = 0; i < UNDO_MAX_STEPS; i++) {
        step_free(&u->u[i]);
        step_free(&u->r[i]);
    }
    u->n = 0;
    u->nr = 0;
    free(u->pre.col);
    free(u->pre.a);
    u->pre.col = NULL;
    u->pre.a = NULL;
    u->pre_valid = 0;
}

/* clip a rectangle to the canvas; returns 0 when it is empty */
static int clip_rect(int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > CP_W) *x1 = CP_W;
    if (*y1 > CP_H) *y1 = CP_H;
    return (*x0 < *x1 && *y0 < *y1);
}

static int snap_take(cp_snap *sn, const cp_layer *src, int layer,
                     int x0, int y0, int x1, int y1)
{
    int w, h, y;

    if (!clip_rect(&x0, &y0, &x1, &y1))
        return -1;
    w = x1 - x0;
    h = y1 - y0;
    sn->col = (uint16_t *)malloc((size_t)w * h * sizeof(uint16_t));
    sn->a = (uint8_t *)malloc((size_t)w * h);
    sn->layer = layer;
    sn->x0 = x0; sn->y0 = y0; sn->x1 = x1; sn->y1 = y1;
    if (!sn->col || !sn->a) {
        free(sn->col);
        free(sn->a);
        sn->col = NULL;
        sn->a = NULL;
        return -1;
    }
    for (y = 0; y < h; y++) {
        size_t si = (size_t)(y0 + y) * CP_W + x0;
        size_t di = (size_t)y * w;
        memcpy(sn->col + di, src->col + si, (size_t)w * sizeof(uint16_t));
        memcpy(sn->a + di, src->a + si, (size_t)w);
    }
    return 0;
}

static void snap_put(const cp_snap *sn, cp_layer *dst)
{
    int w, h, y;

    if (!sn->col || !sn->a)
        return;
    w = sn->x1 - sn->x0;
    h = sn->y1 - sn->y0;
    for (y = 0; y < h; y++) {
        size_t di = (size_t)(sn->y0 + y) * CP_W + sn->x0;
        size_t si = (size_t)y * w;
        memcpy(dst->col + di, sn->col + si, (size_t)w * sizeof(uint16_t));
        memcpy(dst->a + di, sn->a + si, (size_t)w);
    }
}

void undo_begin(cp_undo *u, const cp_canvas *c)
{
    size_t n = (size_t)CP_W * CP_H;

    u->pre_valid = 0;
    u->pre_x0 = CP_W; u->pre_y0 = CP_H;
    u->pre_x1 = 0;    u->pre_y1 = 0;
    if (!u->pre.col || !u->pre.a)
        return;
    u->pre_layer = c->active;
    memcpy(u->pre.col, c->l[c->active].col, n * sizeof(uint16_t));
    memcpy(u->pre.a, c->l[c->active].a, n);
    u->pre_valid = 1;
}

void undo_touch(cp_undo *u, int x0, int y0, int x1, int y1)
{
    if (!u->pre_valid)
        return;
    if (x0 < u->pre_x0) u->pre_x0 = x0;
    if (y0 < u->pre_y0) u->pre_y0 = y0;
    if (x1 > u->pre_x1) u->pre_x1 = x1;
    if (y1 > u->pre_y1) u->pre_y1 = y1;
}

static void push_step(cp_undo *u, cp_undo_step *st)
{
    if (st->n == 0)
        return;
    while (u->nr > 0)
        step_free(&u->r[--u->nr]);       /* a new edit drops the redo branch */
    if (u->n == UNDO_MAX_STEPS) {
        step_free(&u->u[0]);
        memmove(&u->u[0], &u->u[1], (UNDO_MAX_STEPS - 1) * sizeof(u->u[0]));
        u->n--;
    }
    u->u[u->n] = *st;
    u->n++;
    u->age++;
    st->n = 0;
}

void undo_commit(cp_undo *u, const cp_canvas *c)
{
    cp_undo_step st;
    int x0, y0, x1, y1;

    (void)c;
    st.n = 0;
    st.active = -1;
    st.vis = -1;
    if (!u->pre_valid) {
        return;
    }
    x0 = u->pre_x0; y0 = u->pre_y0;
    x1 = u->pre_x1; y1 = u->pre_y1;
    u->pre_valid = 0;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (snap_take(&st.s[0], &u->pre, u->pre_layer, x0, y0, x1, y1) != 0) {
        st.n = 0;
        return;
    }
    st.n = 1;
    push_step(u, &st);
}

void undo_abort(cp_undo *u)
{
    u->pre_valid = 0;
}

void undo_push_rect(cp_undo *u, const cp_canvas *c, int layer,
                    int x0, int y0, int x1, int y1)
{
    cp_undo_step st;

    st.n = 0;
    st.active = -1;
    st.vis = -1;
    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (snap_take(&st.s[0], &c->l[layer], layer, x0, y0, x1, y1) != 0)
        return;
    st.n = 1;
    push_step(u, &st);
}

/* bbox of the pixels of one layer that carry something.  mode 0: any non zero
 * alpha; mode 1: anything that is not the plain sheet (BG_COLOR, opaque). */
static int layer_bbox(const cp_canvas *c, int layer, int ink,
                      int *x0, int *y0, int *x1, int *y1)
{
    const cp_layer *L;
    int x, y, bx0 = CP_W, by0 = CP_H, bx1 = 0, by1 = 0;

    if (layer < 0 || layer >= CP_LAYERS)
        return 0;
    L = &c->l[layer];
    for (y = 0; y < CP_H; y++) {
        const uint16_t *crow = L->col + (size_t)y * CP_W;
        const uint8_t *arow = L->a + (size_t)y * CP_W;
        int first = -1, last = -1;
        for (x = 0; x < CP_W; x++) {
            int hit = ink ? !(arow[x] == ALPHA_OPAQUE && crow[x] == BG_COLOR)
                          : (arow[x] != 0);
            if (!hit)
                continue;
            if (first < 0)
                first = x;
            last = x;
        }
        if (first < 0)
            continue;
        if (first < bx0) bx0 = first;
        if (last + 1 > bx1) bx1 = last + 1;
        if (y < by0) by0 = y;
        by1 = y + 1;
    }
    if (bx0 >= bx1 || by0 >= by1)
        return 0;
    *x0 = bx0;
    *y0 = by0;
    *x1 = bx1;
    *y1 = by1;
    return 1;
}

int undo_layer_bbox(const cp_canvas *c, int layer,
                    int *x0, int *y0, int *x1, int *y1)
{
    return layer_bbox(c, layer, 0, x0, y0, x1, y1);
}

int undo_layer_ink_bbox(const cp_canvas *c, int layer,
                        int *x0, int *y0, int *x1, int *y1)
{
    return layer_bbox(c, layer, 1, x0, y0, x1, y1);
}

int undo_push_layers(cp_undo *u, const cp_canvas *c,
                     int x0, int y0, int x1, int y1, int vis_mask)
{
    cp_undo_step st;
    int i;

    st.n = 0;
    st.active = c->active;
    st.vis = vis_mask;
    for (i = 0; i < CP_LAYERS; i++) {
        if (snap_take(&st.s[st.n], &c->l[i], i, x0, y0, x1, y1) != 0) {
            step_free(&st);         /* all or nothing: no half a merge */
            return -1;
        }
        st.n++;
    }
    push_step(u, &st);
    return 0;
}

/* the layer state a step carries: what it should be set to on the way in */
static int vis_mask_of(const int *vis)
{
    int i, m = 0;

    for (i = 0; i < CP_LAYERS; i++)
        if (vis[i])
            m |= 1 << i;
    return m;
}

static void step_state_in(const cp_undo_step *st, const cp_canvas *c,
                          const int *vis, cp_undo_step *dst)
{
    dst->active = st->active < 0 ? -1 : c->active;
    dst->vis = (st->vis < 0 || !vis) ? -1 : vis_mask_of(vis);
}

static void step_state_apply(const cp_undo_step *st, cp_canvas *c, int *vis)
{
    if (st->active >= 0 && st->active < CP_LAYERS)
        c->active = st->active;
    if (st->vis >= 0 && vis) {
        int i;
        for (i = 0; i < CP_LAYERS; i++)
            vis[i] = (st->vis >> i) & 1;
    }
}

int undo_pop(cp_undo *u, cp_canvas *c, int *vis)
{
    cp_undo_step st;
    cp_undo_step redo;
    int i;

    if (u->n <= 0)
        return 0;
    st = u->u[u->n - 1];
    memset(&u->u[u->n - 1], 0, sizeof(u->u[0]));
    u->n--;

    redo.n = 0;
    step_state_in(&st, c, vis, &redo);
    for (i = 0; i < st.n; i++) {
        if (snap_take(&redo.s[redo.n], &c->l[st.s[i].layer], st.s[i].layer,
                      st.s[i].x0, st.s[i].y0, st.s[i].x1, st.s[i].y1) == 0)
            redo.n++;
    }
    if (redo.n > 0) {
        if (u->nr == UNDO_MAX_STEPS) {
            step_free(&u->r[0]);
            memmove(&u->r[0], &u->r[1], (UNDO_MAX_STEPS - 1) * sizeof(u->r[0]));
            u->nr--;
        }
        u->r[u->nr] = redo;
        u->nr++;
    }

    for (i = 0; i < st.n; i++)
        snap_put(&st.s[i], &c->l[st.s[i].layer]);
    step_state_apply(&st, c, vis);
    step_free(&st);
    return 1;
}

int redo_pop(cp_undo *u, cp_canvas *c, int *vis)
{
    cp_undo_step st;
    cp_undo_step undo;
    int i;

    if (u->nr <= 0)
        return 0;
    st = u->r[u->nr - 1];
    memset(&u->r[u->nr - 1], 0, sizeof(u->r[0]));
    u->nr--;

    undo.n = 0;
    step_state_in(&st, c, vis, &undo);
    for (i = 0; i < st.n; i++) {
        if (snap_take(&undo.s[undo.n], &c->l[st.s[i].layer], st.s[i].layer,
                      st.s[i].x0, st.s[i].y0, st.s[i].x1, st.s[i].y1) == 0)
            undo.n++;
    }
    if (undo.n > 0) {
        if (u->n == UNDO_MAX_STEPS) {
            step_free(&u->u[0]);
            memmove(&u->u[0], &u->u[1], (UNDO_MAX_STEPS - 1) * sizeof(u->u[0]));
            u->n--;
        }
        u->u[u->n] = undo;
        u->n++;
        u->age++;
    }

    for (i = 0; i < st.n; i++)
        snap_put(&st.s[i], &c->l[st.s[i].layer]);
    step_state_apply(&st, c, vis);
    step_free(&st);
    return 1;
}

void undo_reset(cp_undo *u)
{
    int i;
    for (i = 0; i < UNDO_MAX_STEPS; i++) {
        step_free(&u->u[i]);
        step_free(&u->r[i]);
    }
    u->n = 0;
    u->nr = 0;
    u->pre_valid = 0;
}

/* --------------------------------------------------------------- palette */

void palette_reset(cp_palette *p)
{
    /* 5-bit channels (0..31), i.e. RGB555 expanded into RGB565 */
    static const uint16_t def[CP_SLOTS] = {
        0x0000, /* black      */
        0xFFDF, /* white      */
        0xF800, /* red        */
        0x07C0, /* green      */
        0x001F, /* blue       */
        0xFFC0, /* yellow     */
        0x07DF, /* cyan       */
        0xF81F, /* magenta    */
        0xFC00, /* orange     */
        0x801F, /* purple     */
        0x451F, /* sky        */
        0xFC1F, /* pink       */
        0x8410, /* grey 50%   */
        0x4208, /* grey 25%   */
        0xC618, /* grey 75%   */
        0x7BE0  /* olive      */
    };
    int i;

    memset(p, 0, sizeof(*p));
    for (i = 0; i < CP_SLOTS; i++) {
        p->slot[i].col = def[i];
        p->slot[i].a = ALPHA_OPAQUE;
    }
    p->cur = 0;
    p->edit = PAL_FIXED;          /* first user slot */
}

const cp_color *palette_cur(const cp_palette *p)
{
    int i = p->cur;
    if (i < 0 || i >= CP_COLOR_SLOTS)
        i = 0;
    return &p->slot[i];
}

int palette_is_user(const cp_palette *p, int slot)
{
    (void)p;
    return slot >= PAL_FIXED && slot < CP_COLOR_SLOTS;
}

/* index of the slot that already holds this colour, or -1 */
int palette_find(const cp_palette *p, uint16_t color, int alpha)
{
    int i, start = p->cur;

    (void)start;
    for (i = 0; i < CP_COLOR_SLOTS; i++) {
        const cp_color *c = &p->slot[i];
        if (alpha == 0) {
            if (c->a == 0)
                return i;
            continue;
        }
        if (c->a == ALPHA_OPAQUE && c->col == color)
            return i;
    }
    return -1;
}

void palette_select(cp_palette *p, int slot)
{
    if (slot < 0 || slot >= CP_COLOR_SLOTS)   /* the last bar cell is the shape button */
        return;
    p->cur = slot;
    if (palette_is_user(p, slot))
        p->edit = slot;
}

void palette_store(cp_palette *p, uint16_t color, int alpha)
{
    int slot = p->edit;

    if (!palette_is_user(p, slot)) {
        slot = PAL_FIXED;
        p->edit = slot;
    }
    p->slot[slot].col = color;
    p->slot[slot].a = (uint8_t)(alpha <= 0 ? 0 : (alpha >= 255 ? 255 : alpha));
    p->cur = slot;
}

/* --------------------------------------------------------------- drawing */

static void stamp_px(cp_canvas *c, int layer, int x, int y, int erase,
                     uint16_t color, int cov)
{
    cp_layer *L;
    size_t i;
    uint16_t oc;
    uint8_t oa;

    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    if (cov <= 0)
        return;
    if (g_cov_sink) {                   /* record only, the caller flushes */
        i = (size_t)y * CP_W + x;
        if (cov > g_cov_sink[i])
            g_cov_sink[i] = (uint8_t)(cov > 255 ? 255 : cov);
        return;
    }
    L = &c->l[layer];
    i = (size_t)y * CP_W + x;
    if (erase) {
        canvas_erase_cov(c, layer, x, y, cov);   /* paper on the sheet */
        return;
    }
    canvas_over(color, cov, L->col[i], L->a[i], &oc, &oa);
    L->col[i] = oc;
    L->a[i] = oa;
}

void tool_stamp(cp_canvas *c, int layer, uint16_t color, int erase,
                int cx, int cy, int size)
{
    int dx, dy;
    int half = (size - 1) / 2;

    if (size < 1)
        size = 1;
    for (dy = 0; dy < size; dy++)
        for (dx = 0; dx < size; dx++)
            stamp_px(c, layer, cx - half + dx, cy - half + dy, erase, color, 255);
}

void tool_line(cp_canvas *c, int layer, uint16_t color, int erase,
               int x0, int y0, int x1, int y1, int size)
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
        tool_stamp(c, layer, color, erase, x0, y0, size);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

/* span-based flood fill: bounded stack, no recursion */
typedef struct {
    int xl, xr, y;
} fill_span;

#define FILL_STACK 384

/* Does pixel `i` belong to the region the seed started in?  On the sheet a
 * transparent hole counts as plain paper, so a document that was erased
 * before 1.5 still fills in one go instead of stopping at the hole. */
static inline int fill_match(const cp_layer *L, size_t i, int seed_a,
                             uint16_t seed_c, int sheet)
{
    int al = L->a[i];

    if (sheet && al == 0)
        return seed_a == ALPHA_OPAQUE && seed_c == BG_COLOR;
    return al == seed_a && (seed_a == 0 || L->col[i] == seed_c);
}

void tool_fill(cp_canvas *c, int layer, uint16_t color, int alpha, int x, int y)
{
    cp_layer *L;
    fill_span stack[FILL_STACK];
    int sp = 0;
    int seed_a;
    uint16_t seed_c;
    int sheet, to_paper;
    uint16_t wc;
    uint8_t wa;
    unsigned long budget;

    if (layer < 0 || layer >= CP_LAYERS)
        return;
    if (x < 0 || x >= CP_W || y < 0 || y >= CP_H)
        return;
    L = &c->l[layer];
    sheet = layer_is_sheet(layer);
    seed_a = L->a[(size_t)y * CP_W + x];
    seed_c = L->col[(size_t)y * CP_W + x];
    if (sheet && seed_a == 0) {
        seed_a = ALPHA_OPAQUE;
        seed_c = BG_COLOR;
    }

    /* filling with what is already there would never terminate: every filled
     * pixel would still match the seed */
    if (seed_a == alpha && (alpha == 0 || seed_c == color))
        return;

    /* filling the sheet with transparency washes it back to white paper */
    to_paper = (alpha == 0 && sheet);
    wc = to_paper ? BG_COLOR : color;
    wa = (uint8_t)(to_paper ? ALPHA_OPAQUE : alpha);

    budget = (unsigned long)CP_W * CP_H * 4;

    {
        int xl = x, xr = x;
        while (xl > 0 && fill_match(L, (size_t)y * CP_W + xl - 1, seed_a, seed_c, sheet))
            xl--;
        while (xr < CP_W - 1 && fill_match(L, (size_t)y * CP_W + xr + 1, seed_a, seed_c, sheet))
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
                if (fill_match(L, (size_t)ny * CP_W + nx, seed_a, seed_c, sheet)) {
                    int a = nx, b = nx;
                    while (a > 0 && fill_match(L, (size_t)ny * CP_W + a - 1, seed_a, seed_c, sheet))
                        a--;
                    while (b < CP_W - 1 && fill_match(L, (size_t)ny * CP_W + b + 1, seed_a, seed_c, sheet))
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
            size_t i = (size_t)s.y * CP_W + nx;
            L->col[i] = wc;
            L->a[i] = wa;
        }
    }
}
