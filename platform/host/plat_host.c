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

uint16_t *plat_fb(void)
{
    return g_fb;
}

void plat_present(void)
{
    /* nothing to do on the host */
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

void host_remove(const char *name);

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

int plat_read_file(const char *name, void *buf, int maxlen)
{
    char path[320];
    FILE *f;
    size_t n;
    full_path(path, sizeof(path), name);
    f = fopen(path, "rb");
    if (!f)
        return -1;
    n = fread(buf, 1, (size_t)maxlen, f);
    fclose(f);
    return (int)n;
}

int plat_write_file(const char *name, const void *buf, int len)
{
    char path[320];
    FILE *f;
    size_t n;
    full_path(path, sizeof(path), name);
    f = fopen(path, "wb");
    if (!f)
        return -1;
    n = fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return (int)n;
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
