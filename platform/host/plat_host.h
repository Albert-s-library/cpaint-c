/* plat_host.h - host-only helpers for tests (not for the calculator) */
#pragma once

#include <stdint.h>

void host_reset(void);
int  host_save_bmp(const char *path);
void host_set_dir(const char *dir);
void host_remove(const char *name);
