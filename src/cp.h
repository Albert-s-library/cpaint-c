/* cp.h - shared types and configuration for CPaint-C */
#pragma once

#include <stdint.h>
#include <stddef.h>

#define CP_W 160            /* canvas width  (pixels) */
#define CP_H 240            /* canvas height (pixels) */
#define SCREEN_W 320
#define SCREEN_H 528
#define BAR_H 48            /* colour bar at the bottom */
#define VIEW_H (SCREEN_H - BAR_H)

#define CP_LAYERS 2
#define CP_PAL 8            /* fixed palette entries */
#define CP_RECENT 8         /* remembered colours */

#define UNDO_MAX_STEPS 8
#define BRUSH_COUNT 4

#define BG_COLOR 0xFFFFu    /* paper white, RGB565 */

/* tools */
enum {
    TOOL_PENCIL = 0,
    TOOL_ERASER,
    TOOL_FILL,
    TOOL_PICK,
    TOOL_PAN,
    TOOL_COUNT
};

/* events, platform independent */
enum { EV_KEY = 0, EV_TOUCH = 1 };
enum { KEYDIR_DOWN = 1, KEYDIR_UP = 2, KEYDIR_HELD = 3 };

enum {
    K_UP = 0, K_DOWN, K_LEFT, K_RIGHT,
    K_EXE, K_ADD, K_SUB,
    K_Z, K_X, K_Y,
    K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0,
    K_BACK, K_CLEAR, K_REDO, K_CHAR, K_OTHER
};

typedef struct {
    int type;   /* EV_KEY / EV_TOUCH */
    int key;    /* K_* when type == EV_KEY */
    int dir;    /* KEYDIR_* */
    int x, y;   /* touch position, screen pixels */
    int ch;     /* printable character for the file dialog (0 = none) */
} cp_event;

/* RGB888 -> RGB565 */
static inline uint16_t cp_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((uint16_t)(r & 0xF8) << 8) |
                      ((uint16_t)(g & 0xFC) << 3) |
                      ((uint16_t)b >> 3));
}
