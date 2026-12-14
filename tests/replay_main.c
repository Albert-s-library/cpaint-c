/* replay_main.c - replay a recorded event sequence through the application
 * (headless host build), printing progress so a hang can be located.
 */
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ui.h"
#include "plat_host.h"

static int key_from_vk(int vk)
{
    switch (vk) {
    case '1': return K_1;
    case '2': return K_2;
    case '3': return K_3;
    case '4': return K_4;
    case '5': return K_5;
    case '6': return K_6;
    case '7': return K_7;
    case '8': return K_8;
    case '9': return K_9;
    case '0': return K_0;
    case 0x5A: return K_Z;
    case 0x58: return K_X;
    case 0x59: return K_Y;
    case 0x0D: return K_EXE;
    case 0x25: return K_LEFT;
    case 0x26: return K_UP;
    case 0x27: return K_RIGHT;
    case 0x28: return K_DOWN;
    default: return K_OTHER;
    }
}

int main(void)
{
    cp_app app;
    FILE *f;
    char line[64];
    int idx = 0;

    host_set_dir("tests/out");
    host_remove("pixelstudio.cfg");
    if (app_init(&app) != 0) {
        printf("init failed\n");
        return 1;
    }
    app.help = 0;

    f = fopen("tests/out/replay.txt", "r");
    if (!f) {
        printf("no replay.txt\n");
        return 1;
    }

    while (fgets(line, sizeof(line), f)) {
        cp_event ev;
        char kind;
        int a, b;

        memset(&ev, 0, sizeof(ev));
        if (line[0] == 'K') {
            if (sscanf(line, "K %d", &a) != 1)
                continue;
            ev.type = EV_KEY;
            ev.dir = KEYDIR_DOWN;
            ev.key = key_from_vk(a);
        } else if ((line[0] == 'D' || line[0] == 'M' || line[0] == 'U') &&
                   sscanf(line, "%c %d %d", &kind, &a, &b) == 3) {
            ev.type = EV_TOUCH;
            ev.dir = kind == 'D' ? KEYDIR_DOWN : (kind == 'M' ? KEYDIR_HELD : KEYDIR_UP);
            ev.x = a;
            ev.y = b;
        } else {
            continue;
        }

        printf("event %d %c (%d,%d) screen=%d tool=%d zoom=%d\n",
               idx, line[0], ev.x, ev.y, app.screen, app.tool, app.zoom);
        fflush(stdout);
        app_event(&app, &ev);
        app_render_only(&app);
        idx++;
    }

    fclose(f);
    printf("replay done, %d events\n", idx);
    app_dispose(&app);
    return 0;
}
