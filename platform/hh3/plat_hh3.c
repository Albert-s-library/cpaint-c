/* plat_hh3.c - HollyHock-3 SDK platform layer for the fx-CP400 */
#include <stdio.h>
#include <string.h>

#include <sdk/os/lcd.h>
#include <sdk/os/input.h>
#include <sdk/os/file.h>

#include "plat.h"

#define STORAGE "\\\\fls0\\\\"

uint16_t *plat_fb(void)
{
    return LCD_GetVRAMAddress();
}

void plat_present(void)
{
    LCD_Refresh();
}

static int map_key(uint16_t code)
{
    switch (code) {
    case KEYCODE_UP:            return K_UP;
    case KEYCODE_DOWN:          return K_DOWN;
    case KEYCODE_LEFT:          return K_LEFT;
    case KEYCODE_RIGHT:         return K_RIGHT;
    case KEYCODE_EXE:           return K_EXE;
    case KEYCODE_PLUS:          return K_ADD;
    case KEYCODE_MINUS:         return K_SUB;
    case KEYCODE_Z:             return K_Z;
    case KEYCODE_X:             return K_X;
    case KEYCODE_Y:             return K_Y;
    case KEYCODE_1:             return K_1;
    case KEYCODE_2:             return K_2;
    case KEYCODE_3:             return K_3;
    case KEYCODE_4:             return K_4;
    case KEYCODE_5:             return K_5;
    case KEYCODE_6:             return K_6;
    case KEYCODE_7:             return K_7;
    case KEYCODE_8:             return K_8;
    case KEYCODE_9:             return K_9;
    case KEYCODE_0:             return K_0;
    case KEYCODE_POWER_CLEAR:   return K_CLEAR;
    case KEYCODE_BACKSPACE:     return K_BACK;
    default:                    return K_OTHER;
    }
}

/* wait = 1: block until an event; wait = 0: return 0 if nothing is pending */
static int poll_one(cp_event *ev, int wait)
{
    struct Input_Event in;
    static int shift_down;

    for (;;) {
        memset(&in, 0, sizeof(in));
        GetInput(&in, wait ? 0xFFFFFFFFu : 0u, 0x10u);

        if (in.type == EVENT_KEY) {
            int k;
            if (in.data.key.keyCode == KEYCODE_SHIFT) {
                shift_down = in.data.key.direction != KEY_RELEASED;
                continue;
            }
            if (in.data.key.direction != KEY_PRESSED)
                continue;
            k = map_key((uint16_t)in.data.key.keyCode);
            if (k == K_OTHER)
                continue;
            if (k == K_Z && shift_down)
                k = K_REDO;              /* SHIFT+Z = redo */
            ev->type = EV_KEY;
            ev->key = k;
            ev->dir = KEYDIR_DOWN;
            ev->x = 0;
            ev->y = 0;
            ev->ch = 0;
            return 1;
        }
        if (in.type == EVENT_TOUCH) {
            int dir;
            if (in.data.touch_single.direction == TOUCH_DOWN)
                dir = KEYDIR_DOWN;
            else if (in.data.touch_single.direction == TOUCH_HOLD_DRAG)
                dir = KEYDIR_HELD;
            else if (in.data.touch_single.direction == TOUCH_UP)
                dir = KEYDIR_UP;
            else
                continue;
            ev->type = EV_TOUCH;
            ev->dir = dir;
            ev->x = (int)in.data.touch_single.p1_x;
            ev->y = (int)in.data.touch_single.p1_y;
            ev->ch = 0;
            return 1;
        }
        if (!wait)
            return 0;
    }
}

int plat_poll(cp_event *ev)
{
    return poll_one(ev, 1);
}

int plat_poll_nowait(cp_event *ev)
{
    return poll_one(ev, 0);
}

static void storage_path(char *out, size_t n, const char *name)
{
    snprintf(out, n, STORAGE "%s", name);
}

int plat_read_file(const char *name, void *buf, int maxlen)
{
    char path[300];
    int fd, total = 0;

    storage_path(path, sizeof(path), name);
    fd = File_Open(path, FILE_OPEN_READ);
    if (fd < 0)
        return -1;
    while (total < maxlen) {
        int n = File_Read(fd, (uint8_t *)buf + total, maxlen - total);
        if (n < 0) {
            File_Close(fd);
            return -1;
        }
        if (n == 0)
            break;
        total += n;
    }
    File_Close(fd);
    return total;
}

int plat_write_file(const char *name, const void *buf, int len)
{
    char path[300];
    int fd, total = 0;

    storage_path(path, sizeof(path), name);
    fd = File_Open(path, FILE_OPEN_WRITE);
    if (fd < 0) {
        /* the file does not exist yet (or cannot be opened for writing):
         * remove a stale one and create it fresh */
        File_Remove(path);
        fd = File_Open(path, FILE_OPEN_WRITE | FILE_OPEN_CREATE);
    }
    if (fd < 0)
        return -1;
    while (total < len) {
        int n = File_Write(fd, (const uint8_t *)buf + total, len - total);
        if (n <= 0) {
            File_Close(fd);
            return -1;
        }
        total += n;
    }
    File_Flush(fd);
    File_Close(fd);
    return total;
}
