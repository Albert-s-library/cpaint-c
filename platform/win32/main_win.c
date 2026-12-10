/* main_win32.c - WinMain wrapper: same application, PC window instead of LCD */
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
    app_render(&app);

    while (!app.quit) {
        if (app_pending(&app)) {
            app_pump(&app, 6);
            if (app.dirty)
                app_render(&app);
        }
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
        if (app_pending(&app)) {
            app_pump(&app, 64);
            if (app.dirty)
                app_render(&app);
            continue;
        }
        if (app.toast_on) {
            plat_sleep(40);
            app_tick(&app);
            if (app.dirty)
                app_render(&app);
            continue;
        }
        if (!plat_poll(&ev))
            break;                      /* window closed */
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
