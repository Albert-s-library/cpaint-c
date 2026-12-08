/* ui.h - screen layout and rendering */
#pragma once

#include "cp.h"
#include "app.h"

/* bottom bar buttons */
enum {
    BTN_PEN = 0, BTN_ERASE, BTN_FILL, BTN_PICK, BTN_PAN, BTN_BRUSH, BTN_COLOR
};

/* hit kinds for the modal screens */
enum {
    CH_NONE = 0, CH_HUE, CH_SAT, CH_VAL, CH_MODE, CH_OK, CH_CANCEL
};

/* file dialog hit kinds */
enum {
    FH_NONE = 0, FH_CHAR, FH_DEL, FH_OK, FH_CANCEL
};

/* colour screen bar geometry (also used by app.c for value mapping) */
#define CS_BAR_X 24
#define CS_BAR_W 288

void ui_render(cp_app *a);
void ui_render_view_rect(cp_app *a, int x0, int y0, int x1, int y1);

/* bottom bar */
int  ui_bar_button(int x, int y);   /* BTN_* or -1 */
int  ui_bar_swatch(int x, int y);   /* 0..15 or -1 */

/* colour screen */
int  ui_color_hit(int x, int y);            /* CH_* */
int  ui_color_swatch(int x, int y);         /* 0..15 or -1 */

/* brush screen: 0..3 slider, CH_OK / CH_CANCEL, -1 */
int  ui_brush_hit(int x, int y);
int  ui_brush_value(int slider, int x);

/* file dialog: on-screen keyboard */
int  ui_file_hit(int x, int y, int *ch);

/* canvas view helpers */
void ui_screen_to_canvas(const cp_app *a, int sx, int sy, int *cx, int *cy);

/* primitives (also used by overlays) */
int  ui_text(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale);
void ui_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t col);
void ui_frame(uint16_t *fb, int x, int y, int w, int h, uint16_t col);
