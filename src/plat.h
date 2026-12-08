/* plat.h - thin platform layer: framebuffer, input, files */
#pragma once

#include "cp.h"

uint16_t *plat_fb(void);
void plat_present(void);
int  plat_poll(cp_event *ev);           /* blocks until an event */
int  plat_poll_nowait(cp_event *ev);    /* 0 when nothing is pending */
int  plat_read_file(const char *name, void *buf, int maxlen);
int  plat_write_file(const char *name, const void *buf, int len);
