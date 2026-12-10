/* main.c - HollyHock-3 entry point
 *
 * The application image is linked into the vbak region (0x8C052800, ~330 KB,
 * see "Overcoming the 64kb App Size Limit" in the wiki).  That region is the
 * one the OS normally uses to back the screen up, so calcInit/calcExit have to
 * take a copy of the VRAM themselves - exactly what the weak defaults in
 * sdk/calc/calc.cpp do, only through the heap instead of vbak.
 */
#include <appdef.h>
#include <sdk/calc/calc.h>
#include <sdk/os/lcd.h>

#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "plat.h"

#define VRAM_PIXELS ((size_t)320 * 528)
static uint16_t *g_vram_bak;

extern "C" void calcInit(void)
{
    if (g_vram_bak)                 /* both the weak SDK copy and ours can end up in .init_array */
        return;
    g_vram_bak = (uint16_t *)malloc(VRAM_PIXELS * sizeof(uint16_t));
    if (!g_vram_bak)
        return;
    memcpy(g_vram_bak, LCD_GetVRAMAddress(), VRAM_PIXELS * sizeof(uint16_t));
}

extern "C" void calcExit(void)
{
    if (!g_vram_bak)
        return;
    memcpy(LCD_GetVRAMAddress(), g_vram_bak, VRAM_PIXELS * sizeof(uint16_t));
    LCD_Refresh();
    free(g_vram_bak);
    g_vram_bak = NULL;
}

APP_NAME("CPaint-C")
APP_DESCRIPTION("Pixel painter: 2 alpha layers, undo/redo, selection, zoom")
APP_AUTHOR("classpad workspace")
APP_VERSION("1.3.0")

int main(void)
{
    static cp_app app;
    cp_event ev;

    if (app_init(&app) != 0)
        return 1;
    app_render(&app);              /* the menu panel is up on the first frame */

    for (;;) {
        /* 1. keep painting the recorded stroke samples, a few per frame */
        if (app_pending(&app)) {
            app_pump(&app, 6);
            if (app.dirty)
                app_render(&app);
        }

        /* 2. drain a burst of input, then redraw once */
        if (plat_poll_nowait(&ev)) {
            do {
                app_event(&app, &ev);
            } while (!app.quit && plat_poll_nowait(&ev));
            if (app.quit)
                break;
            if (app.dirty)
                app_render(&app);
            continue;
        }

        /* 3. nothing pending: catch up with the stroke queue quickly */
        if (app_pending(&app)) {
            app_pump(&app, 64);
            if (app.dirty)
                app_render(&app);
            continue;
        }

        /* 4. a held arrow/+/- repeats while the key is still down */
        if (app.rep_key >= 0) {
            if (!plat_any_key_down()) {
                app.rep_key = -1;
            } else if (app.rep_ticks++ > 2) {
                app_repeat(&app, app.rep_key);
                if (app.dirty)
                    app_render(&app);
            }
            plat_sleep(45);
            continue;
        }

        /* 5. a toast lives for about a second, then hides itself */
        if (app.toast_on) {
            plat_sleep(40);
            app_tick(&app);
            if (app.dirty)
                app_render(&app);
            continue;
        }

        /* 6. block until something happens */
        if (!plat_poll(&ev))
            break;
        do {
            app_event(&app, &ev);
        } while (!app.quit && plat_poll_nowait(&ev));
        if (app.quit)
            break;
        if (app.dirty)
            app_render(&app);
    }

    app_save_config(&app);   /* remember the colours on exit */
    app_dispose(&app);
    return 0;
}
