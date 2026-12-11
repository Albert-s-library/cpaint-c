/* plat_hh3.c - HollyHock-3 SDK platform layer for the fx-CP400 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sdk/os/lcd.h>
#include <sdk/os/input.h>
#include <sdk/os/file.h>

#include "plat.h"

/* Fugue paths use single backslashes: "\fls0\file" (see the SDK examples
 * and CPBoy's DIRECTORY_MAIN "\\fls0\\CPBoy\\"). */
#define STORAGE "\\fls0\\"

struct plat_file {
    int fd;
    int size;
};

struct plat_wfile {
    int fd;
    int total;
    int failed;
};

uint16_t *plat_fb(void)
{
    return LCD_GetVRAMAddress();
}

void plat_present(void)
{
    LCD_SetDrawingBounds(0, SCREEN_W - 1, 0, SCREEN_H - 1);
    LCD_Refresh();
}

/* Push only the damaged rectangle: the SPI transfer of 320x528 pixels is by
 * far the most expensive thing in a frame (338 KB), while a brush stamp only
 * needs a few KB.  LCD_SetDrawingBounds() sets the next update window. */
void plat_present_rect(int x0, int y0, int x1, int y1)
{
    unsigned xe, ye;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x0 >= x1 || y0 >= y1)
        return;
    /* pass the exclusive end so the window is right whether the controller
     * treats the bounds as inclusive or exclusive */
    xe = (unsigned)(x1 < SCREEN_W - 1 ? x1 : SCREEN_W - 1);
    ye = (unsigned)(y1 < SCREEN_H - 1 ? y1 : SCREEN_H - 1);
    LCD_SetDrawingBounds((unsigned)x0, xe, (unsigned)y0, ye);
    LCD_Refresh();
}

void plat_sleep(int ms)
{
    /* The SDK shipped in the toolchain image does not declare ETMU_Sleep, so
     * the key auto-repeat delay is a short calibrated spin instead.  It only
     * runs while a key is actually held down. */
    volatile unsigned n;
    if (ms <= 0)
        return;
    n = (unsigned)ms * 12000u;
    while (n > 0) {
        unsigned v = n;
        n = v - 1;
    }
}

int plat_any_key_down(void)
{
    return Input_IsAnyKeyDown() ? 1 : 0;
}

/* ---- battery ----------------------------------------------------------
 * sdk/os/misc.h declares Battery_GetVoltage as a *pointer* that the HollyHock
 * loader fills in at run time, i.e. the readable value only exists once the
 * OS has relocated it.  Declared here by hand (instead of including misc.h)
 * so an older SDK image without the binding still compiles; CP_NO_BATTERY
 * takes the gauge out of the image completely. */
#ifndef CP_NO_BATTERY
#ifdef __cplusplus
extern "C" {
#endif
extern int (*Battery_GetVoltage)(void);
#ifdef __cplusplus
}
#endif
#endif

int plat_key_down_known(void)
{
    return 1;                  /* Input_IsAnyKeyDown() is what the auto-repeat uses */
}

int plat_battery_cv(void)
{
#ifdef CP_NO_BATTERY
    return -1;
#else
    int (*read_voltage)(void) = Battery_GetVoltage;
    uintptr_t addr = (uintptr_t)read_voltage;
    int cv;

    /* before relocation the pointer is still the loader's placeholder
     * (0xDEADxxxx): calling it would jump into nothing */
    if (addr < (uintptr_t)0x80000000u)
        return -1;
    cv = read_voltage();
    if (cv <= 0 || cv > 900)          /* 9.00 V: nonsense for 4 AAA cells */
        return -1;
    return cv;
#endif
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
    case KEYCODE_EQUALS:        return K_EQUALS;
    case KEYCODE_Z:             return K_Z;
    case KEYCODE_X:             return K_X;
    case KEYCODE_POWER:         return K_CARET;   /* the x^y key */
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
            if (in.data.key.direction == KEY_RELEASED) {
                k = map_key((uint16_t)in.data.key.keyCode);
                if (k == K_OTHER)
                    continue;
                ev->type = EV_KEY;
                ev->key = k;
                ev->dir = KEYDIR_UP;
                ev->x = 0;
                ev->y = 0;
                ev->ch = 0;
                return 1;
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

/* ------------------------------------------------------------- read files */

plat_file *plat_open(const char *name)
{
    char path[300];
    struct File_Stat st;
    plat_file *f;
    int fd;

    storage_path(path, sizeof(path), name);
    fd = File_Open(path, FILE_OPEN_READ);
    if (fd < 0)
        return NULL;

    f = (plat_file *)malloc(sizeof(*f));
    if (!f) {
        File_Close(fd);
        return NULL;
    }
    f->fd = fd;
    f->size = -1;
    memset(&st, 0, sizeof(st));
    if (File_Fstat(fd, &st) == FILE_OK)
        f->size = (int)st.fileSize;
    if (f->size < 0) {
        File_Close(fd);
        free(f);
        return NULL;
    }
    return f;
}

void plat_close(plat_file *f)
{
    if (!f)
        return;
    File_Close(f->fd);
    free(f);
}

int plat_size(plat_file *f)
{
    return f ? f->size : -1;
}

int plat_read_at(plat_file *f, int off, void *buf, int len)
{
    int total = 0;

    if (!f || off < 0 || len < 0 || off + len > f->size)
        return -1;
    if (len == 0)
        return 0;
    if (File_Lseek(f->fd, off, FILE_SEEK_SET) < 0)
        return -1;
    while (total < len) {
        int n = File_Read(f->fd, (uint8_t *)buf + total, len - total);
        if (n <= 0)
            return -1;
        total += n;
    }
    return len;
}

/* ------------------------------------------------------------ write files */

plat_wfile *plat_wopen(const char *name)
{
    char path[300];
    plat_wfile *f;
    int fd;

    storage_path(path, sizeof(path), name);
    fd = File_Open(path, FILE_OPEN_WRITE | FILE_OPEN_CREATE);
    if (fd < 0)
        return NULL;
    f = (plat_wfile *)malloc(sizeof(*f));
    if (!f) {
        File_Close(fd);
        return NULL;
    }
    f->fd = fd;
    f->total = 0;
    f->failed = 0;
    return f;
}

int plat_write(plat_wfile *f, const void *buf, int len)
{
    int done = 0;

    if (!f || f->failed)
        return -1;
    while (done < len) {
        int n = File_Write(f->fd, (const uint8_t *)buf + done, len - done);
        if (n <= 0) {
            f->failed = 1;
            return -1;
        }
        done += n;
    }
    f->total += done;
    return done;
}

int plat_wclose(plat_wfile *f)
{
    int ok;
    if (!f)
        return -1;
    ok = File_Close(f->fd);
    ok = (ok == FILE_OK && !f->failed) ? 0 : -1;
    free(f);
    return ok;
}

int plat_read_file(const char *name, void *buf, int maxlen)
{
    plat_file *f;
    int n;

    f = plat_open(name);
    if (!f)
        return -1;
    if (f->size > maxlen)
        n = maxlen;
    else
        n = f->size;
    if (plat_read_at(f, 0, buf, n) != n)
        n = -1;
    plat_close(f);
    return n;
}

int plat_write_file(const char *name, const void *buf, int len)
{
    plat_wfile *f = plat_wopen(name);
    int ok;

    if (!f)
        return -1;
    ok = plat_write(f, buf, len);
    if (plat_wclose(f) != 0 || ok != len)
        return -1;
    return len;
}
