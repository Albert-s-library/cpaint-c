/* fileio.c - colour memory, project save/load and 24-bit BMP export */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"

#define CFG_SIZE 40
#define PROJ_MAGIC0 'C'
#define PROJ_MAGIC1 'P'
#define PROJ_MAGIC2 'C'

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t get32s(const uint8_t *p)
{
    return (int32_t)get32(p);
}

/* ------------------------------------------------------- colour memory */

int app_save_config(cp_app *a)
{
    uint8_t buf[CFG_SIZE];
    int i;

    memset(buf, 0, sizeof(buf));
    buf[0] = 'C';
    buf[1] = 'P';
    buf[2] = 'C';
    buf[3] = '2';
    buf[4] = 2;                    /* version */
    buf[5] = (uint8_t)a->pal.n_recent;
    put16(&buf[6], a->pal.cur);
    for (i = 0; i < CP_RECENT; i++)
        put16(&buf[8 + i * 2], a->pal.recent[i]);
    buf[24] = (uint8_t)a->tool;
    buf[25] = (uint8_t)a->size;
    buf[26] = (uint8_t)a->spacing;
    buf[27] = (uint8_t)a->opacity;
    buf[28] = (uint8_t)a->flow;
    buf[29] = (uint8_t)a->zoom;
    buf[30] = (uint8_t)a->cv.active;
    buf[31] = (uint8_t)(a->vis[0] ? 1 : 0);
    buf[32] = (uint8_t)(a->vis[1] ? 1 : 0);

    return plat_write_file(CPC_CONFIG_FILE, buf, CFG_SIZE) == CFG_SIZE ? 0 : -1;
}

static int zoom_valid(int z)
{
    return z == 2 || z == 3 || z == 4 || z == 6 || z == 8;
}

int app_load_config(cp_app *a)
{
    uint8_t buf[CFG_SIZE];
    int n, i;

    n = plat_read_file(CPC_CONFIG_FILE, buf, CFG_SIZE);
    if (n != CFG_SIZE)
        return -1;
    if (buf[0] != 'C' || buf[1] != 'P' || buf[2] != 'C' || buf[3] != '2')
        return -1;

    a->pal.n_recent = buf[5] > CP_RECENT ? CP_RECENT : buf[5];
    a->pal.cur = get16(&buf[6]);
    for (i = 0; i < CP_RECENT; i++)
        a->pal.recent[i] = get16(&buf[8 + i * 2]);

    a->tool = buf[24] < TOOL_COUNT ? buf[24] : TOOL_PENCIL;
    a->size = (buf[25] >= 1 && buf[25] <= 16) ? buf[25] : 1;
    a->spacing = (buf[26] >= 1 && buf[26] <= 16) ? buf[26] : 1;
    a->opacity = buf[27] <= 100 ? buf[27] : 100;
    a->flow = buf[28] <= 100 ? buf[28] : 100;
    a->zoom = zoom_valid(buf[29]) ? buf[29] : 2;
    a->cv.active = buf[30] < CP_LAYERS ? buf[30] : 0;
    a->vis[0] = buf[31] ? 1 : 0;
    a->vis[1] = buf[32] ? 1 : 0;
    return 0;
}

/* ---------------------------------------------------------- project */

#define PROJ_HEAD 10
#define LAYER_BYTES ((size_t)CP_W * CP_H * 2 + (size_t)CP_W * CP_H)
#define PROJ_SIZE (PROJ_HEAD + CP_LAYERS * LAYER_BYTES)

int app_save_project(cp_app *a, const char *name)
{
    uint8_t *buf;
    size_t off;
    int l, i;
    int ok;

    buf = (uint8_t *)malloc(PROJ_SIZE);
    if (!buf)
        return -1;
    memset(buf, 0, PROJ_HEAD);
    buf[0] = PROJ_MAGIC0;
    buf[1] = PROJ_MAGIC1;
    buf[2] = PROJ_MAGIC2;
    buf[3] = '0';
    buf[4] = 1;
    buf[5] = CP_LAYERS;
    put16(&buf[6], (uint16_t)CP_W);
    put16(&buf[8], (uint16_t)CP_H);

    off = PROJ_HEAD;
    for (l = 0; l < CP_LAYERS; l++) {
        for (i = 0; i < CP_W * CP_H; i++) {
            put16(&buf[off], a->cv.l[l].col[i]);
            off += 2;
        }
        memcpy(&buf[off], a->cv.l[l].msk, (size_t)CP_W * CP_H);
        off += (size_t)CP_W * CP_H;
    }

    ok = plat_write_file(name, buf, (int)PROJ_SIZE) == (int)PROJ_SIZE;
    free(buf);
    return ok ? 0 : -1;
}

int app_load_project(cp_app *a, const char *name)
{
    uint8_t *buf;
    size_t off;
    int l, i;
    int n;

    buf = (uint8_t *)malloc(PROJ_SIZE);
    if (!buf)
        return -1;
    n = plat_read_file(name, buf, (int)PROJ_SIZE);
    if (n != (int)PROJ_SIZE || buf[0] != 'C' || buf[1] != 'P' ||
        buf[2] != 'C' || buf[3] != '0' ||
        get16(&buf[6]) != CP_W || get16(&buf[8]) != CP_H) {
        free(buf);
        return -1;
    }

    off = PROJ_HEAD;
    for (l = 0; l < CP_LAYERS; l++) {
        for (i = 0; i < CP_W * CP_H; i++) {
            a->cv.l[l].col[i] = get16(&buf[off]);
            off += 2;
        }
        memcpy(a->cv.l[l].msk, &buf[off], (size_t)CP_W * CP_H);
        off += (size_t)CP_W * CP_H;
    }
    free(buf);
    a->dirty = 1;
    return 0;
}

/* -------------------------------------------------------------- BMP */

int app_export_bmp(cp_app *a, const char *name)
{
    const int row = CP_W * 3;         /* 480 bytes, already 4-aligned */
    const int data_size = row * CP_H;
    const int file_size = 54 + data_size;
    uint8_t *buf;
    int x, y;
    int ok;

    buf = (uint8_t *)calloc(1, (size_t)file_size);
    if (!buf)
        return -1;

    /* BITMAPFILEHEADER */
    buf[0] = 'B';
    buf[1] = 'M';
    buf[2] = (uint8_t)(file_size & 0xFF);
    buf[3] = (uint8_t)((file_size >> 8) & 0xFF);
    buf[4] = (uint8_t)((file_size >> 16) & 0xFF);
    buf[5] = (uint8_t)((file_size >> 24) & 0xFF);
    buf[10] = 54;                     /* pixel data offset */

    /* BITMAPINFOHEADER */
    buf[14] = 40;
    buf[18] = (uint8_t)(CP_W & 0xFF);
    buf[19] = (uint8_t)((CP_W >> 8) & 0xFF);
    buf[22] = (uint8_t)(CP_H & 0xFF);
    buf[23] = (uint8_t)((CP_H >> 8) & 0xFF);
    buf[26] = 1;                      /* planes */
    buf[28] = 24;                     /* bpp */
    buf[34] = (uint8_t)(data_size & 0xFF);
    buf[35] = (uint8_t)((data_size >> 8) & 0xFF);
    buf[36] = (uint8_t)((data_size >> 16) & 0xFF);
    buf[37] = (uint8_t)((data_size >> 24) & 0xFF);

    for (y = 0; y < CP_H; y++) {
        int sy = CP_H - 1 - y;        /* BMP rows are bottom-up */
        uint8_t *dst = buf + 54 + (size_t)y * row;
        for (x = 0; x < CP_W; x++) {
            uint16_t c = canvas_composite(&a->cv, a->vis, x, sy);
            uint8_t r = (uint8_t)(((c >> 11) & 0x1F) << 3);
            uint8_t g = (uint8_t)(((c >> 5) & 0x3F) << 2);
            uint8_t b = (uint8_t)((c & 0x1F) << 3);
            dst[x * 3 + 0] = b;       /* BGR */
            dst[x * 3 + 1] = g;
            dst[x * 3 + 2] = r;
        }
    }

    ok = plat_write_file(name, buf, file_size) == file_size;
    free(buf);
    return ok ? 0 : -1;
}

/* ---------------------------------------------------------- BMP import */

#define BMP_MAX_BYTES (512 * 1024)

int app_load_bmp(cp_app *a, const char *name)
{
    uint8_t *buf;
    int n, off, w, h, bpp, comp, stride, x, y, top_down = 0;

    buf = (uint8_t *)malloc(BMP_MAX_BYTES);
    if (!buf)
        return -1;
    n = plat_read_file(name, buf, BMP_MAX_BYTES);
    if (n < 54 || buf[0] != 'B' || buf[1] != 'M') {
        free(buf);
        return -1;
    }
    off = (int)get32(buf + 10);
    if ((int)get32(buf + 14) < 40) {        /* BITMAPINFOHEADER */
        free(buf);
        return -1;
    }
    w = (int)get32s(buf + 18);
    h = (int)get32s(buf + 22);
    if (h < 0) {
        top_down = 1;
        h = -h;
    }
    bpp = get16(buf + 28);
    comp = (int)get32(buf + 30);
    if (w <= 0 || h <= 0 || comp != 0 || (bpp != 24 && bpp != 32)) {
        free(buf);
        return -1;
    }
    stride = ((w * bpp + 31) / 32) * 4;
    if (off + stride * h > n || off < 54) {
        free(buf);
        return -1;
    }

    undo_push(&a->undo, &a->cv);
    for (y = 0; y < CP_H; y++) {
        int sy = y * h / CP_H;
        int row = top_down ? sy : (h - 1 - sy);
        const uint8_t *p = buf + off + (size_t)row * stride;
        for (x = 0; x < CP_W; x++) {
            int sx = x * w / CP_W;
            const uint8_t *q = p + (size_t)sx * (bpp / 8);
            size_t i = (size_t)y * CP_W + x;
            a->cv.l[a->cv.active].col[i] = cp_rgb(q[2], q[1], q[0]);
            a->cv.l[a->cv.active].msk[i] = 0xFF;
        }
    }
    free(buf);
    a->dirty = 1;
    return 0;
}
