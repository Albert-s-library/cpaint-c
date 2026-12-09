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

/* ---- read-only file handle -------------------------------------------
 * The calculators's flash is memory mapped (File_GetAddr), so a file can be
 * parsed in place instead of being copied into a huge RAM buffer.  Where
 * that is not possible the handle falls back to seek+read.               */
typedef struct plat_file plat_file;

plat_file *plat_open(const char *name);
void       plat_close(plat_file *f);
int        plat_size(plat_file *f);
int        plat_read_at(plat_file *f, int off, void *buf, int len);
const uint8_t *plat_map(plat_file *f);   /* NULL when not memory mapped */

/* ---- write handle ----------------------------------------------------- */
typedef struct plat_wfile plat_wfile;

plat_wfile *plat_wopen(const char *name);
int         plat_write(plat_wfile *f, const void *buf, int len);
int         plat_wclose(plat_wfile *f);   /* 0 on success */

/* small whole-file helpers (cfg files and the like) */
int plat_read_file(const char *name, void *buf, int maxlen);
int plat_write_file(const char *name, const void *buf, int len);
