/* main_win.c - WinMain wrapper: same application, PC window instead of LCD */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "app.h"
#include "plat.h"

int plat_win_setup(HINSTANCE inst, int show);

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    static cp_app app;
    cp_event ev;

    (void)prev;
    (void)cmd;

    if (plat_win_setup(inst, show) != 0)
        return 1;

    if (app_init(&app) != 0)
        return 1;

    while (!app.quit) {
        if (!plat_poll(&ev))
            break;              /* window closed */
        do {
            app_event(&app, &ev);
        } while (!app.quit && plat_poll_nowait(&ev));

        if (app.dirty)
            app_render(&app);
    }

    app_save_config(&app);
    app_dispose(&app);
    return 0;
}
