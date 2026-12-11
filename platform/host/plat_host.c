/* plat_host.c - desktop platform layer: memory framebuffer, plain files,
 * BMP snapshots for tests.  No window, no input device: tests inject events
 * straight into the application. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define HOST_MKDIR(d) _mkdir(d)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define HOST_MKDIR(d) mkdir(d, 0755)
#endif

#include "plat.h"
#include "plat_host.h"

static uint16_t g_fb[SCREEN_W * SCREEN_H];
static char g_dir[260] = "host_out";
static int g_px0, g_py0, g_px1, g_py1;   /* rect of the last present */
static int g_bat_cv = 555;               /* pretend reading, see plat_battery_cv */

/* log of the recent presents: lets a test prove that the counters are pushed
 * as their own little rectangle and that a stroke never pushes the screen */
#define PRESENT_LOG 24
static int g_present[PRESENT_LOG][4];
static int g_present_n;

struct plat_file {
    FILE *fp;
    long size;
};

struct plat_wfile {
    FILE *fp;
    int failed;
};

uint16_t *plat_fb(void)
{
    return g_fb;
}

static void log_present(int x0, int y0, int x1, int y1)
{
    if (g_present_n < PRESENT_LOG) {
        g_present[g_present_n][0] = x0;
        g_present[g_present_n][1] = y0;
        g_present[g_present_n][2] = x1;
        g_present[g_present_n][3] = y1;
        g_present_n++;
    }
}

void plat_present(void)
{
    g_px0 = 0;
    g_py0 = 0;
    g_px1 = SCREEN_W;
    g_py1 = SCREEN_H;
    log_present(0, 0, SCREEN_W, SCREEN_H);
}

void plat_present_rect(int x0, int y0, int x1, int y1)
{
    g_px0 = x0;
    g_py0 = y0;
    g_px1 = x1;
    g_py1 = y1;
    log_present(x0, y0, x1, y1);
}

/* what the last present covered: lets the tests prove that a stroke only
 * pushes a small rectangle */
void host_last_present(int *x0, int *y0, int *x1, int *y1)
{
    if (x0) *x0 = g_px0;
    if (y0) *y0 = g_py0;
    if (x1) *x1 = g_px1;
    if (y1) *y1 = g_py1;
}

void host_reset_presents(void)
{
    g_present_n = 0;
}

int host_present_count(void)
{
    return g_present_n;
}

void host_present_at(int i, int *x0, int *y0, int *x1, int *y1)
{
    if (i < 0 || i >= g_present_n) {
        if (x0) *x0 = -1;
        if (y0) *y0 = -1;
        if (x1) *x1 = -1;
        if (y1) *y1 = -1;
        return;
    }
    if (x0) *x0 = g_present[i][0];
    if (y0) *y0 = g_present[i][1];
    if (x1) *x1 = g_present[i][2];
    if (y1) *y1 = g_present[i][3];
}

void plat_sleep(int ms)
{
    (void)ms;
}

int plat_any_key_down(void)
{
    return 0;
}

int plat_key_down_known(void)
{
    return 0;   /* the tests inject press and release pairs themselves */
}

/* the desktop has no ADC: a fixed reading keeps the menu layout testable */
int plat_battery_cv(void)
{
    return g_bat_cv;
}

void host_set_battery_cv(int cv)
{
    g_bat_cv = cv;
}

int plat_poll(cp_event *ev)
{
    (void)ev;
    return 0;
}

int plat_poll_nowait(cp_event *ev)
{
    (void)ev;
    return 0;
}

void host_reset(void)
{
    memset(g_fb, 0, sizeof(g_fb));
}

void host_set_dir(const char *dir)
{
    snprintf(g_dir, sizeof(g_dir), "%s", dir);
    HOST_MKDIR(g_dir);
}

static void full_path(char *out, size_t n, const char *name)
{
    snprintf(out, n, "%s/%s", g_dir, name);
}

void host_remove(const char *name)
{
    char path[320];
    full_path(path, sizeof(path), name);
    remove(path);
}

/* -------------------------------------------------------------- files */

plat_file *plat_open(const char *name)
{
    char path[320];
    plat_file *f;
    FILE *fp;

    full_path(path, sizeof(path), name);
    fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    f = (plat_file *)malloc(sizeof(*f));
    if (!f) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    fseek(fp, 0, SEEK_END);
    f->size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    return f;
}

void plat_close(plat_file *f)
{
    if (!f)
        return;
    fclose(f->fp);
    free(f);
}

int plat_size(plat_file *f)
{
    return f ? (int)f->size : -1;
}

int plat_read_at(plat_file *f, int off, void *buf, int len)
{
    if (!f || off < 0 || len < 0 || (long)off + len > f->size)
        return -1;
    if (fseek(f->fp, (long)off, SEEK_SET) != 0)
        return -1;
    if (len == 0)
        return 0;
    if ((int)fread(buf, 1, (size_t)len, f->fp) != len)
        return -1;
    return len;
}

plat_wfile *plat_wopen(const char *name)
{
    char path[320];
    plat_wfile *f;
    FILE *fp;

    full_path(path, sizeof(path), name);
    fp = fopen(path, "wb");
    if (!fp)
        return NULL;
    f = (plat_wfile *)malloc(sizeof(*f));
    if (!f) {
        fclose(fp);
        return NULL;
    }
    f->fp = fp;
    f->failed = 0;
    return f;
}

int plat_write(plat_wfile *f, const void *buf, int len)
{
    if (!f || f->failed)
        return -1;
    if (len > 0 && (int)fwrite(buf, 1, (size_t)len, f->fp) != len) {
        f->failed = 1;
        return -1;
    }
    return len;
}

int plat_wclose(plat_wfile *f)
{
    int ok;
    if (!f)
        return -1;
    ok = fclose(f->fp) == 0 && !f->failed;
    free(f);
    return ok ? 0 : -1;
}

int plat_read_file(const char *name, void *buf, int maxlen)
{
    plat_file *f = plat_open(name);
    int n;

    if (!f)
        return -1;
    n = plat_size(f);
    if (n > maxlen)
        n = maxlen;
    if (plat_read_at(f, 0, buf, n) != n)
        n = -1;
    plat_close(f);
    return n;
}

int plat_write_file(const char *name, const void *buf, int len)
{
    plat_wfile *f = plat_wopen(name);
    int ok;

    if (!f)
        return -1;
    ok = plat_write(f, buf, len);
    if (plat_wclose(f) != 0 || ok != len)
        return -1;
    return len;
}

/* Write the 320x528 framebuffer as a 24-bit BMP (for eyeballing tests). */
int host_save_bmp(const char *path)
{
    const int row = SCREEN_W * 3;
    const int data_size = row * SCREEN_H;
    const int file_size = 54 + data_size;
    uint8_t *buf;
    int x, y;
    FILE *f;

    buf = (uint8_t *)calloc(1, (size_t)file_size);
    if (!buf)
        return -1;
    buf[0] = 'B';
    buf[1] = 'M';
    buf[2] = (uint8_t)(file_size & 0xFF);
    buf[3] = (uint8_t)((file_size >> 8) & 0xFF);
    buf[4] = (uint8_t)((file_size >> 16) & 0xFF);
    buf[5] = (uint8_t)((file_size >> 24) & 0xFF);
    buf[10] = 54;
    buf[14] = 40;
    buf[18] = (uint8_t)(SCREEN_W & 0xFF);
    buf[19] = (uint8_t)((SCREEN_W >> 8) & 0xFF);
    buf[22] = (uint8_t)(SCREEN_H & 0xFF);
    buf[23] = (uint8_t)((SCREEN_H >> 8) & 0xFF);
    buf[26] = 1;
    buf[28] = 24;
    buf[34] = (uint8_t)(data_size & 0xFF);
    buf[35] = (uint8_t)((data_size >> 8) & 0xFF);
    buf[36] = (uint8_t)((data_size >> 16) & 0xFF);
    buf[37] = (uint8_t)((data_size >> 24) & 0xFF);

    for (y = 0; y < SCREEN_H; y++) {
        uint8_t *dst = buf + 54 + (size_t)y * row;
        int sy = SCREEN_H - 1 - y;
        for (x = 0; x < SCREEN_W; x++) {
            uint16_t c = g_fb[sy * SCREEN_W + x];
            dst[x * 3 + 0] = (uint8_t)((c & 0x1F) << 3);
            dst[x * 3 + 1] = (uint8_t)(((c >> 5) & 0x3F) << 2);
            dst[x * 3 + 2] = (uint8_t)(((c >> 11) & 0x1F) << 3);
        }
    }

    f = fopen(path, "wb");
    if (!f) {
        free(buf);
        return -1;
    }
    fwrite(buf, 1, (size_t)file_size, f);
    fclose(f);
    free(buf);
    return 0;
}
