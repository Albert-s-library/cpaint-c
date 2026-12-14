/* demo_shots.c - renders the screenshots used in the README and in the
 * ClassPad.Dev store entry.  Not part of the test suite; build it by hand:
 *
 *   gcc -std=c11 -O2 -Isrc -Iplatform -Iplatform/host \
 *       src/core.c src/ui.c src/app.c src/fileio.c src/color.c src/sfmt.c \
 *       platform/host/plat_host.c tests/demo_shots.c -o build/pixelstudio_demo_shots.exe
 *   ./build/pixelstudio_demo_shots.exe
 *   python tools/bmp2png.py --docs        # BMP -> PNG, copy the docs/store set
 *
 * The pictures are written to tests/out/ as BMP (320x528, native size).
 */
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "color.h"
#include "core.h"
#include "ui.h"
#include "plat.h"
#include "plat_host.h"

static void shot(cp_app *a, const char *name)
{
    char path[128];
    app_render_only(a);
    snprintf(path, sizeof(path), "tests/out/%s.bmp", name);
    host_save_bmp(path);
}

/* a Mondrian style composition: black rules + flat colour fields */
static void paint_demo(cp_app *a)
{
    cp_canvas *c = &a->cv;

    canvas_clear(c, 0, BG_COLOR);
    canvas_blank(c, 1);
    c->active = 0;
    a->vis[0] = 1;
    a->vis[1] = 1;

    /* frame + rules */
    tool_line(c, 0, 0x0000, 0, 1, 1, CP_W - 2, 1, 2);
    tool_line(c, 0, 0x0000, 0, 1, CP_H - 2, 1, CP_H - 2, 2);
    tool_line(c, 0, 0x0000, 0, CP_W - 2, 1, CP_W - 2, CP_H - 2, 2);
    tool_line(c, 0, 0x0000, 0, 1, CP_H - 2, CP_W - 2, CP_H - 2, 2);
    tool_line(c, 0, 0x0000, 0, 52, 0, 52, CP_H - 1, 3);
    tool_line(c, 0, 0x0000, 0, 112, 0, 112, 152, 3);
    tool_line(c, 0, 0x0000, 0, 0, 84, CP_W - 1, 84, 3);
    tool_line(c, 0, 0x0000, 0, 0, 172, CP_W - 1, 172, 3);
    tool_line(c, 0, 0x0000, 0, 112, 200, 112, 240, 3);
    tool_line(c, 0, 0x0000, 0, 112, 200, 160, 200, 3);

    /* colour fields */
    tool_fill(c, 0, 0xF800, 255, 20, 30);     /* red     */
    tool_fill(c, 0, 0x001F, 255, 20, 120);    /* blue    */
    tool_fill(c, 0, 0xFFC0, 255, 135, 110);   /* yellow  */
    tool_fill(c, 0, 0x0000, 255, 135, 220);   /* black   */
    tool_fill(c, 0, 0x8410, 255, 80, 200);    /* grey    */

    /* a hand drawn squiggle on the top layer, to show the smoothing */
    c->active = 1;
    a->pal.cur = 3;                            /* red */
    a->size = 4;
    a->opacity = 100;
    a->flow = 100;
    {
        int pts[][2] = { {20, 40}, {60, 12}, {96, 60}, {132, 16}, {140, 44} };
        int i2;
        for (i2 = 1; i2 < (int)(sizeof(pts) / sizeof(pts[0])); i2++)
            tool_line(c, 1, 0xF800, 0, pts[i2 - 1][0], pts[i2 - 1][1],
                      pts[i2][0], pts[i2][1], 4);
    }
    /* a couple of undo steps so the status box shows real counters */
    undo_push_rect(&a->undo, &a->cv, 0, 0, 0, CP_W, CP_H);
    undo_push_rect(&a->undo, &a->cv, 1, 0, 0, CP_W, CP_H);
    c->active = 0;                             /* layer 1 is the active one */
    app_invalidate_all(a);
}

/* 50% alpha on the top layer over the paper: the README's alpha example */
static void paint_alpha_demo(cp_app *a)
{
    cp_canvas *c = &a->cv;

    canvas_clear(c, 0, BG_COLOR);
    canvas_blank(c, 1);
    tool_line(c, 0, 0x0000, 0, 8, 36, 62, 36, 14);      /* black bar on the sheet */
    tool_line(c, 0, 0xFFC0, 0, 20, 58, 76, 58, 14);     /* yellow bar            */
    tool_line(c, 1, 0xF800, 0, 84, 18, 18, 84, 12);     /* red stroke, 50% alpha */
    {
        size_t i, n = (size_t)CP_W * CP_H;
        for (i = 0; i < n; i++)
            if (c->l[1].a[i] == ALPHA_OPAQUE)
                c->l[1].a[i] = 128;                     /* half transparent */
    }
    c->active = 1;
    a->vis[0] = 1;
    a->vis[1] = 1;
    a->size = 12;
    a->opacity = 50;
    undo_push_rect(&a->undo, &a->cv, 1, 0, 0, CP_W, CP_H);
    app_invalidate_all(a);
}

int main(void)
{
    cp_app a;

    host_set_dir("tests/out");
    host_remove("pixelstudio.cfg");        /* always start from the defaults */
    host_set_battery_cv(574);         /* a plausible fresh-cell reading  */
    if (app_init(&a) != 0)
        return 1;
    a.screen = SCREEN_MAIN;
    a.sel_state = SEL_NONE;
    a.zoom = 2;
    a.pan_x = 0;
    a.pan_y = 0;
    a.maps_dirty = 1;

    paint_demo(&a);
    shot(&a, "store_draw");

    app_menu_open(&a);
    a.box_side = 0;
    app_invalidate_all(&a);
    shot(&a, "store_menu");
    shot(&a, "00_menu");
    shot(&a, "04_menu");

    /* selection bar over the red field */
    a.screen = SCREEN_MAIN;
    a.sel_state = SEL_READY;
    a.sel_x0 = 26;
    a.sel_y0 = 42;
    a.sel_x1 = 106;
    a.sel_y1 = 126;
    a.sel_drag = 0;
    app_invalidate_all(&a);
    shot(&a, "store_select");
    shot(&a, "14_selbar");
    a.sel_state = SEL_NONE;

    /* colour screen */
    app_color_open(&a);
    a.ce.mode = 1;
    a.ce.r = 24;
    a.ce.g = 6;
    a.ce.b = 2;
    shot(&a, "store_color");
    shot(&a, "06_color");

    /* brush screen */
    app_brush_open(&a);
    a.size = 6;
    a.spacing = 2;
    a.opacity = 60;
    a.flow = 25;
    shot(&a, "store_brush");
    shot(&a, "07_brush");

    /* file dialog */
    a.screen = SCREEN_MAIN;
    app_file_open(&a, FILE_SAVE);
    strcpy(a.fname, "mondrian.cpc");
    a.file_fresh = 0;
    shot(&a, "store_file");
    shot(&a, "08_file");

    /* 8x zoom of the drawing, grid visible */
    a.screen = SCREEN_MAIN;
    a.zoom = 8;
    a.pan_x = 40 * 8 - 160;
    a.pan_y = 20 * 8 - 240;
    a.maps_dirty = 1;
    app_invalidate_all(&a);
    shot(&a, "store_zoom");
    shot(&a, "04_zoom8");

    /* the shape picker page */
    app_shape_open(&a);
    a.shape = SHAPE_NONE;
    shot(&a, "store_shape");
    shot(&a, "10_shape");

    /* half transparent top layer */
    a.screen = SCREEN_MAIN;
    a.zoom = 2;
    a.pan_x = 0;
    a.pan_y = 0;
    a.maps_dirty = 1;
    paint_alpha_demo(&a);
    shot(&a, "12_alpha");

    app_dispose(&a);
    printf("wrote store_*.bmp and the docs set to tests/out\n");
    return 0;
}
