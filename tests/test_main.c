/* test_main.c - host-side scenarios for CPaint-C.
 *
 * Drives the application through synthetic key/touch events, checks the
 * canvas state, and writes screenshots into tests/out/ (BMP files).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "color.h"
#include "core.h"
#include "fileio.h"
#include "ui.h"
#include "plat.h"
#include "plat_host.h"

static int checks, failures;

#define CHECK(cond, msg)                                              \
    do {                                                              \
        checks++;                                                     \
        if (cond) {                                                   \
            printf("ok   %s\n", msg);                                 \
        } else {                                                      \
            failures++;                                               \
            printf("FAIL %s (%s:%d)\n", msg, __FILE__, __LINE__);     \
        }                                                             \
    } while (0)

static void key(cp_app *a, int k)
{
    cp_event e;
    memset(&e, 0, sizeof(e));
    e.type = EV_KEY;
    e.key = k;
    e.dir = KEYDIR_DOWN;
    app_event(a, &e);
}

static void key_up(cp_app *a, int k)
{
    cp_event e;
    memset(&e, 0, sizeof(e));
    e.type = EV_KEY;
    e.key = k;
    e.dir = KEYDIR_UP;
    app_event(a, &e);
}

static void touch(cp_app *a, int dir, int x, int y)
{
    cp_event e;
    memset(&e, 0, sizeof(e));
    e.type = EV_TOUCH;
    e.dir = dir;
    e.x = x;
    e.y = y;
    app_event(a, &e);
}

static void tap(cp_app *a, int x, int y)
{
    touch(a, KEYDIR_DOWN, x, y);
    touch(a, KEYDIR_UP, x, y);
}

static void pump(cp_app *a)
{
    int guard = 0;
    while (app_pending(a) && guard++ < 200)
        app_pump(a, 64);
}

static void stroke(cp_app *a, int x0, int y0, int x1, int y1)
{
    touch(a, KEYDIR_DOWN, x0, y0);
    touch(a, KEYDIR_HELD, (x0 + x1) / 2, (y0 + y1) / 2);
    touch(a, KEYDIR_UP, x1, y1);
    pump(a);
}

static void shot(cp_app *a, const char *name)
{
    char path[128];
    app_render_only(a);
    snprintf(path, sizeof(path), "tests/out/%s", name);
    if (host_save_bmp(path) != 0)
        printf("warn: cannot write %s\n", path);
}

static uint16_t px(cp_app *a, int x, int y)
{
    return canvas_composite(&a->cv, a->vis, x, y);
}

static int va(cp_app *a, int layer, int x, int y)
{
    return canvas_alpha_at(&a->cv, layer, x, y);
}

static void dismiss(cp_app *a)
{
    if (a->toast_on) {
        key(a, K_OTHER);
        a->toast_on = 0;
    }
}

/* ---------------------------------------------------------------- BMP IO */

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* rows: w*h*bpp/8 bytes, top-down */
static int mk_bmp(const char *path, int w, int h, int bpp, int topdown,
                  const uint8_t *pal256, const uint8_t *rows)
{
    int stride = ((w * bpp + 31) / 32) * 4;
    int palsize = (bpp <= 8) ? 256 * 4 : 0;
    int off = 54 + palsize;
    int datasize = stride * h;
    int filesize = off + datasize;
    uint8_t hdr[54];
    FILE *f;
    int y;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    put32(hdr + 2, (uint32_t)filesize);
    put32(hdr + 10, (uint32_t)off);
    put32(hdr + 14, 40);
    put32(hdr + 18, (uint32_t)w);
    put32(hdr + 22, topdown ? (uint32_t)(-(int32_t)h) : (uint32_t)h);
    hdr[26] = 1;
    hdr[28] = (uint8_t)bpp;
    put32(hdr + 30, 0);                 /* BI_RGB */
    put32(hdr + 34, (uint32_t)datasize);

    f = fopen(path, "wb");
    if (!f)
        return -1;
    fwrite(hdr, 1, 54, f);
    if (palsize) {
        uint8_t pal[1024];
        if (pal256)
            memcpy(pal, pal256, 1024);
        else
            memset(pal, 0, sizeof(pal));
        fwrite(pal, 1, 1024, f);
    }
    for (y = 0; y < h; y++) {
        int sy = topdown ? y : (h - 1 - y);
        uint8_t pad[4] = {0, 0, 0, 0};
        fwrite(rows + (size_t)sy * w * bpp / 8, 1, (size_t)w * bpp / 8, f);
        if (stride > w * bpp / 8)
            fwrite(pad, 1, (size_t)(stride - w * bpp / 8), f);
    }
    fclose(f);
    return 0;
}

/* red block at the top-left corner, green everywhere else */
static void mk_bmp_test(const char *path, int w, int h, int bpp, int topdown)
{
    size_t n = (size_t)w * h;
    uint8_t *rows = (uint8_t *)calloc(1, n * bpp / 8 + 8);
    uint8_t pal[1024];
    size_t i;

    memset(pal, 0, sizeof(pal));
    if (bpp <= 8) {
        int k;
        for (k = 0; k < 256; k++) {
            pal[k * 4 + 0] = 0;     /* B */
            pal[k * 4 + 1] = 255;   /* G */
            pal[k * 4 + 2] = 0;     /* R */
        }
        pal[4 + 0] = 0;             /* index 1 = pure red */
        pal[4 + 1] = 0;
        pal[4 + 2] = 255;
    }
    for (i = 0; i < n; i++) {
        int x = (int)(i % (size_t)w);
        int y = (int)(i / (size_t)w);
        int red = (x < 4 && y < 4);
        switch (bpp) {
        case 8:
            rows[i] = (uint8_t)(red ? 1 : 0);
            break;
        case 16: {
            uint16_t v = red ? 0x7C00 : 0x03E0;   /* 5-5-5 */
            rows[i * 2 + 0] = (uint8_t)(v & 0xFF);
            rows[i * 2 + 1] = (uint8_t)(v >> 8);
            break;
        }
        case 24:
            rows[i * 3 + 0] = 0;                       /* B */
            rows[i * 3 + 1] = (uint8_t)(red ? 0 : 255);/* G */
            rows[i * 3 + 2] = (uint8_t)(red ? 255 : 0);/* R */
            break;
        default: {
            uint32_t v = red ? 0xFFFF0000u : 0xFF00FF00u;
            put32(rows + i * 4, v);
            break;
        }
        }
    }
    mk_bmp(path, w, h, bpp, topdown, bpp <= 8 ? pal : NULL, rows);
    free(rows);
}

/* ---------------------------------------------------------------- main */

int main(void)
{
    cp_app app;
    int i;

    host_set_dir("tests/out");
    host_remove("cpaint.cfg");
    host_remove("test.cpc");
    host_remove("test.bmp");
    host_remove("abc.cpc");
    host_remove("imp.bmp");

    if (app_init(&app) != 0) {
        printf("FATAL: app_init failed\n");
        return 1;
    }

    /* 0 - defaults */
    CHECK(app.zoom == 2, "init: smallest zoom");
    CHECK(app.cv.active == 0, "init: layer 1 active");
    CHECK(app.menu_open == 1, "init: the menu panel is the first screen");
    CHECK(app.pal.slot[0].col == 0x0000 && app.pal.slot[0].a == 255,
          "init: slot 0 fixed black");
    CHECK(app.pal.slot[1].col == 0xFFDF && app.pal.slot[1].a == 255,
          "init: slot 1 fixed white");
    CHECK(app.pal.slot[2].a == 0, "init: slot 2 is the transparent colour");
    CHECK(app.pal.cur == 0, "init: black is selected");
    shot(&app, "00_menu.bmp");

    /* close the panel so touches reach the canvas */
    app.menu_open = 0;
    app_mark_full(&app);

    /* 1 - pencil on the paper layer, 2x: screen = canvas * 2 */
    app.pal.cur = 0;
    key(&app, K_1);
    stroke(&app, 40, 40, 100, 40);              /* canvas y=20 */
    CHECK(px(&app, 20, 20) == 0x0000, "pen: first sample painted");
    CHECK(px(&app, 35, 20) == 0x0000, "pen: middle painted");
    CHECK(px(&app, 50, 20) == 0x0000, "pen: last sample painted");
    CHECK(va(&app, 0, 20, 20) == 255, "pen: paper pixel opaque");
    CHECK(app.undo.n == 1, "pen: one undo step");
    shot(&app, "01_pen.bmp");

    /* 2 - undo / redo */
    key(&app, K_Z);
    CHECK(px(&app, 20, 20) == BG_COLOR, "undo: pixel restored");
    CHECK(px(&app, 50, 20) == BG_COLOR, "undo: whole stroke gone");
    CHECK(app.undo.n == 0, "undo: stack empty");
    key(&app, K_CARET);                          /* '^' = redo */
    CHECK(px(&app, 20, 20) == 0x0000, "redo: stroke is back");
    CHECK(app.undo.n == 1, "redo: step restored");
    key(&app, K_Z);
    CHECK(app.undo.n == 0, "undo: cleaned again");
    shot(&app, "02_undo.bmp");

    /* 3 - layer 2: the brush settings now really apply (old bug) */
    key(&app, K_EQUALS);                         /* '=' switch layer */
    CHECK(app.cv.active == 1, "layer: '=' switches to layer 2");
    app.opacity = 50;
    app.flow = 100;
    app.size = 8;
    stroke(&app, 40, 100, 120, 100);             /* canvas y=50 */
    CHECK(va(&app, 1, 20, 50) > 100 && va(&app, 1, 20, 50) < 160,
          "layer2: 50% brush stores half alpha on the empty layer");
    {
        int r = (px(&app, 20, 50) >> 11) & 0x1F;
        CHECK(r >= 12 && r <= 19, "layer2: 50% black over white paper");
    }
    app.opacity = 100;
    app.flow = 20;
    app.size = 8;
    canvas_blank(&app.cv, 1);
    touch(&app, KEYDIR_DOWN, 40, 300);
    for (i = 0; i < 12; i++) {
        touch(&app, KEYDIR_HELD, 44, 300);
        touch(&app, KEYDIR_HELD, 40, 300);
    }
    touch(&app, KEYDIR_UP, 40, 300);
    pump(&app);
    CHECK(va(&app, 1, 20, 150) == 255, "flow: repeated stamps reach full opacity");
    shot(&app, "03_layer2.bmp");

    /* 4 - eraser clears alpha instead of painting white */
    key(&app, K_EQUALS);                         /* back to layer 1 */
    CHECK(app.cv.active == 0, "layer: back to layer 1");
    app.size = 8;
    app.opacity = 100;
    app.flow = 100;
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 255, "eraser: painted first");
    key(&app, K_2);
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 0, "eraser: alpha goes to 0, not white");
    CHECK(px(&app, 20, 20) == BG_COLOR, "eraser: paper shows through");
    key(&app, K_1);
    shot(&app, "04_eraser.bmp");

    /* 5 - the transparent colour paints alpha 0, opacity 0 does too */
    app.pal.cur = 0;
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 255, "trans: repainted");
    app.pal.cur = 2;                             /* transparent slot */
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 0, "trans: transparent slot erases");
    app.pal.cur = 0;
    stroke(&app, 40, 40, 40, 40);
    app.opacity = 0;
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 0, "trans: brush opacity 0 erases");
    app.opacity = 100;

    /* 6 - flood fill */
    canvas_clear(&app.cv, 0, BG_COLOR);
    app.pal.cur = 4;                             /* green */
    key(&app, K_3);
    tap(&app, 20, 20);
    CHECK(px(&app, 10, 10) == 0x07C0, "fill: seed filled");
    CHECK(px(&app, 150, 230) == 0x07C0, "fill: whole layer covered");
    {
        int before = app.undo.n;
        tap(&app, 20, 20);                       /* same colour = no-op */
        CHECK(app.undo.n == before, "fill: same colour push no undo step");
    }
    app.pal.cur = 2;                             /* fill with transparent */
    tap(&app, 20, 20);
    CHECK(va(&app, 0, 10, 10) == 0, "fill: transparent colour clears");
    CHECK(px(&app, 10, 10) == BG_COLOR, "fill: cleared area is paper white");
    key(&app, K_1);
    shot(&app, "05_fill.bmp");

    /* 7 - hiding a layer moves the brush to the other one */
    app.vis[0] = 1;
    app.vis[1] = 0;
    app.cv.active = 1;
    app.pal.cur = 0;
    app.size = 4;
    stroke(&app, 40, 380, 100, 380);
    CHECK(app.cv.active == 0, "hide: drawing on a hidden layer auto-switches");
    CHECK(app.vis[0] == 1, "hide: the other layer is visible");
    CHECK(va(&app, 0, 20, 190) == 255, "hide: the stroke went to layer 1");
    key(&app, K_X);                              /* hide layer 1 */
    CHECK(app.vis[0] == 0, "visibility: 'x' hides the active layer");
    CHECK(app.cv.active == 1, "visibility: switches to a visible layer");
    key(&app, K_X);
    CHECK(app.vis[0] == 1, "visibility: 'x' shows it again");

    /* 8 - merge down and clear */
    canvas_blank(&app.cv, 1);
    canvas_clear(&app.cv, 0, BG_COLOR);
    app.vis[0] = 1;
    app.vis[1] = 1;
    app.cv.active = 1;
    app.pal.cur = 6;                             /* yellow */
    stroke(&app, 40, 40, 40, 40);
    app.menu_open = 1;
    app_menu_action(&app, MI_MERGE);
    CHECK(app.cv.active == 0, "merge: layer 1 becomes active");
    CHECK(px(&app, 20, 20) == 0xFFC0, "merge: layer 2 flattened into layer 1");
    CHECK(va(&app, 1, 20, 20) == 0, "merge: layer 2 is empty afterwards");
    app_menu_action(&app, MI_CLEAR);
    CHECK(px(&app, 20, 20) == BG_COLOR, "menu: CLEAR empties the active layer");
    CHECK(va(&app, 0, 20, 20) == 0, "menu: CLEAR leaves alpha 0");
    key(&app, K_Z);
    CHECK(px(&app, 20, 20) == 0xFFC0, "menu: CLEAR is undoable");
    app.menu_open = 0;

    /* 9 - selection: band, copy, cut, paste, move, rotate, delete */
    canvas_clear(&app.cv, 0, BG_COLOR);
    app.cv.active = 0;
    app.pal.cur = 0;
    app.size = 16;
    app.opacity = 100;
    {
        int x, y;
        for (y = 20; y < 44; y += 4)
            for (x = 20; x < 44; x += 4)
                stroke(&app, x * 2, y * 2, x * 2, y * 2);
    }
    CHECK(va(&app, 0, 30, 30) == 255, "select: block painted");
    app_tool_select(&app, TOOL_SELECT);
    stroke(&app, 40, 40, 88, 80);                /* canvas (20,20)-(44,40) */
    CHECK(app.sel_state == SEL_READY, "select: dragging makes a box");
    CHECK(app.sel_x0 == 20 && app.sel_y0 == 20, "select: box origin");
    CHECK(app.sel_x1 == 45 && app.sel_y1 == 41, "select: box end");
    app_sel_bar(&app, SB_COPY);
    CHECK(app.clip_valid, "select: copy fills the clipboard");
    app_sel_bar(&app, SB_DEL);
    CHECK(va(&app, 0, 30, 30) == 0, "select: DEL clears the box");
    app.clip_ox = 80;
    app.clip_oy = 100;
    app_sel_bar(&app, SB_PASTE);
    CHECK(va(&app, 0, 100, 120) == 255, "select: PASTE drops the block");
    CHECK(px(&app, 100, 120) == 0x0000, "select: pasted colour");
    app.sel_x0 = 80; app.sel_y0 = 100;
    app.sel_x1 = 105; app.sel_y1 = 121;
    app_sel_bar(&app, SB_ROT);
    CHECK(app.sel_state == SEL_READY, "select: rotate keeps the selection");
    app_sel_bar(&app, SB_DONE);
    CHECK(app.sel_state == SEL_NONE, "select: DONE deselects");
    shot(&app, "06_select.bmp");

    /* 10 - undo restores a whole selection move */
    canvas_clear(&app.cv, 0, BG_COLOR);
    app_tool_select(&app, TOOL_SELECT);
    stroke(&app, 20, 20, 60, 60);
    app.cv.active = 0;
    app.pal.cur = 0;
    app_tool_select(&app, TOOL_PENCIL);
    app.size = 16;
    stroke(&app, 40, 40, 40, 40);
    app_tool_select(&app, TOOL_SELECT);
    stroke(&app, 20, 20, 60, 60);                /* select around it */
    app_sel_bar(&app, SB_MOVE);
    CHECK(app.sel_state == SEL_FLOAT, "select: MOVE lifts the block");
    app_sel_move_to(&app, 90, 90);
    app_sel_bar(&app, SB_DONE);
    CHECK(va(&app, 0, 100, 100) == 255, "select: block moved");
    CHECK(va(&app, 0, 20, 20) == 0, "select: old place is empty");
    key(&app, K_Z);
    CHECK(va(&app, 0, 20, 20) == 255, "select: undo brings the block back");
    CHECK(px(&app, 100, 100) == BG_COLOR, "select: undo clears the target");
    app_tool_select(&app, TOOL_PENCIL);

    /* 11 - menu panel geometry and actions */
    {
        cp_app *a = &app;
        a->menu_open = 1;
        a->menu_side = 0;
        app_mark_full(a);
        ui_render(a);
        CHECK(ui_menu_hit(a, 10, 10) == MI_SWAP, "menu: swap button");
        CHECK(ui_menu_hit(a, MENU_W - 10, 10) == MI_CLOSE, "menu: close button");
        CHECK(ui_menu_hit(a, 20, 170) == MI_L1, "menu: layer 1 row hit");
        CHECK(ui_menu_hit(a, 20, 194) == MI_L2, "menu: layer 2 row hit");
        CHECK(ui_menu_hit(a, 20, 226) == MI_CLEAR, "menu: clear button");
        CHECK(ui_menu_hit(a, 200, 226) == MI_MERGE, "menu: merge button");
        CHECK(ui_menu_hit(a, 20, 390) == MI_PTR, "menu: pointer toggle");
        CHECK(ui_menu_hit(a, 200, 390) == MI_EXIT, "menu: exit button");
        tap(a, 10, 10);
        CHECK(a->menu_side == 1, "menu: SWAP mirrors the panel");
        ui_render(a);
        CHECK(ui_menu_hit(a, 10, 10) == MI_NONE, "menu: swapped panel moved right");
        CHECK(ui_menu_hit(a, SCREEN_W - 10, 10) == MI_CLOSE, "menu: close on the right");
        tap(a, SCREEN_W - 10, 10);
        CHECK(a->menu_open == 0, "menu: close button works");
        a->menu_open = 0;
        app_mark_full(a);
    }

    /* 12 - zoom cycle, pointer and the pixel grid */
    {
        app.ptr_x = 80;
        app.ptr_y = 120;
        app.pan_x = 0;
        app.pan_y = 0;
        app.zoom = 2;
        key(&app, K_EXE);
        CHECK(app.zoom == 3, "zoom: 2x -> 3x");
        CHECK(app.ptr_x == (SCREEN_W / 2 + app.pan_x) / app.zoom,
              "zoom: the pointer follows the screen centre");
        key(&app, K_EXE);
        CHECK(app.zoom == 4, "zoom: 3x -> 4x");
        shot(&app, "07_zoom4.bmp");
        key(&app, K_EXE);
        CHECK(app.zoom == 6, "zoom: 4x -> 6x");
        key(&app, K_EXE);
        CHECK(app.zoom == 8, "zoom: 6x -> 8x");
        shot(&app, "08_zoom8.bmp");
        key(&app, K_EXE);
        CHECK(app.zoom == 2, "zoom: wraps back to 2x");
        app.zoom = 4;
        app.pan_x = 0;
        app.pan_y = 0;
        app.maps_dirty = 1;
        app_invalidate_all(&app);
        app_render_only(&app);
        {
            uint16_t *fb = plat_fb();
            /* at 4x there must be no grid: a canvas pixel is 4x4 solid */
            CHECK(fb[4 * SCREEN_W + 4] == fb[4 * SCREEN_W + 5] &&
                  fb[5 * SCREEN_W + 4] == fb[4 * SCREEN_W + 4],
                  "grid: no grid lines at 4x");
        }
        app.zoom = 8;
        app_invalidate_all(&app);
        app_render_only(&app);
        {
            uint16_t *fb = plat_fb();
            CHECK(fb[3 * SCREEN_W + 0] != fb[3 * SCREEN_W + 1],
                  "grid: 8x draws pixel separators");
        }
        app.zoom = 2;
        app_invalidate_all(&app);
    }

    /* 13 - pan keeps the pointer on the screen centre */
    {
        app.zoom = 8;
        app.pan_x = 100;
        app.pan_y = 100;
        app.ptr_x = 50;
        app.ptr_y = 50;
        key(&app, K_RIGHT);
        CHECK(app.pan_x == 108, "pan: arrow moves the view");
        CHECK(app.ptr_x == (SCREEN_W / 2 + app.pan_x) / 8,
              "pan: pointer re-centres");
        app.zoom = 2;
        app.pan_x = 0;
        app.pan_y = 0;
        app.maps_dirty = 1;
        app_invalidate_all(&app);
    }

    /* 14 - colour screen: RGB bars, slot storage, transparent button */
    {
        app.pal.cur = 0;
        app.pal.edit = 3;
        tap(&app, 300, 490);                     /* COLR */
        CHECK(app.screen == SCREEN_COLOR, "color: screen opened");
        tap(&app, 280, 12);                      /* HSV/RGB */
        CHECK(app.ce.mode == 1, "color: RGB mode");
        tap(&app, 311, 30);                      /* R = 31 */
        tap(&app, 24, 62);                       /* G = 0  */
        tap(&app, 24, 94);                       /* B = 0  */
        CHECK(app.ce.r == 31 && app.ce.g == 0 && app.ce.b == 0,
              "color: RGB channels 0..31");
        shot(&app, "09_color.bmp");
        tap(&app, 240, 484);                     /* OK */
        CHECK(app.screen == SCREEN_MAIN, "color: OK closes");
        CHECK(app.pal.slot[3].col == 0xF800, "color: stored in the edit slot");
        CHECK(app.pal.cur == 3, "color: stored slot is selected");
        tap(&app, 300, 490);
        tap(&app, 50, 310);                      /* TRANS button */
        CHECK(app.ce.a == 0, "color: TRANS picks the transparent colour");
        tap(&app, 240, 484);
        CHECK(app.pal.slot[3].a == 0, "color: transparent stored in the slot");
        app.pal.slot[3].a = 255;
        app.pal.slot[3].col = 0x0000;
        app.pal.cur = 0;
        app.screen = SCREEN_MAIN;
    }

    /* 15 - brush screen */
    {
        tap(&app, 260, 490);                     /* BRSH */
        CHECK(app.screen == SCREEN_BRUSH, "brush: screen opened");
        tap(&app, 8 + 5 * 303 / 15, 72);         /* size -> 6 */
        CHECK(app.size >= 5 && app.size <= 7, "brush: size by tap");
        tap(&app, 8 + 40 * 303 / 100, 233);      /* opacity -> 40 */
        CHECK(app.opacity >= 37 && app.opacity <= 43, "brush: opacity");
        tap(&app, 8 + 30 * 303 / 100, 313);      /* flow -> 30 */
        CHECK(app.flow >= 27 && app.flow <= 33, "brush: flow");
        shot(&app, "10_brush.bmp");
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "brush: EXE closes");
        app.size = 1;
        app.opacity = 100;
        app.flow = 100;
    }

    /* 16 - file dialog: QWERTY layout, caps, save + load */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        app.cv.active = 0;
        app.pal.cur = 0;
        app.size = 8;
        stroke(&app, 100, 100, 100, 100);        /* canvas (50,50) */

        key(&app, K_7);                          /* save */
        CHECK(app.screen == SCREEN_FILE, "file: 7 opens SAVE");
        CHECK(app.file_mode == FILE_SAVE, "file: save mode");
        CHECK(strcmp(app.fname, "cpaint.cpc") == 0, "file: default name");
        shot(&app, "11_file.bmp");
        tap(&app, 16, 80);                       /* QWERTY 'q' */
        CHECK(strcmp(app.fname, "q") == 0, "file: first key replaces the name");
        tap(&app, 304, 120);                     /* caps toggle */
        CHECK(app.file_caps == 1, "file: caps toggled");
        tap(&app, 16, 120);                      /* 'a' -> 'A' */
        CHECK(strcmp(app.fname, "qA") == 0, "file: uppercase while caps is on");
        tap(&app, 304, 120);
        tap(&app, 48, 120);                      /* 's' */
        CHECK(strcmp(app.fname, "qAs") == 0, "file: lowercase again");
        tap(&app, 16, 224);                      /* DEL */
        CHECK(strcmp(app.fname, "qA") == 0, "file: DEL removes a char");
        {
            const char *nm = "abc.cpc";
            size_t k;
            for (k = 0; k < strlen(nm); k++) {
                cp_event e;
                memset(&e, 0, sizeof(e));
                e.type = EV_KEY;
                e.key = K_CHAR;
                e.dir = KEYDIR_DOWN;
                e.ch = nm[k];
                app_event(&app, &e);
            }
        }
        CHECK(strcmp(app.fname, "qAabc.cpc") == 0, "file: physical typing appends");
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "file: OK closes");
        CHECK(app.toast_on == 1, "file: saved toast");
        dismiss(&app);
        {
            plat_file *pf = plat_open("qAabc.cpc");
            CHECK(pf != NULL && plat_size(pf) > 230000, "file: project written");
            if (pf)
                plat_close(pf);
        }

        /* load it back under another name */
        canvas_clear(&app.cv, 0, BG_COLOR);
        CHECK(px(&app, 50, 50) == BG_COLOR, "file: canvas cleared");
        key(&app, K_8);                          /* load */
        CHECK(app.screen == SCREEN_FILE, "file: 8 opens LOAD");
        strcpy(app.fname, "qAabc.cpc");
        key(&app, K_EXE);
        CHECK(app.toast_on == 1, "file: load toast");
        dismiss(&app);
        CHECK(px(&app, 50, 50) == 0x0000, "file: project loaded back");
        CHECK(app.screen == SCREEN_MAIN, "file: back on the canvas");

        /* export */
        key(&app, K_9);
        CHECK(app.screen == SCREEN_FILE, "file: 9 opens BMP export");
        CHECK(app.file_mode == FILE_BMP, "file: bmp mode");
        strcpy(app.fname, "test.bmp");
        key(&app, K_EXE);
        dismiss(&app);
        {
            FILE *f = fopen("tests/out/test.bmp", "rb");
            unsigned char h[34];
            CHECK(f != NULL, "bmp export: file exists");
            if (f) {
                CHECK(fread(h, 1, 34, f) == 34, "bmp export: header readable");
                CHECK(h[0] == 'B' && h[1] == 'M', "bmp export: magic");
                CHECK(h[28] == 24, "bmp export: 24 bpp");
                fclose(f);
            }
        }
    }

    /* 17 - BMP import: many formats, big files, top-down rows */
    {
        static const struct {
            const char *name;
            int w, h, bpp, topdown;
        } cases[] = {
            { "b24.bmp", 160, 240, 24, 0 },
            { "b24td.bmp", 160, 240, 24, 1 },
            { "b32.bmp", 160, 240, 32, 1 },
            { "b8.bmp", 160, 240, 8, 0 },
            { "b16.bmp", 160, 240, 16, 0 },
            { "b24big.bmp", 800, 600, 24, 0 },
            { "b24odd.bmp", 37, 21, 24, 1 }
        };
        int k;

        for (k = 0; k < (int)(sizeof(cases) / sizeof(cases[0])); k++) {
            char path[128];
            int rc;
            char msg[80];

            snprintf(path, sizeof(path), "tests/out/%s", cases[k].name);
            mk_bmp_test(path, cases[k].w, cases[k].h, cases[k].bpp, cases[k].topdown);
            canvas_clear(&app.cv, 0, BG_COLOR);
            app.cv.active = 0;
            app.vis[0] = 1;
            app.vis[1] = 1;
            rc = app_load_bmp(&app, cases[k].name);
            snprintf(msg, sizeof(msg), "bmp import: %s (%dbpp%s) loads",
                     cases[k].name, cases[k].bpp,
                     cases[k].topdown ? ", top-down" : "");
            CHECK(rc == 0, msg);
            CHECK(px(&app, 0, 0) == 0xF800, "bmp import: red corner stays top-left");
            {
                uint16_t want = (cases[k].bpp == 16) ? 0x07C0 : 0x07E0;
                CHECK(px(&app, 80, 120) == want, "bmp import: green body");
            }
        }
        CHECK(app_load_bmp(&app, "nope.bmp") == BMP_EOPEN,
              "bmp import: missing file reports an error");
    }

    /* 18 - two alpha layers composite correctly */
    {
        canvas_clear(&app.cv, 0, 0xF800);        /* red paper */
        canvas_blank(&app.cv, 1);
        app.cv.active = 1;
        app.vis[0] = 1;
        app.vis[1] = 1;
        app.pal.cur = 0;                         /* black */
        app.size = 16;
        app.opacity = 50;
        app.flow = 100;
        stroke(&app, 80, 80, 80, 80);
        {
            int r = (px(&app, 40, 40) >> 11) & 0x1F;
            int g = (px(&app, 40, 40) >> 5) & 0x3F;
            CHECK(r >= 12 && r <= 19, "alpha: 50% black over red keeps red");
            CHECK(g == 0, "alpha: no green is invented over red paper");
        }
        app.opacity = 100;
        app.vis[1] = 0;
        CHECK(px(&app, 40, 40) == 0xF800, "alpha: hiding layer 2 shows layer 1");
        app.vis[1] = 1;
        shot(&app, "12_alpha.bmp");
        app.cv.active = 0;
        app.vis[0] = 1;
        app.vis[1] = 1;
        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
    }

    /* 19 - the config only remembers colours */
    {
        cp_app b;

        app.pal.slot[4].col = 0xF81F;
        app.pal.slot[4].a = 255;
        app.pal.cur = 4;
        app.zoom = 8;
        app.size = 9;
        app.opacity = 33;
        CHECK(app_save_config(&app) == 0, "config: saved");
        app_dispose(&app);
        if (app_init(&b) != 0) {
            printf("FATAL: second init failed\n");
            return 1;
        }
        CHECK(b.pal.slot[4].col == 0xF81F, "config: user colour restored");
        CHECK(b.pal.cur == 4, "config: selected slot restored");
        CHECK(b.zoom == 2, "config: zoom is NOT restored");
        CHECK(b.size == 1 && b.opacity == 100, "config: brush is NOT restored");
        CHECK(b.cv.active == 0, "config: layer 1 again");
        app = b;
        app.menu_open = 0;
        app_invalidate_all(&app);
    }

    /* 20 - a project load refreshes the screen by itself */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        app.pal.cur = 0;
        app.size = 8;
        app_tool_select(&app, TOOL_PENCIL);
        stroke(&app, 100, 100, 100, 100);
        CHECK(app_save_project(&app, "refresh.cpc") == 0, "refresh: saved");
        canvas_clear(&app.cv, 0, BG_COLOR);
        app_invalidate_all(&app);
        app_render_only(&app);
        CHECK(app_load_project(&app, "refresh.cpc") == 0, "refresh: loaded");
        app_invalidate_all(&app);
        app_render_only(&app);
        CHECK(px(&app, 50, 50) == 0x0000, "refresh: pixels are back");
        {
            uint16_t *fb = plat_fb();
            /* 2x, pan 0: canvas (50,50) -> screen (100,100) */
            CHECK(fb[100 * SCREEN_W + 100] == 0x0000,
                  "refresh: the framebuffer shows the loaded project");
        }
    }

    /* 21 - keys that changed */
    {
        app.screen = SCREEN_MAIN;
        app.menu_open = 0;
        app.cv.active = 0;
        key(&app, K_EQUALS);
        CHECK(app.cv.active == 1, "keys: '=' switches layers");
        key(&app, K_EQUALS);
        CHECK(app.cv.active == 0, "keys: '=' switches back");
        key(&app, K_X);
        CHECK(app.vis[0] == 0, "keys: 'x' hides");
        key(&app, K_X);
        CHECK(app.vis[0] == 1, "keys: 'x' shows again");
        key(&app, K_6);
        CHECK(app.tool == TOOL_PAN, "keys: 6 is PAN");
        key(&app, K_5);
        CHECK(app.tool == TOOL_SELECT, "keys: 5 is the selection tool");
        key(&app, K_1);
        app.rep_key = K_RIGHT;
        app.rep_ticks = 5;
        app_repeat(&app, K_RIGHT);
        CHECK(app.rep_key == K_RIGHT, "keys: auto-repeat keeps the key armed");
        key_up(&app, K_RIGHT);
        CHECK(app.rep_key == -1, "keys: release disarms the repeat");
        key(&app, K_0);
        CHECK(app.menu_open == 1, "keys: 0 opens the menu");
        key(&app, K_0);
        CHECK(app.menu_open == 0, "keys: 0 closes it");
        app.quit = 0;
    }

    /* 22 - a fast stroke is recorded completely and drawn round */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 1;                       /* test on the empty layer */
        app.vis[0] = 1;
        app.vis[1] = 1;
        app.pal.cur = 0;
        app.size = 3;
        app.opacity = 100;
        app.flow = 100;
        app_tool_select(&app, TOOL_PENCIL);

        touch(&app, KEYDIR_DOWN, 40, 40);        /* canvas (20,20)   */
        touch(&app, KEYDIR_HELD, 200, 40);       /* canvas (100,20)  */
        touch(&app, KEYDIR_HELD, 200, 300);      /* canvas (100,150) */
        touch(&app, KEYDIR_UP, 200, 300);
        CHECK(app_pending(&app), "smooth: samples are queued, not lost");
        pump(&app);
        CHECK(app.traj_n == 0 && !app.stroke_ended, "smooth: queue drained");
        CHECK(va(&app, 1, 20, 20) == 255, "smooth: stroke start painted");
        CHECK(va(&app, 1, 100, 150) == 255, "smooth: stroke end painted");
        CHECK(va(&app, 1, 100, 20) == 0, "smooth: the sharp corner is rounded off");
        CHECK(va(&app, 1, 90, 36) == 255, "smooth: the curve cuts through the corner");
        CHECK(app.undo.n > 0, "smooth: the stroke is one undo step");

        app.zoom = 8;
        app.pan_x = 85 * 8 - 160;
        app.pan_y = 50 * 8 - 240;
        if (app.pan_x < 0) app.pan_x = 0;
        if (app.pan_y < 0) app.pan_y = 0;
        app.maps_dirty = 1;
        app_invalidate_all(&app);
        shot(&app, "13_smooth.bmp");
        app.zoom = 2;
        app.pan_x = 0;
        app.pan_y = 0;
        app.maps_dirty = 1;
        app_invalidate_all(&app);
    }

    /* 23 - the selection bar is on screen while a box is active */
    {
        app_tool_select(&app, TOOL_SELECT);
        stroke(&app, 60, 60, 200, 200);
        CHECK(app.sel_state == SEL_READY, "selbar: box ready");
        shot(&app, "14_selbar.bmp");
        CHECK(ui_sel_hit(10, 460) == SB_MOVE, "selbar: MOVE hit");
        CHECK(ui_sel_hit(100, 460) == SB_CUT, "selbar: CUT hit");
        CHECK(ui_sel_hit(300, 460) == SB_DONE, "selbar: DONE hit");
        tap(&app, 300, 465);                     /* DONE */
        CHECK(app.sel_state == SEL_NONE, "selbar: tap closes the selection");
        app_tool_select(&app, TOOL_PENCIL);
    }

    /* 24 - a brush stroke only repaints and pushes its own rectangle */
    {
        int px0, py0, px1, py1;

        canvas_clear(&app.cv, 0, BG_COLOR);
        app.menu_open = 0;
        app.sel_state = SEL_NONE;
        app.zoom = 2;
        app.pan_x = 0;
        app.pan_y = 0;
        app.maps_dirty = 1;
        app_tool_select(&app, TOOL_PENCIL);
        app.size = 3;
        app.pal.cur = 0;
        app.opacity = 100;
        app.flow = 100;
        app_invalidate_all(&app);
        app_render(&app);              /* settle everything, full present */
        app.dirty = 0;
        app.full_dirty = 0;
        app.rect_valid = 0;

        touch(&app, KEYDIR_DOWN, 200, 200);
        touch(&app, KEYDIR_HELD, 210, 210);
        touch(&app, KEYDIR_UP, 210, 210);
        pump(&app);
        app_render(&app);
        host_last_present(&px0, &py0, &px1, &py1);
        CHECK(px1 - px0 < 80 && py1 - py0 < 80,
              "present: a stamp pushes a small rectangle");
        CHECK(px0 > 100 && py0 > 100,
              "present: the rectangle is where the stroke is");
        CHECK(px1 - px0 > 0 && py1 - py0 > 0, "present: rectangle not empty");

        /* the toolbar is its own strip, no full screen redraw */
        app_tool_select(&app, TOOL_ERASER);
        app_render(&app);
        host_last_present(&px0, &py0, &px1, &py1);
        CHECK(py0 >= VIEW_H && py0 < SCREEN_H, "present: tool change is bar only");
        CHECK(px1 - px0 == SCREEN_W, "present: the bar strip is pushed whole");

        /* a full redraw still covers everything */
        app_invalidate_all(&app);
        app_render(&app);
        host_last_present(&px0, &py0, &px1, &py1);
        CHECK(px0 == 0 && py0 == 0 && px1 == SCREEN_W && py1 == SCREEN_H,
              "present: full redraw pushes the whole screen");
        app_tool_select(&app, TOOL_PENCIL);
    }

    app_dispose(&app);

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
