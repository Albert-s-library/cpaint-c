/* ui.h - screen layout, hit testing and rendering */
#pragma once

#include "cp.h"
#include "app.h"

/* bottom bar buttons (8 x 40 px) */
enum {
    BTN_PEN = 0, BTN_ERASE, BTN_FILL, BTN_PICK,
    BTN_SEL, BTN_PAN, BTN_BRUSH, BTN_COLOR, BTN_COUNT
};

/* colour screen hit kinds */
enum { CH_NONE = 0, CH_HUE, CH_SAT, CH_VAL, CH_MODE, CH_OK, CH_CANCEL };

/* file dialog hit kinds */
enum { FH_NONE = 0, FH_CHAR, FH_DEL, FH_OK, FH_CANCEL, FH_CAPS };

/* shape picker hit kinds: the SHAPE_* values, plus its own close button */
#define SHAPE_HIT_CLOSE 100

/* brush screen: the EDGE row is a checkbox, tapping it toggles */
#define CH_BR_TOGGLE 120

/* full screen menu hit kinds */
enum {
    MI_NONE = 0, MI_SWAP, MI_CLOSE, MI_L1, MI_L2, MI_EYE1, MI_EYE2,
    MI_CLEAR, MI_MERGE, MI_SWITCH, MI_EXIT
};

/* selection action bar */
enum { SB_NONE = 0, SB_MOVE, SB_COPY, SB_CUT, SB_DEL, SB_PASTE, SB_DONE };
#define SELBAR_ACTIONS 6

/* prepared colour swatches on the colour screen (the last one is transparent) */
#define CP_PREP_COUNT 16

/* geometry shared with app.c and the tests */
#define CS_BAR_X 24
#define CS_BAR_W 288
#define UI_BOX_W 150
#define UI_BOX_H 36
#define UI_ROW2_Y 503            /* colour bar: the swatch strip below the tools */
#define UI_SW_W 20
#define UI_SW_H 22

void ui_render(cp_app *a);
void ui_render_rect(cp_app *a, int x0, int y0, int x1, int y1);

/* hit testing */
int  ui_bar_button(int x, int y);     /* BTN_* or -1 */
int  ui_bar_swatch(int x, int y);     /* 0..CP_COLOR_SLOTS-1 or -1 */
int  ui_bar_shape(int x, int y);      /* 1 on the shape button cell */
int  ui_color_hit(int x, int y);      /* CH_* */
int  ui_color_slot(int x, int y);     /* 0..CP_COLOR_SLOTS-1 or -1 */
int  ui_color_prep_at(int x, int y);  /* 0..CP_PREP_COUNT-1 or -1 */
void ui_color_prep_get(int i, cp_color *out);
int  ui_brush_hit(int x, int y);      /* 0..3 slider, CH_OK / CH_CANCEL, -1 */
int  ui_brush_value(int slider, int x);
int  ui_file_hit(const cp_app *a, int x, int y, int *ch);
int  ui_shape_hit(int x, int y);      /* SHAPE_* or SHAPE_HIT_CLOSE, -1 */
int  ui_menu_hit(const cp_app *a, int x, int y);   /* MI_* */
int  ui_sel_hit(int x, int y);                     /* SB_* */
/* the shape tool bar: 0 = undo point, 1 = done, -1 = miss */
int  ui_sbar_hit(int x, int y);
int  ui_box_hit(const cp_app *a, int x, int y);    /* the MENU box on the canvas */
void ui_box_rect(const cp_app *a, int *x0, int *y0, int *x1, int *y1);
int  ui_menu_bottom(void);          /* first row below the menu's last widget */

/* canvas <-> screen */
void ui_screen_to_canvas(const cp_app *a, int sx, int sy, int *cx, int *cy);
void ui_canvas_to_screen(const cp_app *a, int cx, int cy, int *sx, int *sy);

/* primitives */
int  ui_text(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale);
int  ui_text5(uint16_t *fb, int x, int y, const char *s, uint16_t col, int scale);
int  ui_text5_w(const char *s, int scale);
void ui_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t col);
void ui_frame(uint16_t *fb, int x, int y, int w, int h, uint16_t col);
void ui_swatch(uint16_t *fb, int x, int y, int w, int h, const cp_color *c);
