/* plat_host.h - host-only helpers for tests (not for the calculator) */
#pragma once

#include <stdint.h>

void host_reset(void);
int  host_save_bmp(const char *path);
void host_set_dir(const char *dir);
void host_remove(const char *name);
void host_last_present(int *x0, int *y0, int *x1, int *y1);
void host_set_battery_cv(int cv);      /* what plat_battery_cv() reports */

/* log of the last presents of the frame (PRESENT_LOG entries at most) */
void host_reset_presents(void);
int  host_present_count(void);
void host_present_at(int i, int *x0, int *y0, int *x1, int *y1);
