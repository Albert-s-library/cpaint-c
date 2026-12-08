/* main.c - HollyHock-3 entry point */
#include <appdef.h>

#include "app.h"
#include "plat.h"

APP_NAME("CPaint-C")
APP_DESCRIPTION("Pixel painter: 2 layers, undo, zoom, colour memory")
APP_AUTHOR("classpad workspace")
APP_VERSION("1.0.0")

int main(void)
{
    static cp_app app;
    cp_event ev;

    if (app_init(&app) != 0)
        return 1;

    while (!app.quit) {
        if (app.dirty)
            app_render(&app);
        if (plat_poll(&ev))
            app_event(&app, &ev);
    }

    app_save_config(&app);   /* remember colours on exit */
    app_dispose(&app);
    return 0;
}
