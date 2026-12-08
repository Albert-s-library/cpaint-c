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

static void stroke(cp_app *a, int x0, int y0, int x1, int y1)
{
    touch(a, KEYDIR_DOWN, x0, y0);
    touch(a, KEYDIR_HELD, (x0 + x1) / 2, (y0 + y1) / 2);
    touch(a, KEYDIR_UP, x1, y1);
}

static void swatch(cp_app *a, int slot)
{
    touch(a, KEYDIR_DOWN, slot * 20 + 10, 512);
}

static void shot(cp_app *a, const char *name)
{
    char path[128];
    app_render_only(a);
    snprintf(path, sizeof(path), "tests/out/%s", name);
    if (host_save_bmp(path) != 0)
        printf("warn: cannot write %s\n", path);
}

static uint16_t px(const cp_app *a, int x, int y)
{
    return canvas_composite(&a->cv, a->vis, x, y);
}

int main(void)
{
    cp_app app;
    int i;

    host_set_dir("tests/out");
    host_remove("cpaint.cfg");     /* always start from defaults */
    host_remove("test.cpc");
    host_remove("test.bmp");

    if (app_init(&app) != 0) {
        printf("FATAL: app_init failed\n");
        return 1;
    }
    app.help = 0;

    app.help = 1;
    shot(&app, "00_help.bmp");
    app.help = 0;

    /* 1 - pen stroke at 2x */
    app.pal.cur = 0x0000;
    key(&app, K_1);
    stroke(&app, 40, 40, 80, 80);
    CHECK(px(&app, 20, 20) == 0x0000, "pen: first stamp painted");
    CHECK(px(&app, 30, 30) == 0x0000, "pen: dragged line painted");
    CHECK(px(&app, 40, 40) == 0x0000, "pen: final point painted");
    CHECK(app.undo.n == 1, "pen: one undo step recorded");
    shot(&app, "01_pen.bmp");

    /* 2 - undo */
    key(&app, K_Z);
    CHECK(px(&app, 20, 20) == BG_COLOR, "undo: pixel restored");
    CHECK(px(&app, 40, 40) == BG_COLOR, "undo: whole stroke removed");
    CHECK(app.undo.n == 0, "undo: stack empty");
    shot(&app, "02_undo.bmp");

    /* 2a - redo */
    stroke(&app, 40, 140, 40, 140);            /* canvas (20,70) */
    CHECK(app.undo.n == 1, "redo: stroke recorded");
    key(&app, K_Z);
    CHECK(px(&app, 20, 70) == BG_COLOR, "redo: stroke undone");
    key(&app, K_REDO);
    CHECK(px(&app, 20, 70) == 0x0000, "redo: stroke restored");
    key(&app, K_Z);
    stroke(&app, 60, 160, 60, 160);            /* new edit */
    key(&app, K_REDO);
    CHECK(px(&app, 20, 70) == BG_COLOR, "redo: dropped after a new edit");
    key(&app, K_Z);                            /* leave a clean undo stack */
    CHECK(app.undo.n == 0, "redo: stack cleaned up");

    /* 3a - filling with the same colour must not loop (AppHang regression) */
    {
        uint16_t before = px(&app, 10, 10);
        app.pal.cur = before;
        key(&app, K_3);
        touch(&app, KEYDIR_DOWN, 20, 20);
        CHECK(px(&app, 10, 10) == before, "fill: same-colour fill is a no-op");
        key(&app, K_1);
    }

    /* 2b - undo remembers the layer the stroke was made on */
    stroke(&app, 40, 100, 40, 100);
    CHECK(app.undo.n == 1, "undo-layer: step recorded");
    key(&app, K_X);                            /* switch to layer 1 */
    key(&app, K_Z);
    CHECK(px(&app, 20, 50) == BG_COLOR, "undo-layer: layer 0 restored");
    CHECK(app.cv.active == 1, "undo-layer: active layer unchanged");
    key(&app, K_X);

    /* 3 - flood fill + undo */
    swatch(&app, 4);                           /* blue */
    CHECK(app.pal.cur == 0x001F, "palette: blue selected");
    key(&app, K_3);
    touch(&app, KEYDIR_DOWN, 20, 20);
    CHECK(px(&app, 10, 10) == 0x001F, "fill: seed filled");
    CHECK(px(&app, 150, 230) == 0x001F, "fill: canvas covered");
    key(&app, K_Z);
    CHECK(px(&app, 10, 10) == BG_COLOR, "fill: undo restored paper");

    /* 4 - two layers */
    swatch(&app, 2);                           /* red */
    key(&app, K_1);
    stroke(&app, 40, 40, 40, 40);
    CHECK(px(&app, 20, 20) == 0xF800, "layer0: red painted");
    key(&app, K_X);
    CHECK(app.cv.active == 1, "layers: switched to layer 2");
    swatch(&app, 3);                           /* green */
    stroke(&app, 40, 40, 40, 40);
    CHECK(px(&app, 20, 20) == 0x07C0, "layer1: green on top");
    key(&app, K_Y);
    CHECK(px(&app, 20, 20) == 0xF800, "layers: hiding layer 2 reveals red");
    key(&app, K_Y);
    CHECK(px(&app, 20, 20) == 0x07C0, "layers: showing layer 2 again");
    shot(&app, "03_layers.bmp");

    /* 5 - zoom levels 2/3/4/6/8 */
    {
        int cx, cy, sx, sy;
        key(&app, K_EXE);
        CHECK(app.zoom == 3, "zoom: 2x -> 3x");
        ui_screen_to_canvas(&app, 160, 240, &cx, &cy);
        sx = cx * app.zoom - app.pan_x;
        sy = cy * app.zoom - app.pan_y;
        CHECK(sx == 160 && sy == 240, "zoom: screen/canvas mapping consistent");
        key(&app, K_EXE);
        CHECK(app.zoom == 4, "zoom: 3x -> 4x");
        key(&app, K_EXE);
        CHECK(app.zoom == 6, "zoom: 4x -> 6x");
        key(&app, K_EXE);
        CHECK(app.zoom == 8, "zoom: 6x -> 8x");
        key(&app, K_LEFT);
        key(&app, K_UP);
        CHECK(app.pan_x >= 0 && app.pan_y >= 0, "pan: clamped inside canvas");
        key(&app, K_1);
        stroke(&app, 40, 60, 120, 140);
        shot(&app, "04_zoom8.bmp");
        key(&app, K_EXE);
        CHECK(app.zoom == 2, "zoom: wraps back to 2x");
    }

    /* 6 - undo depth cap */
    for (i = 0; i < 10; i++)
        stroke(&app, 100 + i, 300, 100 + i, 300);
    CHECK(app.undo.n == UNDO_MAX_STEPS, "undo: capped at UNDO_MAX_STEPS");

    /* 7 - colour screen: HSB bars, then RGB 0..31 bars */
    {
        int h0, s0, v0;

        touch(&app, KEYDIR_DOWN, 295, 490);     /* COLR button */
        CHECK(app.screen == SCREEN_COLOR, "color: screen opened");
        h0 = app.ce.h;
        touch(&app, KEYDIR_DOWN, 24 + 128 * 287 / 255, 39);
        touch(&app, KEYDIR_UP, 24 + 128 * 287 / 255, 39);
        CHECK(app.ce.h != h0, "color: hue changed by touch");
        s0 = app.ce.s;
        touch(&app, KEYDIR_DOWN, 24 + 200 * 287 / 255, 71);
        touch(&app, KEYDIR_UP, 24 + 200 * 287 / 255, 71);
        CHECK(app.ce.s != s0, "color: saturation changed");
        v0 = app.ce.v;
        touch(&app, KEYDIR_DOWN, 24 + 220 * 287 / 255, 103);
        touch(&app, KEYDIR_UP, 24 + 220 * 287 / 255, 103);
        CHECK(app.ce.v != v0, "color: value changed");
        shot(&app, "05_color.bmp");

        /* switch to the 0..31 RGB bars and pick pure red */
        touch(&app, KEYDIR_DOWN, 280, 12);
        CHECK(app.ce.mode == 1, "color: RGB mode selected");
        touch(&app, KEYDIR_DOWN, 311, 39);      /* R = 31 */
        touch(&app, KEYDIR_UP, 311, 39);
        touch(&app, KEYDIR_DOWN, 24, 71);       /* G = 0  */
        touch(&app, KEYDIR_UP, 24, 71);
        touch(&app, KEYDIR_DOWN, 24, 103);      /* B = 0  */
        touch(&app, KEYDIR_UP, 24, 103);
        CHECK(app.ce.r == 31 && app.ce.g == 0 && app.ce.b == 0,
              "color: RGB channels are 0..31");
        shot(&app, "05b_color_rgb.bmp");
        touch(&app, KEYDIR_DOWN, 240, 484);     /* OK */
        CHECK(app.screen == SCREEN_MAIN, "color: OK closes screen");
        CHECK(app.pal.cur == 0xF800, "color: RGB(31,0,0) applied");
        CHECK(app.pal.n_recent > 0 && app.pal.recent[0] == app.pal.cur,
              "color: remembered in recent list");
    }

    /* 8 - brush screen */
    {
        touch(&app, KEYDIR_DOWN, 247, 490);     /* BRSH button */
        CHECK(app.screen == SCREEN_BRUSH, "brush: screen opened");
        touch(&app, KEYDIR_DOWN, 8 + 5 * 303 / 15, 72);   /* size -> 6 */
        touch(&app, KEYDIR_UP, 8 + 5 * 303 / 15, 72);
        CHECK(app.size >= 5 && app.size <= 7, "brush: size set by tap");
        touch(&app, KEYDIR_DOWN, 8 + 50 * 303 / 100, 233); /* opacity -> 50 */
        touch(&app, KEYDIR_UP, 8 + 50 * 303 / 100, 233);
        CHECK(app.opacity >= 47 && app.opacity <= 53, "brush: opacity set");
        touch(&app, KEYDIR_DOWN, 8 + 30 * 303 / 100, 313); /* flow -> 30 */
        touch(&app, KEYDIR_UP, 8 + 30 * 303 / 100, 313);
        CHECK(app.flow >= 27 && app.flow <= 33, "brush: flow set");
        shot(&app, "06_brush.bmp");
        touch(&app, KEYDIR_DOWN, 240, 484);     /* OK */
        CHECK(app.screen == SCREEN_MAIN, "brush: OK closes screen");
    }

    /* 9 - opacity blending + flow accumulation cap (single stroke) */
    {
        uint16_t c;

        app.cv.active = 1;
        app.vis[0] = 1;
        app.vis[1] = 1;
        canvas_clear(&app.cv, 1, BG_COLOR);
        app.opacity = 50;
        app.flow = 100;
        app.size = 8;
        app.pal.cur = 0x0000;
        stroke(&app, 200, 200, 200, 200);       /* canvas (100,100) */
        c = px(&app, 100, 100);
        CHECK(c != 0x0000 && c != BG_COLOR, "blend: result between black and white");
        CHECK(((c >> 11) & 0x1F) >= 10 && ((c >> 11) & 0x1F) <= 20,
              "blend: 50% over white ~ half red");

        /* repeated stamps inside one stroke must stop at the opacity cap */
        app.opacity = 50;
        app.flow = 20;
        canvas_clear(&app.cv, 1, BG_COLOR);
        touch(&app, KEYDIR_DOWN, 200, 300);     /* canvas (100,150) */
        for (i = 0; i < 10; i++) {
            touch(&app, KEYDIR_HELD, 204, 300);
            touch(&app, KEYDIR_HELD, 200, 300);
        }
        touch(&app, KEYDIR_UP, 200, 300);
        c = px(&app, 100, 150);
        CHECK(((c >> 11) & 0x1F) >= 10 && ((c >> 11) & 0x1F) <= 20,
              "flow: capped by opacity inside one stroke");
    }

    /* 10 - colour memory across restart */
    {
        cp_app b;
        palette_use(&app.pal, 0xF81F);
        app_save_config(&app);
        app_dispose(&app);
        if (app_init(&b) != 0) {
            printf("FATAL: second init failed\n");
            return 1;
        }
        b.help = 0;
        CHECK(b.pal.cur == 0xF81F, "colour memory: current colour restored");
        CHECK(b.pal.n_recent > 0 && b.pal.recent[0] == 0xF81F,
              "colour memory: recent list restored");
        CHECK(b.size == app.size && b.opacity == app.opacity &&
              b.flow == app.flow, "brush: settings restored");
        shot(&b, "07_restart.bmp");
        app = b;
    }

    /* 11 - project save / load */
    {
        int ok_save, ok_load;

        app.opacity = 100;
        app.flow = 100;
        app.size = 1;
        app.cv.active = 1;
        key(&app, K_1);
        stroke(&app, 120, 120, 120, 120);
        ok_save = app_save_project(&app, "test.cpc");
        CHECK(ok_save == 0, "project: saved");
        key(&app, K_9);
        CHECK(px(&app, 60, 60) == BG_COLOR, "project: layer cleared");
        ok_load = app_load_project(&app, "test.cpc");
        CHECK(ok_load == 0, "project: loaded");
        CHECK(px(&app, 60, 60) == 0xF81F, "project: pixels restored");
    }

    /* 12 - BMP export */
    {
        FILE *f;
        unsigned char h[64];

        CHECK(app_export_bmp(&app, "test.bmp") == 0, "bmp: exported");
        f = fopen("tests/out/test.bmp", "rb");
        CHECK(f != NULL, "bmp: file exists");
        if (f) {
            size_t n = fread(h, 1, sizeof(h), f);
            CHECK(n >= 54, "bmp: header readable");
            CHECK(h[0] == 'B' && h[1] == 'M', "bmp: magic");
            CHECK((h[28] | (h[29] << 8)) == 24, "bmp: 24 bpp");
            CHECK((h[18] | (h[19] << 8)) == CP_W, "bmp: width 160");
            CHECK((h[22] | (h[23] << 8)) == CP_H, "bmp: height 240");
            fclose(f);
        }
    }

    /* 13 - BMP import */
    {
        app.opacity = 100;
        app.flow = 100;
        app.size = 8;
        app.cv.active = 0;
        app.vis[0] = 1;
        app.vis[1] = 0;                        /* only the bottom layer */
        canvas_clear(&app.cv, 0, BG_COLOR);
        app.pal.cur = 0xF800;
        stroke(&app, 100, 100, 140, 140);      /* red diagonal */
        CHECK(app_export_bmp(&app, "imp.bmp") == 0, "bmp import: exported");
        canvas_clear(&app.cv, 0, BG_COLOR);
        CHECK(px(&app, 60, 60) == BG_COLOR, "bmp import: canvas cleared");
        CHECK(app_load_bmp(&app, "imp.bmp") == 0, "bmp import: loaded");
        CHECK(px(&app, 60, 60) == 0xF800, "bmp import: pixels restored");
        CHECK(app_load_bmp(&app, "does_not_exist.bmp") != 0,
              "bmp import: missing file fails cleanly");
        /* keep layer 2 hidden for the file-dialog checks below */
    }

    /* 14 - file dialog: on-screen keyboard, save / load through it */
    {
        char head[8];

        key(&app, K_6);
        CHECK(app.screen == SCREEN_FILE, "file: save dialog opened");
        CHECK(strcmp(app.fname, "cpaint.cpc") == 0, "file: default name");
        {
            cp_event e;
            memset(&e, 0, sizeof(e));
            e.type = EV_KEY;
            e.key = K_CHAR;
            e.dir = KEYDIR_DOWN;
            e.ch = 'Q';
            app_event(&app, &e);
        }
        CHECK(strcmp(app.fname, "Q") == 0, "file: first key replaces default");
        app.fname[0] = 0;
        touch(&app, KEYDIR_DOWN, 20, 90);      /* on-screen 'A' */
        CHECK(strcmp(app.fname, "A") == 0, "file: on-screen key appends");
        {
            const char *nm = "BC.CPC";
            int i;
            for (i = 0; nm[i]; i++) {
                cp_event e;
                memset(&e, 0, sizeof(e));
                e.type = EV_KEY;
                e.key = K_CHAR;
                e.dir = KEYDIR_DOWN;
                e.ch = nm[i];
                app_event(&app, &e);
            }
        }
        CHECK(strcmp(app.fname, "ABC.CPC") == 0, "file: typed name");
        key(&app, K_BACK);
        CHECK(strcmp(app.fname, "ABC.CP") == 0, "file: backspace deletes");
        {
            cp_event e;
            memset(&e, 0, sizeof(e));
            e.type = EV_KEY;
            e.key = K_CHAR;
            e.dir = KEYDIR_DOWN;
            e.ch = 'C';
            app_event(&app, &e);
        }
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "file: OK closes dialog");
        CHECK(app.toast_on == 1, "file: success toast shown");
        key(&app, K_1);                        /* consumed by the toast */
        CHECK(app.toast_on == 0, "file: toast dismissed by a tap/key");
        CHECK(plat_read_file("ABC.CPC", head, sizeof(head)) > 0,
              "file: project written with the typed name");

        /* load it back through the dialog */
        key(&app, K_7);
        app.fname[0] = 0;
        {
            const char *nm = "ABC.CPC";
            int i;
            for (i = 0; nm[i]; i++) {
                cp_event e;
                memset(&e, 0, sizeof(e));
                e.type = EV_KEY;
                e.key = K_CHAR;
                e.dir = KEYDIR_DOWN;
                e.ch = nm[i];
                app_event(&app, &e);
            }
        }
        key(&app, K_EXE);
        CHECK(app.screen == SCREEN_MAIN, "file: load dialog closed");
        CHECK(app.toast_on == 1, "file: load toast shown");
        key(&app, K_1);
        CHECK(app.toast_on == 0, "file: load toast dismissed");
        CHECK(px(&app, 60, 60) == 0xF800, "file: project loaded back");

        /* a .bmp name in LOAD goes through the image importer */
        key(&app, K_7);
        strcpy(app.fname, "imp.bmp");
        canvas_clear(&app.cv, 0, BG_COLOR);
        CHECK(app.cv.active == 0, "file: still on layer 1");
        key(&app, K_EXE);
        CHECK(app.toast_on == 1, "file: bmp toast shown");
        CHECK(px(&app, 60, 60) == 0xF800, "file: .bmp name imports image");
        key(&app, K_1);
        app.vis[1] = 1;
    }

    app_dispose(&app);

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
