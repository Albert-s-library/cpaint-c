/* main.c - HollyHock-3 entry point */
#include <appdef.h>

#include "app.h"
#include "plat.h"

APP_NAME("CPaint-C")
APP_DESCRIPTION("Pixel painter: 2 alpha layers, undo/redo, selection, zoom")
APP_AUTHOR("classpad workspace")
APP_VERSION("1.2.2")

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

        /* 5. block until something happens */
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
