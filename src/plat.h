/* plat.h - thin platform layer: framebuffer, input, files, sleep */
#pragma once

#include "cp.h"

uint16_t *plat_fb(void);
void plat_present(void);                                   /* whole screen   */
void plat_present_rect(int x0, int y0, int x1, int y1);    /* [x0,x1)x[y0,y1) */
int  plat_poll(cp_event *ev);           /* blocks until an event        */
int  plat_poll_nowait(cp_event *ev);    /* 0 when nothing is pending    */
void plat_sleep(int ms);                /* used by the key auto-repeat  */
int  plat_any_key_down(void);           /* for the arrow-key auto-repeat */

/* 1 when plat_any_key_down() is a trustworthy answer on this platform.  The
 * undo/redo key latch needs it: the firmware sometimes drops a key release,
 * and then Input_IsAnyKeyDown() is the only way to notice the key is gone.
 * The desktop layers rely on the release event instead. */
int  plat_key_down_known(void);

/* battery voltage in centivolts (574 = 5.74 V), -1 when the platform cannot
 * tell.  Only called when the menu opens, so it may be a slow ADC read. */
int  plat_battery_cv(void);

/* ---- read-only file handle -------------------------------------------
 * Files are read with seek+read: File_GetAddr() is documented as unsafe for
 * fragmented files, so it is not used.  Only a row / block is in RAM at a
 * time, never the whole file.                                            */
typedef struct plat_file plat_file;

plat_file *plat_open(const char *name);
void       plat_close(plat_file *f);
int        plat_size(plat_file *f);
int        plat_read_at(plat_file *f, int off, void *buf, int len);

/* ---- write handle ----------------------------------------------------- */
typedef struct plat_wfile plat_wfile;

plat_wfile *plat_wopen(const char *name);
int         plat_write(plat_wfile *f, const void *buf, int len);
int         plat_wclose(plat_wfile *f);   /* 0 on success */

/* small whole-file helpers (cfg files and the like) */
int plat_read_file(const char *name, void *buf, int maxlen);
int plat_write_file(const char *name, const void *buf, int len);
