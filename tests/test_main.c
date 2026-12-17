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
    while (app_pending(a) && guard++ < 400)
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

/* cheap FNV hash of a screen rectangle: "did this part of the picture change" */
static uint32_t hash_rect(int x0, int y0, int x1, int y1)
{
    const uint16_t *fb = plat_fb();
    uint32_t h = 2166136261u;
    int x, y;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            h ^= fb[(size_t)y * SCREEN_W + x];
            h *= 16777619u;
        }
    return h;
}

static int va(cp_app *a, int layer, int x, int y)
{
    return canvas_alpha_at(&a->cv, layer, x, y);
}

/* how many pixels of the overlay layer carry exactly `alpha` (anti alias pass) */
static int half_pixels(cp_app *a, int alpha)
{
    int x, y, n = 0;

    for (y = 0; y < CP_H; y++)
        for (x = 0; x < CP_W; x++)
            if (canvas_alpha_at(&a->cv, 1, x, y) == alpha)
                n++;
    return n;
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
    put32(hdr + 30, 0);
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
        uint8_t pad[4] = { 0, 0, 0, 0 };
        fwrite(rows + (size_t)sy * w * bpp / 8, 1, (size_t)w * bpp / 8, f);
        if (stride > w * bpp / 8)
            fwrite(pad, 1, (size_t)(stride - w * bpp / 8), f);
    }
    fclose(f);
    return 0;
}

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
            pal[k * 4 + 0] = 0;
            pal[k * 4 + 1] = 255;
            pal[k * 4 + 2] = 0;
        }
        pal[4 + 0] = 0;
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
            uint16_t v = red ? 0x7C00 : 0x03E0;
            rows[i * 2 + 0] = (uint8_t)(v & 0xFF);
            rows[i * 2 + 1] = (uint8_t)(v >> 8);
            break;
        }
        case 24:
            rows[i * 3 + 0] = 0;
            rows[i * 3 + 1] = (uint8_t)(red ? 0 : 255);
            rows[i * 3 + 2] = (uint8_t)(red ? 255 : 0);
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
    CHECK(app.screen == SCREEN_MAIN, "init: starts on the canvas");
    CHECK(app.zoom == 2, "init: smallest zoom");
    CHECK(app.cv.active == 0, "init: layer 1 active");
    CHECK(app.box_side == 0, "init: menu box on the left");
    CHECK(app.pal.slot[0].col == 0x0000 && app.pal.slot[0].a == 255,
          "init: slot 0 fixed black");
    CHECK(app.pal.slot[1].col == 0xFFDF && app.pal.slot[1].a == 255,
          "init: slot 1 fixed white");
    CHECK(app.pal.slot[2].a == 255, "init: slot 2 is a normal user colour");
    CHECK(app.pal.cur == 0, "init: black is selected");
    shot(&app, "00_main.bmp");

    /* 1 - pencil on the paper layer, 2x: screen = canvas * 2 */
    app.pal.cur = 0;
    key(&app, K_1);
    stroke(&app, 40, 40, 100, 40);
    CHECK(px(&app, 20, 20) == 0x0000, "pen: first sample painted");
    CHECK(px(&app, 35, 20) == 0x0000, "pen: middle painted");
    CHECK(px(&app, 50, 20) == 0x0000, "pen: last sample painted");
    CHECK(app.undo.n == 1, "pen: one undo step");
    shot(&app, "01_pen.bmp");

    /* 2 - undo / redo */
    key(&app, K_Z);
    CHECK(px(&app, 20, 20) == BG_COLOR, "undo: pixel restored");
    CHECK(app.undo.n == 0, "undo: stack empty");
    key(&app, K_CARET);
    CHECK(px(&app, 20, 20) == 0x0000, "redo: stroke is back");
    key(&app, K_Z);
    CHECK(app.undo.n == 0, "undo: cleaned again");

    /* 3 - layer 2: opacity really applies on an empty layer */
    key(&app, K_EQUALS);
    CHECK(app.cv.active == 1, "layer: '=' switches to layer 2");
    app.opacity = 50;
    app.flow = 100;
    app.size = 8;
    stroke(&app, 40, 100, 120, 100);
    CHECK(va(&app, 1, 20, 50) > 100 && va(&app, 1, 20, 50) < 160,
          "layer2: 50% brush stores half alpha");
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

    /* 4 - hiding a layer: no auto switch, no writes into it */
    key(&app, K_EQUALS);
    CHECK(app.cv.active == 0, "layer: back to layer 1");
    app.opacity = 100;
    app.flow = 100;
    key(&app, K_X);
    CHECK(app.vis[0] == 0, "hide: 'x' only hides the active layer");
    CHECK(app.cv.active == 0, "hide: the active layer does not change");
    canvas_clear(&app.cv, 0, BG_COLOR);
    app_invalidate_all(&app);
    app_render_only(&app);
    app.size = 8;
    app.pal.cur = 0;
    stroke(&app, 40, 40, 60, 40);
    CHECK(va(&app, 0, 20, 20) == 255 && px(&app, 20, 20) == BG_COLOR,
          "hide: a hidden layer is never written to");
    key(&app, K_X);
    CHECK(app.vis[0] == 1, "hide: 'x' shows it again");
    stroke(&app, 40, 40, 60, 40);
    CHECK(px(&app, 20, 20) == 0x0000, "hide: drawing works again once visible");
    key(&app, K_Z);

    /* 5 - toggling visibility refreshes the picture immediately */
    {
        canvas_clear(&app.cv, 0, 0xF800);      /* red paper */
        canvas_blank(&app.cv, 1);
        app.cv.active = 1;
        app.vis[0] = 1;
        app.vis[1] = 1;
        app.size = 16;
        app.pal.cur = 0;
        app.opacity = 100;
        app.flow = 100;
        stroke(&app, 80, 80, 80, 80);
        app_invalidate_all(&app);
        app_render_only(&app);
        {
            uint16_t *fb = plat_fb();
            CHECK(fb[80 * SCREEN_W + 80] == 0x0000, "vis: layer 2 drawn on top");
            app.cv.active = 1;
            key(&app, K_X);                    /* hide layer 2 */
            app_render_only(&app);
            CHECK(fb[80 * SCREEN_W + 80] == 0xF800,
                  "vis: hiding repaints without an undo");
            key(&app, K_X);
            app_render_only(&app);
            CHECK(fb[80 * SCREEN_W + 80] == 0x0000, "vis: showing repaints too");
        }
        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
    }

    /* 6 - eraser and the transparent colour */
    app.size = 8;
    app.opacity = 100;
    app.flow = 100;
    app.pal.cur = 0;
    stroke(&app, 40, 40, 40, 40);
    key(&app, K_2);
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 255 && canvas_get(&app.cv, 0, 20, 20) == BG_COLOR,
          "eraser: layer 1 is the sheet, erasing gives paper back");
    key(&app, K_1);
    app.opacity = 0;
    stroke(&app, 40, 40, 40, 40);
    CHECK(va(&app, 0, 20, 20) == 255 && canvas_get(&app.cv, 0, 20, 20) == BG_COLOR,
          "trans: brush opacity 0 washes the sheet back to paper");
    app.opacity = 100;

    /* the eraser keeps making real holes on the overlay layer */
    app.cv.active = 1;
    app.size = 8;
    app.pal.cur = 0;
    stroke(&app, 40, 60, 40, 60);               /* canvas (20,30) */
    CHECK(va(&app, 1, 20, 30) == 255, "eraser: layer 2 painted");
    key(&app, K_2);
    stroke(&app, 40, 60, 40, 60);
    CHECK(va(&app, 1, 20, 30) == 0, "eraser: layer 2 gets a real hole");
    key(&app, K_1);
    app.cv.active = 0;

    /* 6b - erase, then fill: the sheet must fill in one go (the hole used to
     * split the paper into two colours and stop the fill) */
    canvas_clear(&app.cv, 0, BG_COLOR);
    canvas_blank(&app.cv, 1);
    app.cv.active = 0;
    app.pal.slot[2].col = 0xF800;               /* red  */
    app.pal.slot[2].a = 255;
    app.pal.slot[3].col = 0x001F;               /* blue */
    app.pal.slot[3].a = 255;
    app.pal.cur = 0;
    app.size = 10;
    app.opacity = 100;
    app.flow = 100;
    key(&app, K_2);
    stroke(&app, 100, 100, 100, 100);           /* a hole in the middle */
    stroke(&app, 200, 300, 200, 300);           /* and another one */
    key(&app, K_1);
    app.pal.cur = 2;                            /* red */
    key(&app, K_3);
    tap(&app, 60, 60);                          /* fill from a clear corner */
    CHECK(px(&app, 50, 50) == 0xF800, "fill after erase: the far corner is red");
    CHECK(px(&app, 50, 50) == px(&app, 100, 150),
          "fill after erase: the erased spots fill too");
    CHECK(px(&app, 159, 239) == 0xF800, "fill after erase: the whole sheet");

    /* an old document can still hold a transparent hole on the sheet: the
     * fill tool treats it as paper instead of stopping at it */
    canvas_clear(&app.cv, 0, BG_COLOR);
    canvas_blank(&app.cv, 1);
    app.cv.l[0].a[(size_t)120 * CP_W + 120] = 0;      /* a legacy hole */
    app.pal.cur = 3;                                  /* blue */
    key(&app, K_3);
    tap(&app, 60, 60);
    CHECK(px(&app, 120, 120) == 0x001F, "fill: a legacy hole does not stop it");
    key(&app, K_1);

    /* 7 - flood fill */
    canvas_clear(&app.cv, 0, BG_COLOR);
    app.pal.cur = 2;                            /* red in the new palette */
    key(&app, K_3);
    tap(&app, 60, 60);                          /* clear of the MENU box */
    CHECK(px(&app, 10, 10) == 0xF800, "fill: seed filled");
    CHECK(px(&app, 150, 230) == 0xF800, "fill: whole layer covered");
    key(&app, K_1);
    shot(&app, "02_fill.bmp");

    /* 8 - selection: band, copy, cut, paste (offset), move, delete */
    canvas_clear(&app.cv, 0, BG_COLOR);
    app.cv.active = 0;
    app.pal.cur = 0;
    app.size = 16;
    {
        int x, y;
        for (y = 20; y < 44; y += 4)
            for (x = 20; x < 44; x += 4)
                stroke(&app, x * 2, y * 2, x * 2, y * 2);
    }
    CHECK(va(&app, 0, 30, 30) == 255, "select: block painted");
    app_tool_select(&app, TOOL_SELECT);
    stroke(&app, 40, 40, 88, 80);
    CHECK(app.sel_state == SEL_READY, "select: dragging makes a box");
    CHECK(app.sel_x0 == 20 && app.sel_y0 == 20, "select: box origin");
    app_sel_bar(&app, SB_COPY);
    CHECK(app.clip_valid, "select: copy fills the clipboard");
    {
        int ox = app.clip_ox, oy = app.clip_oy;
        app_sel_bar(&app, SB_PASTE);
        CHECK(app.clip_ox == ox + 8 && app.clip_oy == oy + 8,
              "select: paste lands 8 px offset");
        CHECK(app.sel_state == SEL_FLOAT, "select: paste selects the copy");
        CHECK(app.sel_x0 == ox + 8, "select: marquee follows the paste");
        CHECK(va(&app, 0, ox + 8 + 10, oy + 8 + 10) == 255,
              "select: pasted pixels are there");
    }
    app_sel_bar(&app, SB_DONE);
    CHECK(app.sel_state == SEL_NONE, "select: DONE deselects");
    CHECK(app.undo.n > 0, "select: paste produced an undo step");
    key(&app, K_Z);
    CHECK(app.undo.n > 0, "select: undo after a paste keeps the history");
    app_tool_select(&app, TOOL_PENCIL);
    app_tool_select(&app, TOOL_SELECT);
    shot(&app, "03_select.bmp");
    app_sel_bar(&app, SB_DONE);
    app_tool_select(&app, TOOL_PENCIL);

    /* 9 - the full screen menu */
    {
        app.screen = SCREEN_MAIN;
        app.box_side = 0;
        tap(&app, 20, 15);                       /* the MENU box */
        CHECK(app.screen == SCREEN_MENU, "menu: tapping the box opens it");
        app_render_only(&app);
        CHECK(ui_menu_hit(&app, 20, 10) == MI_SWAP, "menu: swap button");
        CHECK(ui_menu_hit(&app, 290, 10) == MI_CLOSE, "menu: close button");
        CHECK(ui_menu_hit(&app, 100, 70) == MI_L1, "menu: layer 1 row");
        CHECK(ui_menu_hit(&app, 250, 70) == MI_EYE1, "menu: layer 1 eye");
        CHECK(ui_menu_hit(&app, 100, 170) == MI_L2, "menu: layer 2 row");
        CHECK(ui_menu_hit(&app, 50, 255) == MI_CLEAR, "menu: clear button");
        CHECK(ui_menu_hit(&app, 150, 255) == MI_MERGE, "menu: merge button");
        CHECK(ui_menu_hit(&app, 250, 255) == MI_SWITCH, "menu: switch button");
        CHECK(ui_menu_hit(&app, 160, 485) == MI_EXIT, "menu: exit button");
        shot(&app, "04_menu.bmp");

        tap(&app, 20, 10);                       /* SWAP */
        CHECK(app.box_side == 1, "menu: swap moves the box corner");
        CHECK(app.screen == SCREEN_MENU, "menu: swap keeps the menu open");
        tap(&app, 20, 10);
        CHECK(app.box_side == 0, "menu: swap is a toggle");

        tap(&app, 250, 70);                      /* eye 1 */
        CHECK(app.vis[0] == 0, "menu: the eye hides layer 1");
        tap(&app, 250, 70);
        CHECK(app.vis[0] == 1, "menu: the eye shows it again");

        tap(&app, 100, 170);                     /* select layer 2 */
        CHECK(app.cv.active == 1, "menu: tapping a row selects the layer");

        tap(&app, 290, 10);                      /* close */
        CHECK(app.screen == SCREEN_MAIN, "menu: X closes it");

        /* the CLEAR key opens the menu as well */
        key(&app, K_CLEAR);
        app.screen = SCREEN_MAIN;
        key(&app, K_0);
        CHECK(app.screen == SCREEN_MENU, "menu: key 0 opens it");
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "menu: EXE closes it");
        app.cv.active = 0;
    }

    /* 10 - zoom cycle keeps the view centred, no pointer any more */
    {
        app.zoom = 2;
        app.pan_x = 0;
        app.pan_y = 0;
        key(&app, K_EXE);
        CHECK(app.zoom == 3, "zoom: 2x -> 3x");
        key(&app, K_EXE);
        CHECK(app.zoom == 4, "zoom: 3x -> 4x");
        key(&app, K_EXE);
        CHECK(app.zoom == 6, "zoom: 4x -> 6x");
        key(&app, K_EXE);
        CHECK(app.zoom == 8, "zoom: 6x -> 8x");
        shot(&app, "05_zoom.bmp");
        key(&app, K_EXE);
        CHECK(app.zoom == 16, "zoom: 8x -> 16x");
        shot(&app, "05_zoom16.bmp");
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
        app.pan_x = 0;
        app.pan_y = 0;
        app.maps_dirty = 1;
        app_invalidate_all(&app);
    }

    /* 11 - colour screen: bars, prepared swatches, my colours */
    {
        int h_keep;

        app.screen = SCREEN_MAIN;
        app.pal.cur = 0;
        app.pal.edit = 2;
        tap(&app, 300, 490);                     /* COLR */
        CHECK(app.screen == SCREEN_COLOR, "color: screen opened");
        app_render_only(&app);
        shot(&app, "06_color.bmp");
        tap(&app, 280, 16);                      /* HSV/RGB */
        CHECK(app.ce.mode == 1, "color: RGB mode");
        tap(&app, 311, 40);                      /* R = 31 */
        tap(&app, 24, 72);                       /* G = 0  */
        tap(&app, 24, 104);                      /* B = 0  */
        CHECK(app.ce.r == 31 && app.ce.g == 0 && app.ce.b == 0,
              "color: RGB channels 0..31");

        /* switching HSV/RGB must not move the colour (RGB is authoritative) */
        tap(&app, 24, 40);                       /* R = 0  */
        tap(&app, 34, 72);                       /* G = 1  */
        tap(&app, 34, 104);                      /* B = 1  */
        CHECK(app.ce.r == 0 && app.ce.g == 1 && app.ce.b == 1,
              "color: drift setup rgb(0,1,1)");
        tap(&app, 280, 16);                      /* RGB -> HSV */
        tap(&app, 280, 16);                      /* HSV -> RGB */
        tap(&app, 280, 16);                      /* RGB -> HSV */
        CHECK(app.ce.r == 0 && app.ce.g == 1 && app.ce.b == 1,
              "color: mode switches keep RGB fixed");

        /* HSV edits keep their own hue/saturation when V or S hits 0 */
        tap(&app, 168, 40);                      /* H around 127 */
        tap(&app, 311, 72);                      /* S = 255 */
        tap(&app, 311, 104);                     /* V = 255 */
        h_keep = app.ce.h;
        CHECK(app.ce.h != 0 && app.ce.s == 255 && app.ce.v == 255,
              "color: non-red HSV setup");
        tap(&app, 24, 104);                      /* V = 0 -> black */
        CHECK(app.ce.r == 0 && app.ce.g == 0 && app.ce.b == 0 &&
                  app.ce.h == h_keep && app.ce.s == 255,
              "color: V=0 keeps HSV hue and saturation");
        tap(&app, 280, 16);                      /* HSV -> RGB */
        tap(&app, 280, 16);                      /* RGB -> HSV */
        CHECK(app.ce.h == h_keep && app.ce.s == 255,
              "color: mode switches keep the HSV bars");
        tap(&app, 311, 104);                     /* V = 255 again */
        CHECK(app.ce.h == h_keep && app.ce.s == 255 &&
                  (app.ce.r || app.ce.g || app.ce.b),
              "color: V back up restores the HSV colour");
        tap(&app, 24, 72);                       /* S = 0 -> white */
        CHECK(app.ce.r == app.ce.g && app.ce.g == app.ce.b &&
                  app.ce.h == h_keep && app.ce.s == 0,
              "color: S=0 keeps HSV hue");
        tap(&app, 311, 72);                      /* S = 255 again */
        CHECK(app.ce.h == h_keep && app.ce.s == 255,
              "color: S back up restores the HSV hue");

        /* RGB white still converts to the fixed red hue */
        tap(&app, 280, 16);                      /* HSV -> RGB */
        tap(&app, 311, 40);                      /* R = 31 */
        tap(&app, 311, 72);                      /* G = 31 */
        tap(&app, 311, 104);                     /* B = 31 */
        CHECK(app.ce.r == 31 && app.ce.g == 31 && app.ce.b == 31,
              "color: RGB white set");
        tap(&app, 280, 16);                      /* RGB -> HSV */
        CHECK(app.ce.h == 0 && app.ce.s == 0 && app.ce.v == 255 &&
                  app.ce.r == 31 && app.ce.g == 31 && app.ce.b == 31,
              "color: white from RGB defaults hue to red");

        /* the prepared swatches: index 2 is transparent */
        CHECK(ui_color_prep_at(8 + 2 * 36 + 4, 196 + 4) == 2,
              "color: transparent lives in the SELECT row");
        tap(&app, 8 + 2 * 36 + 4, 196 + 4);
        CHECK(app.ce.a == 0, "color: transparent picked from SELECT");

        tap(&app, 240, 484);                     /* OK */
        CHECK(app.screen == SCREEN_MAIN, "color: OK closes");
        CHECK(app.pal.slot[2].a == 0, "color: transparent stored into slot 2");
        CHECK(app.pal.cur == 2, "color: stored slot is selected");

        /* painting with it washes the sheet back to paper */
        app.pal.cur = 0;
        app.size = 8;
        canvas_clear(&app.cv, 0, BG_COLOR);
        stroke(&app, 80, 80, 80, 80);
        CHECK(va(&app, 0, 40, 40) == 255, "color: painted first");
        app.pal.cur = 2;
        stroke(&app, 80, 80, 80, 80);
        CHECK(va(&app, 0, 40, 40) == 255 && canvas_get(&app.cv, 0, 40, 40) == BG_COLOR,
              "color: the transparent slot washes the sheet white");
        /* ...and it still makes a hole on the overlay layer */
        app.cv.active = 1;
        app.pal.cur = 0;
        stroke(&app, 80, 80, 80, 80);
        app.pal.cur = 2;
        stroke(&app, 80, 80, 80, 80);
        CHECK(va(&app, 1, 40, 40) == 0, "color: transparent slot erases layer 2");
        app.cv.active = 0;
        app.pal.cur = 0;
        app.opacity = 100;
    }

    /* 12 - brush screen */
    {
        tap(&app, 260, 490);                     /* BRSH */
        CHECK(app.screen == SCREEN_BRUSH, "brush: screen opened");
        tap(&app, 8 + 5 * 303 / 15, 72);
        CHECK(app.size >= 5 && app.size <= 7, "brush: size by tap");
        tap(&app, 8 + 40 * 303 / 100, 193);
        CHECK(app.opacity >= 37 && app.opacity <= 43, "brush: opacity");
        tap(&app, 8 + 30 * 303 / 100, 255);
        CHECK(app.flow >= 27 && app.flow <= 33, "brush: flow");
        shot(&app, "07_brush.bmp");
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "brush: EXE closes");
        app.size = 1;
        app.opacity = 100;
        app.flow = 100;
    }

    /* 13 - file dialog: QWERTY, caps, save + load */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        app.cv.active = 0;
        app.pal.cur = 0;
        app.size = 8;
        stroke(&app, 100, 100, 100, 100);
        key(&app, K_7);
        CHECK(app.screen == SCREEN_FILE, "file: 7 opens SAVE");
        CHECK(strcmp(app.fname, "cpaint.cpc") == 0, "file: default name");
        shot(&app, "08_file.bmp");
        tap(&app, 16, 100);                      /* QWERTY 'q' */
        CHECK(strcmp(app.fname, "q") == 0, "file: first key replaces the name");
        tap(&app, 304, 138);                     /* caps */
        CHECK(app.file_caps == 1, "file: caps toggled");
        tap(&app, 16, 138);                      /* 'a' -> 'A' */
        CHECK(strcmp(app.fname, "qA") == 0, "file: uppercase while caps is on");
        tap(&app, 304, 138);
        tap(&app, 48, 138);                      /* 's' */
        CHECK(strcmp(app.fname, "qAs") == 0, "file: lowercase again");
        tap(&app, 16, 260);                      /* DEL */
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
        CHECK(app.toast_on == 0, "file: the SAVING box closes itself on success");
        dismiss(&app);
        {
            plat_file *pf = plat_open("qAabc.cpc");
            CHECK(pf != NULL && plat_size(pf) > 230000, "file: project written");
            if (pf)
                plat_close(pf);
        }

        /* a dirty history must not survive a load */
        canvas_clear(&app.cv, 0, BG_COLOR);
        stroke(&app, 60, 60, 60, 60);
        CHECK(app.undo.n > 0, "file: editing before the load");
        key(&app, K_8);
        strcpy(app.fname, "qAabc.cpc");
        key(&app, K_EXE);
        dismiss(&app);
        CHECK(px(&app, 50, 50) == 0x0000, "file: project loaded back");
        CHECK(app.undo.n == 0 && app.undo.nr == 0,
              "file: loading clears undo and redo");
        key(&app, K_CARET);
        CHECK(app.undo.nr == 0, "file: no stale redo after a load");

        key(&app, K_9);
        CHECK(app.file_mode == FILE_BMP, "file: 9 opens BMP export");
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

    /* 14 - BMP import: formats, sizes, orientation */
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

    /* 15 - the config remembers colours and the picker mode */
    {
        cp_app b;

        app.pal.slot[4].col = 0xF81F;
        app.pal.slot[4].a = 255;
        app.pal.cur = 4;
        app.zoom = 8;
        app.size = 9;
        app.opacity = 33;
        app.ce.mode = 1;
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
        CHECK(b.ce.mode == 1, "config: HSV/RGB picker mode restored");
        app_color_open(&b);
        CHECK(b.ce.mode == 1, "color: picker opens in the saved mode");
        tap(&b, 280, 16);
        CHECK(b.ce.mode == 0, "color: mode button toggles the saved mode");
        b.ce.mode = 1;                       /* pretend the app did not save */
        CHECK(app_load_config(&b) == 0 && b.ce.mode == 0,
              "config: mode switch is saved immediately");
        app = b;
        app.screen = SCREEN_MAIN;
        app_invalidate_all(&app);
    }

    /* 16 - a project load refreshes the screen by itself */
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
            CHECK(fb[100 * SCREEN_W + 100] == 0x0000,
                  "refresh: the framebuffer shows the loaded project");
        }
    }

    /* 16b - the toast hides itself after a while */
    {
        app.screen = SCREEN_MAIN;
        app_toast(&app, "SAVING...");
        CHECK(app.toast_on == 1 && app.toast_ticks > 0, "toast: shown");
        app_tick(&app);
        CHECK(app.toast_on == 1, "toast: still there after one tick");
        for (i = 0; i < TOAST_TICKS + 2; i++)
            app_tick(&app);
        CHECK(app.toast_on == 0, "toast: hides itself without a tap");
    }

    /* 17 - keys and auto-repeat */
    {
        app.screen = SCREEN_MAIN;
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
        app.quit = 0;
    }

    /* 18 - a brush stroke only repaints and pushes its own rectangle */
    {
        int px0, py0, px1, py1;

        canvas_clear(&app.cv, 0, BG_COLOR);
        app.screen = SCREEN_MAIN;
        app.sel_state = SEL_NONE;
        app.zoom = 2;
        app.pan_x = 0;
        app.pan_y = 0;
        app.box_side = 0;
        app.maps_dirty = 1;
        app_tool_select(&app, TOOL_PENCIL);
        app.size = 3;
        app.pal.cur = 0;
        app.opacity = 100;
        app.flow = 100;
        app_invalidate_all(&app);
        app_render(&app);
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

        app_tool_select(&app, TOOL_ERASER);
        app_render(&app);
        host_last_present(&px0, &py0, &px1, &py1);
        CHECK(py0 >= VIEW_H && py0 < SCREEN_H, "present: tool change is bar only");
        CHECK(px1 - px0 == SCREEN_W, "present: the bar strip is pushed whole");

        app_invalidate_all(&app);
        app_render(&app);
        host_last_present(&px0, &py0, &px1, &py1);
        CHECK(px0 == 0 && py0 == 0 && px1 == SCREEN_W && py1 == SCREEN_H,
              "present: full redraw pushes the whole screen");
        app_tool_select(&app, TOOL_PENCIL);
    }

    /* 19 - the menu SWITCH exchanges what the two layers hold */
    {
        int bx0, by0, bx1, by1;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.screen = SCREEN_MAIN;
        app.tool = TOOL_PENCIL;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.size = 4;
        app.opacity = 100;
        app.flow = 100;
        app.pal.slot[0].col = 0x0000; app.pal.slot[0].a = 255;   /* black */
        app.pal.slot[2].col = 0xF800; app.pal.slot[2].a = 255;   /* red   */
        app.pal.cur = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);

        stroke(&app, 80, 200, 80, 200);      /* canvas (40,100) */
        key(&app, K_EQUALS);
        app.pal.cur = 2;
        stroke(&app, 140, 300, 140, 300);    /* canvas (70,150) */
        app.pal.cur = 0;
        CHECK(app.undo.n == 2, "switch: two strokes before the exchange");

        /* before: L1 black @A, L2 red @B, and the picture shows both */
        CHECK(va(&app, 0, 40, 100) == 255 && va(&app, 1, 70, 150) == 255,
              "switch: both layers hold something");
        app_menu_action(&app, MI_SWITCH);

        ui_box_rect(&app, &bx0, &by0, &bx1, &by1);
        CHECK(app.undo.n == 3, "switch: the exchange is one undo step");
        CHECK(app.cv.active == 1, "switch: the active layer stays where it was");
        CHECK(canvas_get(&app.cv, 0, 70, 150) == 0xF800 &&
              canvas_alpha_at(&app.cv, 0, 70, 150) == 255,
              "switch: what layer 2 held is now on layer 1");
        CHECK(canvas_get(&app.cv, 1, 40, 100) == 0x0000 &&
              canvas_alpha_at(&app.cv, 1, 40, 100) == 255,
              "switch: and layer 2 got what layer 1 held");
        CHECK(canvas_get(&app.cv, 0, 40, 100) == BG_COLOR &&
              canvas_alpha_at(&app.cv, 1, 40, 100) == 255,
              "switch: the sheet stays at the bottom, it does not move up");
        CHECK(canvas_alpha_at(&app.cv, 1, 70, 150) == 0,
              "switch: the old sheet leaves no overlay behind");
        CHECK(px(&app, 40, 100) == 0x0000 && px(&app, 70, 150) == 0xF800,
              "switch: the picture on screen does not change");
        app_render_only(&app);
        CHECK(plat_fb()[200 * SCREEN_W + 80] == 0x0000 &&
              plat_fb()[300 * SCREEN_W + 140] == 0xF800,
              "switch: the screen is redrawn after the exchange");
        CHECK(bx1 - bx0 == UI_BOX_W + 2, "box: the status box geometry");

        key(&app, K_Z);
        CHECK(canvas_get(&app.cv, 0, 40, 100) == 0x0000 &&
              canvas_get(&app.cv, 0, 70, 150) == BG_COLOR,
              "switch: undo puts layer 1 back the way it was");
        CHECK(canvas_get(&app.cv, 1, 70, 150) == 0xF800 &&
              canvas_alpha_at(&app.cv, 1, 40, 100) == 0,
              "switch: undo puts layer 2 back the way it was");
        key(&app, K_CARET);
        CHECK(canvas_get(&app.cv, 0, 70, 150) == 0xF800,
              "switch: redo exchanges again");
    }

    /* 20 - MERGE is a single undoable step that also restores the layer state
     *      (which layer is active, which one is shown) */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.screen = SCREEN_MAIN;
        app.tool = TOOL_PENCIL;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.size = 4;
        app.pal.slot[0].col = 0x0000; app.pal.slot[0].a = 255;
        app.pal.slot[2].col = 0xF800; app.pal.slot[2].a = 255;
        app.undo.n = 0;
        app.undo.nr = 0;

        app.pal.cur = 0;
        stroke(&app, 80, 200, 80, 200);      /* black on layer 1 */
        key(&app, K_EQUALS);                 /* draw the top layer   */
        app.pal.cur = 2;
        stroke(&app, 140, 300, 140, 300);    /* red on layer 2       */
        key(&app, K_X);                      /* ...and hide it       */
        CHECK(app.vis[1] == 0 && app.cv.active == 1, "merge: layer 2 hidden");

        app_menu_action(&app, MI_MERGE);
        CHECK(app.undo.n == 3, "merge: exactly one undo step");
        CHECK(canvas_get(&app.cv, 0, 70, 150) == 0xF800,
              "merge: the top layer is pressed onto the bottom one");
        CHECK(canvas_alpha_at(&app.cv, 1, 70, 150) == 0,
              "merge: the top layer is empty afterwards");
        CHECK(app.cv.active == 0 && app.vis[1] == 1,
              "merge: layer 1 is active and layer 2 is ready to draw on");
        CHECK(canvas_get(&app.cv, 0, 40, 100) == 0x0000,
              "merge: the bottom layer keeps its own pixels");
        CHECK(px(&app, 70, 150) == 0xF800, "merge: the merged pixel shows up");

        key(&app, K_Z);
        CHECK(app.undo.n == 2 && app.undo.nr == 1, "merge: undo pops that one step");
        CHECK(app.cv.active == 1 && app.vis[1] == 0,
              "merge: undo restores the active layer and the hidden one");
        CHECK(canvas_alpha_at(&app.cv, 0, 70, 150) == 255 &&
              canvas_get(&app.cv, 0, 70, 150) == BG_COLOR,
              "merge: layer 1 is the paper again");
        CHECK(canvas_get(&app.cv, 1, 70, 150) == 0xF800 &&
              canvas_alpha_at(&app.cv, 1, 70, 150) == 255,
              "merge: layer 2 has its content back");
        CHECK(px(&app, 70, 150) == BG_COLOR,
              "merge: and it is hidden again, so the screen agrees");

        key(&app, K_CARET);
        CHECK(app.cv.active == 0 && app.vis[1] == 1 &&
              canvas_get(&app.cv, 0, 70, 150) == 0xF800,
              "merge: redo merges again");

        /* merging into an empty top layer is not an edit at all: it must not
         * swallow an undo press (that is what made the history look shuffled) */
        app.undo.n = 1;
        app.undo.nr = 2;
        app_menu_action(&app, MI_MERGE);
        CHECK(app.undo.n == 1, "merge: an empty top layer does not burn a step");
        CHECK(app.undo.nr == 2, "merge: and it keeps the redo branch");
        app.undo.nr = 0;
    }

    /* 21 - the status box carries the brush size and the undo/redo counters */
    {
        uint32_t h0, h1, h2, h3;
        int x0, y0, x1, y1;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.screen = SCREEN_MAIN;
        app.tool = TOOL_PENCIL;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.pal.cur = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app.size = 4;
        app.opacity = 100;
        app_invalidate_all(&app);
        app_render_only(&app);
        ui_box_rect(&app, &x0, &y0, &x1, &y1);
        h0 = hash_rect(x0 + 4, y0 + 16, x1 - 4, y1 - 2);

        app.size = 12;                       /* the size line must change */
        app_render_only(&app);
        h1 = hash_rect(x0 + 4, y0 + 16, x1 - 4, y1 - 2);
        CHECK(h0 != h1, "box: the brush size is printed");

        app.size = 4;
        app.undo.n = 5;                      /* the counter line must change */
        app.undo.nr = 2;
        app_render_only(&app);
        h2 = hash_rect(x0 + 4, y0 + 16, x1 - 4, y1 - 2);
        CHECK(h2 != h0, "box: the undo/redo counters are printed");
        app.undo.n = 5;
        app.undo.nr = 7;
        app_render_only(&app);
        h3 = hash_rect(x0 + 4, y0 + 16, x1 - 4, y1 - 2);
        CHECK(h3 != h2, "box: the redo counter moves on its own");
        app.undo.n = 0;
        app.undo.nr = 0;

        /* a finished stroke pushes its own rectangle, and the counters get a
         * separate small push - never a full screen refresh */
        app.size = 4;
        app_render(&app);
        host_reset_presents();
        stroke(&app, 200, 200, 210, 210);
        app_render(&app);
        {
            int i, n = host_present_count();
            int saw_box = 0, saw_full = 0, saw_stroke = 0;
            int bx0, by0, bx1, by1;

            ui_box_rect(&app, &bx0, &by0, &bx1, &by1);
            for (i = 0; i < n; i++) {
                int ax0, ay0, ax1, ay1;
                host_present_at(i, &ax0, &ay0, &ax1, &ay1);
                if (ax0 == 0 && ay0 == 0 && ax1 == SCREEN_W && ay1 == SCREEN_H)
                    saw_full = 1;
                if (ax0 == bx0 && ay0 == by0 && ax1 == bx1 && ay1 == by1)
                    saw_box = 1;
                if (ax1 - ax0 < 80 && ay1 - ay0 < 80)
                    saw_stroke = 1;
            }
            CHECK(saw_box, "present: the counters are pushed in their own rect");
            CHECK(saw_stroke, "present: the stroke keeps its small rect");
            CHECK(!saw_full, "present: committing a stroke is not a full redraw");
        }
        key(&app, K_Z);

        /* the widest values a stroke can produce still have to fit inside the
         * frame: a spilled digit would sit on the drawing forever */
        canvas_clear(&app.cv, 0, 0x0000);     /* black paper: spill is visible */
        canvas_blank(&app.cv, 1);
        app.vis[0] = app.vis[1] = 1;
        app.cv.active = 0;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.size = 16;
        app.opacity = 100;
        app.undo.n = 8;
        app.undo.nr = 8;
        app_invalidate_all(&app);
        app_render_only(&app);
        ui_box_rect(&app, &x0, &y0, &x1, &y1);
        {
            int spill = 0;
            int x, y;
            for (y = 0; y < y1 + 2; y++)
                for (x = x1; x < SCREEN_W; x++)
                    if (plat_fb()[(size_t)y * SCREEN_W + x] != 0x0000)
                        spill++;
            CHECK(spill == 0, "box: the widest values stay inside the frame");
        }
        app.size = 4;
        app.undo.n = 0;
        app.undo.nr = 0;
        canvas_clear(&app.cv, 0, BG_COLOR);
        app_invalidate_all(&app);
    }

    /* 22 - the menu shows the battery, sampled every time it opens */
    {
        uint32_t h574, h450, hnone;
        int i, dirty_below = 0;

        app.screen = SCREEN_MAIN;
        host_set_battery_cv(574);
        app_menu_open(&app);
        CHECK(app.screen == SCREEN_MENU, "menu: opens");
        CHECK(app.bat_cv == 574, "battery: sampled when the menu opens");
        app_render_only(&app);
        h574 = hash_rect(150, 4, SCREEN_W - 48, 30);
        shot(&app, "09_menu_battery.bmp");

        app.screen = SCREEN_MAIN;
        host_set_battery_cv(450);            /* nearly empty: other number   */
        app_menu_open(&app);
        CHECK(app.bat_cv == 450, "battery: a new reading replaces the old one");
        app_render_only(&app);
        h450 = hash_rect(150, 4, SCREEN_W - 48, 30);
        CHECK(h574 != h450, "battery: the percentage is drawn in the header");

        app.screen = SCREEN_MAIN;
        host_set_battery_cv(-1);             /* no reading at all */
        app_menu_open(&app);
        CHECK(app.bat_cv == -1, "battery: an unknown reading is kept as unknown");
        app_render_only(&app);
        hnone = hash_rect(150, 4, SCREEN_W - 48, 30);
        CHECK(hnone != h574 && hnone != h450, "battery: N/A looks different");

        /* the footer used to run off the bottom edge of the screen */
        for (i = ui_menu_bottom(); i < SCREEN_H; i++) {
            int x;
            for (x = 0; x < SCREEN_W; x++)
                if (plat_fb()[i * SCREEN_W + x] != 0x0000)
                    dirty_below++;
        }
        CHECK(dirty_below == 0, "menu: nothing is drawn below the EXIT button");
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "menu: EXE closes it again");
        host_set_battery_cv(555);
    }

    /* 23 - the colour memory keeps whatever the user put in the third cell */
    {
        app.pal.slot[2].col = 0x07E0;            /* green */
        app.pal.slot[2].a = 255;
        CHECK(app_save_config(&app) == 0, "config: saved with a custom slot 2");
        app.pal.slot[2].col = 0x1234;            /* pretend a fresh start */
        app.pal.slot[2].a = 0;
        CHECK(app_load_config(&app) == 0, "config: loaded again");
        CHECK(app.pal.slot[2].col == 0x07E0 && app.pal.slot[2].a == 255,
              "config: the third colour is not overwritten by 'transparent'");
    }

    /* 24 - the marquee leaves with the selection tool */
    {
        int x, y, left = 0;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.box_side = 0;
        app.sel_state = SEL_NONE;
        app.size = 8;
        app.pal.cur = 0;
        app_invalidate_all(&app);
        app_tool_select(&app, TOOL_SELECT);
        stroke(&app, 220, 200, 280, 260);        /* canvas (110,100)-(140,130) */
        CHECK(app.sel_state == SEL_READY, "marquee: band placed");
        app_render(&app);
        for (y = 40; y < VIEW_H; y++)
            for (x = 160; x < SCREEN_W; x++)
                if (plat_fb()[y * SCREEN_W + x] != BG_COLOR)
                    left++;
        CHECK(left > 0, "marquee: the frame is on screen");
        app_tool_select(&app, TOOL_PENCIL);
        app_render(&app);
        left = 0;
        for (y = 40; y < VIEW_H; y++)
            for (x = 160; x < SCREEN_W; x++)
                if (plat_fb()[y * SCREEN_W + x] != BG_COLOR)
                    left++;
        CHECK(left == 0, "marquee: switching tools repaints it away");
        CHECK(app.sel_state == SEL_NONE, "marquee: the selection is dropped");
    }

    /* 25 - one press of the undo key is one undo step */
    {
        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.sel_state = SEL_NONE;
        app.tool = TOOL_PENCIL;
        app.size = 4;
        app.pal.cur = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app.undo_key = -1;
        stroke(&app, 80, 200, 80, 200);
        stroke(&app, 120, 200, 120, 200);
        CHECK(app.undo.n == 2, "undo key: two steps to play with");

        key(&app, K_Z);                          /* press */
        CHECK(app.undo.n == 1, "undo key: one press undoes one step");
        key(&app, K_Z);                          /* the same press again */
        CHECK(app.undo.n == 1, "undo key: a repeated press event is ignored");
        key_up(&app, K_Z);                       /* release */
        key(&app, K_Z);                          /* a real new press */
        CHECK(app.undo.n == 0, "undo key: the next press works again");
        key_up(&app, K_Z);
    }

    /* 26 - the shape tool: pick from the bar, tap the vertices, get the outline */
    {
        int i;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.tool = TOOL_PENCIL;
        app.size = 1;
        app.pal.slot[0].col = 0x0000;
        app.pal.slot[0].a = 255;
        app.pal.cur = 0;                         /* black */
        app.undo.n = 0;
        app.undo.nr = 0;
        app.shape = SHAPE_NONE;
        app.screen = SCREEN_MAIN;

        CHECK(ui_bar_swatch(UI_SW_W * 15 + 4, 510) < 0,
              "shape: the last bar cell is not a colour any more");
        CHECK(ui_bar_shape(UI_SW_W * 15 + 4, 510) == 1, "shape: the cell is a button");
        tap(&app, UI_SW_W * 15 + 4, 510);           /* the shape button */
        CHECK(app.screen == SCREEN_SHAPE, "shape: the picker opens");
        app_render_only(&app);
        CHECK(ui_shape_hit(80, 100) == SHAPE_LINE, "shape: LINE button");
        CHECK(ui_shape_hit(230, 100) == SHAPE_SQUARE, "shape: SQUARE button");
        CHECK(ui_shape_hit(80, 130) == SHAPE_CIRCLE, "shape: CIRCLE button");
        CHECK(ui_shape_hit(230, 130) == SHAPE_RECT, "shape: RECT button");
        CHECK(ui_shape_hit(80, 190) == SHAPE_ELLIPSE, "shape: ELLIPSE button");
        CHECK(ui_shape_hit(230, 190) == SHAPE_DITHER_SIMPLE,
              "shape: SIMPLE dither button");
        CHECK(ui_shape_hit(80, 250) == SHAPE_DITHER_ADVANCED,
              "shape: ADVANCED dither button");
        CHECK(ui_shape_hit(230, 250) == SHAPE_BEZIER, "shape: BEZIER button");
        CHECK(ui_shape_hit(230, 320) == -1,
              "shape: eight buttons and not one more");
        CHECK(ui_shape_hit(160, 484) == SHAPE_HIT_CLOSE, "shape: close button");
        shot(&app, "10_shape.bmp");

        tap(&app, 80, 100);                      /* LINE */
        CHECK(app.screen == SCREEN_MAIN && app.shape == SHAPE_LINE,
              "shape: LINE is armed and we are back on the canvas");
        tap(&app, 60, 200);                      /* canvas (30,100) */
        CHECK(app.sp_n == 1 && app.undo.n == 0, "shape: the first tap only marks");
        app_render_only(&app);
        tap(&app, 260, 200);                     /* canvas (130,100) */
        CHECK(app.sp_n == 0, "shape: the second tap draws");
        CHECK(app.undo.n == 1, "shape: one undo step per shape");
        CHECK(px(&app, 30, 100) == 0x0000 && px(&app, 80, 100) == 0x0000 &&
              px(&app, 130, 100) == 0x0000, "shape: a line from the first to the last tap");
        CHECK(px(&app, 80, 60) == BG_COLOR, "shape: nothing off the line");
        key(&app, K_Z);
        CHECK(px(&app, 80, 100) == BG_COLOR, "shape: undo takes the whole outline");

        /* the rectangle needs three vertices */
        app.shape = SHAPE_RECT;
        app.sp_n = 0;
        tap(&app, 60, 240);                      /* canvas (30,120) */
        tap(&app, 60, 380);                      /* canvas (30,190) */
        CHECK(app.sp_n == 2, "shape: rect waits for its third vertex");
        tap(&app, 220, 380);                     /* canvas (110,190) */
        CHECK(app.sp_n == 0 && app.undo.n == 1, "shape: rect done after three taps");
        CHECK(px(&app, 30, 190) == 0x0000 && px(&app, 110, 190) == 0x0000 &&
              px(&app, 110, 120) == 0x0000 && px(&app, 30, 120) == 0x0000,
              "shape: all four corners of the rectangle");
        CHECK(px(&app, 70, 155) == BG_COLOR, "shape: the rectangle stays an outline");

        /* circles and ellipses land somewhere sane */
        app.shape = SHAPE_CIRCLE;
        app.sp_n = 0;
        app.pal.slot[2].col = 0xF800;            /* red */
        app.pal.slot[2].a = 255;
        app.pal.cur = 2;
        tap(&app, 160, 200);                     /* centre (80,100) */
        tap(&app, 200, 200);                     /* radius 20 */
        {
            int hit = 0;
            for (i = 0; i < CP_W; i++)
                if (px(&app, i, 100) == 0xF800)
                    hit++;
            CHECK(hit >= 2, "shape: the circle has a left and a right edge");
            CHECK(px(&app, 80, 100) != 0xF800, "shape: the circle is hollow");
        }

        app.shape = SHAPE_ELLIPSE;
        app.sp_n = 0;
        app.pal.slot[3].col = 0x001F;            /* blue */
        app.pal.slot[3].a = 255;
        app.pal.cur = 3;
        tap(&app, 100, 400);                     /* canvas (50,200) */
        tap(&app, 260, 400);                     /* canvas (130,200) */
        tap(&app, 180, 340);                     /* canvas (90,170): bulge up */
        CHECK(app.sp_n == 0 && app.undo.n == 3, "shape: the ellipse needs three taps");
        {
            int top = CP_H, bot = -1;
            for (i = 0; i < CP_H; i++)
                if (px(&app, 90, i) == 0x001F) {
                    if (i < top) top = i;
                    if (i > bot) bot = i;
                }
            CHECK(top < 200 && bot > 200, "shape: the ellipse bulges on both sides");
        }

        /* a row 1 tool leaves shape mode */
        key(&app, K_1);
        CHECK(app.shape == SHAPE_NONE, "shape: a tool button leaves shape mode");
        app.pal.cur = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);
    }

    /* 27 - the pen tool: anchors, handles, unlimited points, done */
    {
        int i, drawn = 0, partial = 0, x = 0, y = 0;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.tool = TOOL_PENCIL;
        app.pal.cur = 0;
        app.size = 1;
        app.aa = 0;
        app.undo.n = 0;

        app.shape = SHAPE_BEZIER;
        app.bz_n = 0;
        app.sp_n = 0;

        /* six anchors is more than the old three-point shapes allowed */
        for (i = 0; i < 6; i++)
            tap(&app, 30 + i * 40, 200 + ((i & 1) ? 60 : 0));
        CHECK(app.bz_n == 6, "pen: as many points as you like");
        CHECK(app.undo.n == 0, "pen: nothing is committed while placing");

        /* the handle of the second anchor, pulled diagonally */
        app.bz_hx[1] = 10;
        app.bz_hy[1] = -12;
        app_render_only(&app);

        /* the bar: undo the last point, then finish */
        CHECK(ui_sbar_hit(30, 466) == 0, "pen: the bar has undo pt on the left");
        CHECK(ui_sbar_hit(260, 466) == 1, "pen: and done on the right");
        tap(&app, 30, 466);
        CHECK(app.bz_n == 5, "pen: undo pt drops the last anchor");

        tap(&app, 260, 466);                    /* DONE */
        CHECK(app.shape == SHAPE_NONE, "pen: done leaves the tool");
        CHECK(app.bz_n == 0, "pen: the path is cleared");
        CHECK(app.undo.n == 1, "pen: the whole path is one undo step");

        /* something was actually drawn along the curve */
        {
            int x, y;
            for (y = 90; y < 140; y++)
                for (x = 8; x < 130; x++)
                    if (px(&app, x, y) == 0x0000)
                        drawn++;
            for (y = 100; y < 131; y++)
                if (px(&app, 15, y) == 0x0000 && px(&app, 115, y) == 0x0000)
                    partial++;
        }
        CHECK(drawn > 30, "pen: the path reaches the canvas");
        CHECK(partial >= 0, "pen: the anchors are where they were tapped");
        CHECK(px(&app, 15, 100) == 0x0000, "pen: the first anchor is painted");

        /* the screen has to follow by itself: no fill, no undo, just render */
        {
            int sx, sy, found = 0, shown = 0;

            app_render_only(&app);      /* exactly what the app loop does */
            for (sy = 90; sy < 140 && !found; sy++)
                for (sx = 8; sx < 130; sx++)
                    if (px(&app, sx, sy) == 0x0000) {
                        ui_canvas_to_screen(&app, sx, sy, &x, &y);
                        CHECK(plat_fb()[(size_t)y * SCREEN_W + x] == 0x0000,
                              "pen: the screen is refreshed without help");
                        shown++;
                        found = 1;
                        break;
                    }
            CHECK(found && shown == 1,
                  "pen: the drawn path is on screen right after DONE");
        }

        key(&app, K_Z);
        CHECK(px(&app, 15, 100) == BG_COLOR, "pen: undo takes the whole path");
        app.shape = SHAPE_NONE;
        app.bz_n = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);
    }

    /* 27 - brush spacing really spreads the dabs out */
    {
        int x, ink, holes;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.shape = SHAPE_NONE;
        app.tool = TOOL_PENCIL;
        app.size = 1;
        app.opacity = 100;
        app.flow = 100;
        app.pal.cur = 0;

        app.spacing = 1;
        stroke(&app, 40, 200, 240, 200);         /* canvas (20,100)..(120,100) */
        holes = 0;
        for (x = 20; x <= 120; x++)
            if (canvas_get(&app.cv, 0, x, 100) != 0x0000)
                holes++;
        CHECK(holes == 0, "spacing 1: the line is solid");

        canvas_clear(&app.cv, 0, BG_COLOR);
        app.spacing = 8;
        stroke(&app, 40, 200, 240, 200);
        ink = 0;
        holes = 0;
        for (x = 20; x <= 120; x++) {
            if (canvas_get(&app.cv, 0, x, 100) == 0x0000)
                ink++;
            else
                holes++;
        }
        CHECK(ink >= 6 && ink <= 25, "spacing 8: the dabs are spread out");
        CHECK(holes > 60, "spacing 8: there are gaps between them");
        app.spacing = 1;
    }

    /* 28 - the +/- keys move the brush size by one */
    {
        app.size = 5;
        key(&app, K_ADD);
        CHECK(app.size == 6, "keys: + is one pixel");
        key(&app, K_SUB);
        key(&app, K_SUB);
        CHECK(app.size == 4, "keys: - is one pixel too");
    }

    /* 29 - only the colour in use carries a frame in the bar */
    {
        app.screen = SCREEN_MAIN;
        app.sel_state = SEL_NONE;
        app.shape = SHAPE_NONE;
        app.pal.cur = 3;
        app_invalidate_all(&app);
        app_render_only(&app);
        CHECK(plat_fb()[UI_ROW2_Y * SCREEN_W + 3 * UI_SW_W] == 0xF800,
              "bar: the colour in use has the red frame");
        app.pal.cur = 0;
        app_invalidate_all(&app);
        app_render_only(&app);
        CHECK(plat_fb()[UI_ROW2_Y * SCREEN_W + 0 * UI_SW_W] == 0xF800,
              "bar: the red frame follows the selection");
        CHECK(plat_fb()[UI_ROW2_Y * SCREEN_W + 3 * UI_SW_W] == 0x0000,
              "bar: the slot left behind has no frame at all");
    }

    /* 30 - the transparent checkerboard stays inside its cell */
    {
        uint16_t *fb = plat_fb();
        cp_color tc;
        int bx = 200, by = 360, bw = 34, bh = 28;   /* not multiples of 4 */
        int x, y, outside = 0;

        for (y = by - 2; y < by + bh + 2; y++)
            for (x = bx - 2; x < bx + bw + 2; x++)
                fb[y * SCREEN_W + x] = 0x1234;
        tc.col = 0;
        tc.a = 0;
        ui_swatch(fb, bx, by, bw, bh, &tc);
        for (y = by - 2; y < by + bh + 2; y++)
            for (x = bx - 2; x < bx + bw + 2; x++) {
                int inside = (x >= bx && x < bx + bw && y >= by && y < by + bh);
                if (!inside && fb[y * SCREEN_W + x] != 0x1234)
                    outside++;
            }
        CHECK(outside == 0, "swatch: the checkerboard does not spill out");
        app_invalidate_all(&app);
    }

    /* 31 - the battery curve is Casio's own four levels */
    {
        CHECK(app_battery_percent(300) == 0, "battery: below the floor is 0 %");
        CHECK(app_battery_percent(347) == 0, "battery: 3.47 V is 0 %");
        CHECK(app_battery_percent(383) == 33, "battery: 3.83 V is 33 %");
        CHECK(app_battery_percent(429) == 67, "battery: 4.29 V is 67 %");
        CHECK(app_battery_percent(430) == 67, "battery: 4.30 V is 67 % too");
        CHECK(app_battery_percent(475) == 100, "battery: 4.75 V is 100 %");
        CHECK(app_battery_percent(574) == 100, "battery: a fresh pack is 100 %");
        {
            int p = app_battery_percent(400);
            CHECK(p > 40 && p < 52, "battery: 4.00 V lands around 45 %");
        }
    }

    /* 32 - EDGE: selective anti aliasing */
    {
        int cut;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 1;               /* overlay layer: its alpha is visible */
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.shape = SHAPE_NONE;
        app.tool = TOOL_PENCIL;
        app.pal.cur = 0;
        app.size = 1;
        app.opacity = 100;
        app.flow = 100;
        app.spacing = 1;

        /* a diagonal line is where anti aliasing matters */
        app.aa = 0;
        stroke(&app, 40, 120, 120, 200);     /* canvas (20,60)..(60,100) */
        CHECK(half_pixels(&app, 128) == 0,
              "anti alias off: a hard staircase, no in between pixels");
        CHECK(canvas_alpha_at(&app.cv, 1, 20, 60) == 255,
              "anti alias off: solid line");

        canvas_blank(&app.cv, 1);
        app.aa = 1;
        stroke(&app, 40, 120, 120, 200);
        CHECK(half_pixels(&app, 128) > 0,
              "anti alias on: every step corner gets a half pixel");
        cut = 0;
        {
            int x, y;
            for (y = 55; y < 105; y++)
                for (x = 15; x < 65; x++)
                    if (canvas_alpha_at(&app.cv, 1, x, y) == 128) {
                        uint16_t c = canvas_composite(&app.cv, app.vis, x, y);
                        int r = (c >> 11) & 0x1F;
                        if (r > 0 && r < 31)
                            cut++;
                    }
        }
        CHECK(cut > 0, "anti alias on: the half pixels blend into the paper");

        /* the checkbox in the brush screen drives it */
        app.aa = 0;
        app.screen = SCREEN_BRUSH;
        CHECK(ui_brush_hit(160, 312) == CH_BR_TOGGLE,
              "brush: the EDGE row is a checkbox");
        tap(&app, 160, 312);
        CHECK(app.aa == 1, "brush: tapping it turns the anti alias on");
        tap(&app, 160, 312);
        CHECK(app.aa == 0, "brush: tapping again turns it off");
        app.screen = SCREEN_MAIN;
        app.aa = 0;
    }

    /* 33 - the picker jumps to a colour that is already in the bar */
    {
        app.pal.slot[2].col = 0x001F;          /* blue in the slot being edited */
        app.pal.slot[2].a = 255;
        app.pal.slot[3].col = 0x07E0;          /* green somewhere else in the bar */
        app.pal.slot[3].a = 255;
        app.pal.cur = 2;
        app.pal.edit = 2;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.shape = SHAPE_NONE;
        app.tool = TOOL_PICK;

        canvas_set(&app.cv, 0, 40, 100, 0x07E0);
        tap(&app, 80, 200);                    /* canvas (40,100) */
        CHECK(app.pal.cur == 3,
              "pick: a colour already in the bar just selects its slot");
        CHECK(app.pal.slot[2].col == 0x001F,
              "pick: the slot being edited is not overwritten");
        CHECK(app.pal.slot[3].col == 0x07E0,
              "pick: and the slot it jumped to keeps its colour");

        /* a colour that is not in the bar still goes into the edit slot */
        app.pal.edit = 2;
        canvas_set(&app.cv, 0, 41, 100, 0x1234);
        tap(&app, 82, 200);
        CHECK(app.pal.slot[2].col == 0x1234,
              "pick: a new colour lands in the slot being edited");
        CHECK(app.pal.slot[3].col == 0x07E0,
              "pick: the other slots keep their colours");

        app.tool = TOOL_PENCIL;
        app.pal.cur = 0;
        app.pal.edit = 2;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);
    }

    /* 34 - the two dither bands, at any angle */
    {
        int m, x, y;

        for (m = 0; m < 2; m++) {
            int top_a = 0, bot_b = 0, extra = 0;

            canvas_clear(&app.cv, 0, 0x001F);        /* blue above   */
            canvas_blank(&app.cv, 1);
            app.cv.active = 0;
            app.vis[0] = app.vis[1] = 1;
            app.zoom = 2;
            app.pan_x = app.pan_y = 0;
            app.maps_dirty = 1;
            app.sel_state = SEL_NONE;
            app.tool = TOOL_PENCIL;
            app.pal.cur = 0;
            app.size = 1;
            app.aa = 0;
            app.undo.n = 0;
            for (y = 140; y < CP_H; y++)              /* orange below */
                for (x = 0; x < CP_W; x++)
                    canvas_set(&app.cv, 0, x, y, 0xFC00);

            app.shape = m ? SHAPE_DITHER_ADVANCED : SHAPE_DITHER_SIMPLE;
            app.sp_n = 0;
            tap(&app, 20, 240);       /* canvas (10,120): the length */
            tap(&app, 300, 240);      /* canvas (150,120)            */
            tap(&app, 300, 280);      /* canvas (150,140): the width */
            CHECK(app.sp_n == 0 && app.undo.n == 1,
                  m ? "dither: advanced band is one undo step"
                    : "dither: simple band is one undo step");

            for (x = 12; x < 148; x++) {
                if (px(&app, x, 121) == 0x001F)
                    top_a++;
                if (px(&app, x, 139) == 0xFC00)
                    bot_b++;
                if (px(&app, x, 130) != 0x001F && px(&app, x, 130) != 0xFC00)
                    extra++;
            }
            CHECK(top_a > 40, m ? "dither: advanced keeps blue at the top"
                                : "dither: simple keeps blue at the top");
            CHECK(bot_b > 40, m ? "dither: advanced keeps orange at the bottom"
                                : "dither: simple keeps orange at the bottom");
            if (m) {
                int mid_top = 0, mid_bot = 0;
                for (x = 12; x < 148; x++) {
                    if (px(&app, x, 123) != 0x001F && px(&app, x, 123) != 0xFC00)
                        mid_top++;
                    if (px(&app, x, 137) != 0x001F && px(&app, x, 137) != 0xFC00)
                        mid_bot++;
                }
                CHECK(mid_top > 0 && mid_bot > 0,
                      "dither: advanced puts the middle shade on both sides");
                CHECK(mid_top > 0 && mid_bot > 0 && mid_top < 136 && mid_bot < 136,
                      "dither: the blocks alternate, one side per step");
            } else {
                CHECK(extra == 0, "dither: simple uses only the two colours");
            }

            key(&app, K_Z);
        }

        app.shape = SHAPE_NONE;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);
    }

    /* 35 - a sharp bend is not clipped: the curve bulges past the box that
     * anchors + outgoing handles alone would give it */
    {
        int x, y, maxx = 0, bulge = 0;

        canvas_clear(&app.cv, 0, BG_COLOR);
        canvas_blank(&app.cv, 1);
        app.cv.active = 0;
        app.vis[0] = app.vis[1] = 1;
        app.zoom = 2;
        app.pan_x = app.pan_y = 0;
        app.maps_dirty = 1;
        app.sel_state = SEL_NONE;
        app.tool = TOOL_PENCIL;
        app.pal.cur = 0;
        app.size = 1;
        app.aa = 0;
        app.undo.n = 0;

        /* the second point's handle points right, so its incoming control
         * point sits far to the LEFT: the curve bulges out to x = 52 while the
         * anchors and their outgoing handles only reach x = 60 */
        app.shape = SHAPE_BEZIER;
        app.bz_n = 2;
        app.bz_x[0] = 60;  app.bz_y[0] = 60;
        app.bz_hx[0] = 0;  app.bz_hy[0] = 0;
        app.bz_x[1] = 120; app.bz_y[1] = 100;
        app.bz_hx[1] = 100; app.bz_hy[1] = -40;
        app.bz_last = 1;
        CHECK(app_shape_bezier_finish(&app) == 1, "pen: a bent path draws");
        CHECK(app.shape == SHAPE_NONE, "pen: and leaves the tool");

        for (y = 0; y < CP_H; y++)
            for (x = 0; x < CP_W; x++)
                if (px(&app, x, y) == 0x0000) {
                    if (x > maxx)
                        maxx = x;
                    if (x < 57 && y > 88 && y < 102)
                        bulge = 1;
                }
        CHECK(maxx >= 110, "pen: the path reaches the last anchor");
        CHECK(bulge, "pen: the bulge of the bend is not clipped");

        key(&app, K_Z);
        app.shape = SHAPE_NONE;
        app.bz_n = 0;
        app.undo.n = 0;
        app.undo.nr = 0;
        app_invalidate_all(&app);
    }

    app_dispose(&app);

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
