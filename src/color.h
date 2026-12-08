/* color.h - colour helpers for the colour screen.
 *
 * The calculator's colour is 16 bit.  The colour screen edits 5-bit channels
 * (0..31 per channel, like CPaint), which is what fits in 15 of those bits.
 */
#pragma once

#include <stdint.h>

/* 0..31 channels -> RGB565 (green duplicated to 6 bits) */
uint16_t col_rgb555_to_565(int r, int g, int b);

/* RGB565 -> 0..31 channels */
void col_565_to_rgb555(uint16_t c, int *r, int *g, int *b);

/* h, s, v in 0..255 -> 0..31 channels */
void col_hsv_to_rgb555(int h, int s, int v, int *r, int *g, int *b);

/* rgb565 -> h, s, v in 0..255 */
void col_rgb565_to_hsv(uint16_t c, int *h, int *s, int *v);
