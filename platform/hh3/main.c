/* main.c - HollyHock-3 entry point */
#include <appdef.h>

#include "app.h"
#include "plat.h"

APP_NAME("CPaint-C")
APP_DESCRIPTION("Pixel painter: 2 layers, undo/redo, zoom, colour memory")
APP_AUTHOR("classpad workspace")
APP_VERSION("1.0.2")

int main(void)
{
    static cp_app app;
    cp_event ev;

    if (app_init(&app) != 0)
        return 1;

    for (;;) {
        /* block for the first event, then drain everything that is already
         * queued so a burst of touch samples only costs one redraw */
        if (!plat_poll(&ev))
            break;
        do {
            app_event(&app, &ev);
        } while (!app.quit && plat_poll_nowait(&ev));

        if (app.dirty)
            app_render(&app);
        if (app.quit)
            break;
    }

    app_save_config(&app);   /* remember colours on exit */
    app_dispose(&app);
    return 0;
}
