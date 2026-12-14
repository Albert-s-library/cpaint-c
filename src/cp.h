/* cp.h - shared types and configuration for PixelStudio */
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
#define CP_SLOTS 16         /* cells in the colour bar at the bottom */
#define CP_SHAPE_CELL 15    /* the last cell is the shape button, not a colour */
#define CP_COLOR_SLOTS 15   /* colour cells 0..14 */
#define PAL_FIXED 2         /* slot 0 = black, 1 = white, the rest are yours */
#define UNDO_MAX_STEPS 8

#define BG_COLOR 0xFFFFu    /* paper white, RGB565 */
#define ALPHA_OPAQUE 255

/* Battery gauge in centivolts.  These are Casio's own four levels, the ones the
 * OS (and the WinCE port) show: 3.47 V = 0 %, 3.83 V = 33 %, 4.29 V = 67 %,
 * 4.75 V = 100 %.  One ADC count is about 10 mV of pack voltage, so 4.29 V
 * reads as 67 % - the old 4.40..6.00 V ramp showed 0 % at 4.3 V. */
#define BAT_L0_CV 347
#define BAT_L1_CV 383
#define BAT_L2_CV 429
#define BAT_L3_CV 475

/* tools (also the 1..6 key order) */
enum {
    TOOL_PENCIL = 0,
    TOOL_ERASER,
    TOOL_FILL,
    TOOL_PICK,
    TOOL_SELECT,
    TOOL_PAN,
    TOOL_COUNT
};

/* events, platform independent */
enum { EV_KEY = 0, EV_TOUCH = 1 };
enum { KEYDIR_DOWN = 1, KEYDIR_UP = 2, KEYDIR_HELD = 3 };

enum {
    K_UP = 0, K_DOWN, K_LEFT, K_RIGHT,
    K_EXE, K_ADD, K_SUB,
    K_EQUALS,       /* '='  : switch active layer          */
    K_Z,            /* 'z'  : undo                         */
    K_X,            /* 'x'  : show/hide the active layer   */
    K_CARET,        /* '^'  : redo                         */
    K_REDO,         /* PC helper key (R)                   */
    K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0,
    K_BACK, K_CLEAR, K_CHAR, K_OTHER
};

typedef struct {
    int type;   /* EV_KEY / EV_TOUCH */
    int key;    /* K_* when type == EV_KEY */
    int dir;    /* KEYDIR_* */
    int x, y;   /* touch position, screen pixels */
    int ch;     /* printable character fora text field (0 = none) */
} cp_event;

/* RGB888 -> RGB565 */
static inline uint16_t cp_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((uint16_t)(r & 0xF8) << 8) |
                      ((uint16_t)(g & 0xFC) << 3) |
                      ((uint16_t)b >> 3));
}
