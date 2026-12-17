/* fileio.c - colour memory, project save/load and BMP import/export
 *
 * Everything is streamed through plat_open()/plat_read_at()/plat_write():
 * a project or a photo-sized BMP never has to fit in one RAM buffer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "plat.h"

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

#define CFG_HEAD 8
#define CFG_SIZE (CFG_HEAD + CP_SLOTS * 3)

int app_save_config(cp_app *a)
{
    uint8_t buf[CFG_SIZE];
    int i;

    memset(buf, 0, sizeof(buf));
    buf[0] = 'C';
    buf[1] = 'P';
    buf[2] = 'C';
    buf[3] = '3';
    buf[4] = 3;                        /* version */
    buf[5] = (uint8_t)a->pal.cur;
    buf[6] = (uint8_t)a->pal.edit;
    buf[7] = (uint8_t)(a->ce.mode == 1 ? 1 : 0);   /* HSV / RGB picker view */
    for (i = 0; i < CP_SLOTS; i++) {
        put16(&buf[CFG_HEAD + i * 3], a->pal.slot[i].col);
        buf[CFG_HEAD + i * 3 + 2] = a->pal.slot[i].a;
    }
    return plat_write_file(CPC_CONFIG_FILE, buf, CFG_SIZE) == CFG_SIZE ? 0 : -1;
}

int app_load_config(cp_app *a)
{
    uint8_t buf[CFG_SIZE];
    int n, i;

    n = plat_read_file(CPC_CONFIG_FILE, buf, CFG_SIZE);
    if (n != CFG_SIZE)
        return -1;
    if (buf[0] != 'C' || buf[1] != 'P' || buf[2] != 'C' || buf[3] != '3')
        return -1;

    a->pal.cur = (buf[5] < CP_COLOR_SLOTS) ? buf[5] : 0;
    a->pal.edit = (buf[6] >= PAL_FIXED && buf[6] < CP_COLOR_SLOTS) ? buf[6] : PAL_FIXED;
    a->ce.mode = (buf[7] == 1) ? 1 : 0;
    for (i = 0; i < CP_SLOTS; i++) {
        a->pal.slot[i].col = get16(&buf[CFG_HEAD + i * 3]);
        a->pal.slot[i].a = buf[CFG_HEAD + i * 3 + 2];
    }
    /* black and white are fixed; everything else is whatever the user made it.
     * (Up to 1.4 this forced slot 2 to the transparent colour on every start,
     * wiping the user's third colour.) */
    a->pal.slot[0].col = 0x0000;
    a->pal.slot[0].a = ALPHA_OPAQUE;
    a->pal.slot[1].col = 0xFFDF;
    a->pal.slot[1].a = ALPHA_OPAQUE;
    return 0;
}

/* ---------------------------------------------------------- project */

#define PROJ_HEAD 10
#define CHUNK_ROWS 8
#define CHUNK_PX (CHUNK_ROWS * CP_W)

int app_save_project(cp_app *a, const char *name)
{
    uint8_t hdr[PROJ_HEAD];
    uint8_t buf[CHUNK_PX * 2];
    plat_wfile *w;
    int l, y, x, ok = 0;

    w = plat_wopen(name);
    if (!w)
        return -1;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'C';
    hdr[1] = 'P';
    hdr[2] = 'C';
    hdr[3] = '0';
    hdr[4] = 1;
    hdr[5] = CP_LAYERS;
    put16(&hdr[6], (uint16_t)CP_W);
    put16(&hdr[8], (uint16_t)CP_H);
    if (plat_write(w, hdr, PROJ_HEAD) != PROJ_HEAD)
        ok = -1;

    for (l = 0; l < CP_LAYERS && ok == 0; l++) {
        for (y = 0; y < CP_H; y += CHUNK_ROWS) {
            int rows = (y + CHUNK_ROWS <= CP_H) ? CHUNK_ROWS : (CP_H - y);
            int n = rows * CP_W;
            for (x = 0; x < n; x++)
                put16(&buf[x * 2], a->cv.l[l].col[(size_t)(y) * CP_W + x]);
            if (plat_write(w, buf, n * 2) != n * 2) {
                ok = -1;
                break;
            }
        }
        for (y = 0; y < CP_H && ok == 0; y += CHUNK_ROWS) {
            int rows = (y + CHUNK_ROWS <= CP_H) ? CHUNK_ROWS : (CP_H - y);
            int n = rows * CP_W;
            for (x = 0; x < n; x++)
                buf[x] = a->cv.l[l].a[(size_t)(y) * CP_W + x];
            if (plat_write(w, buf, n) != n) {
                ok = -1;
                break;
            }
        }
    }
    if (plat_wclose(w) != 0)
        ok = -1;
    return ok;
}

int app_load_project(cp_app *a, const char *name)
{
    uint8_t hdr[PROJ_HEAD];
    uint8_t buf[CHUNK_PX * 2];
    plat_file *f;
    int l, y, x, size;

    f = plat_open(name);
    if (!f)
        return -1;
    size = plat_size(f);
    if (size < PROJ_HEAD ||
        plat_read_at(f, 0, hdr, PROJ_HEAD) != PROJ_HEAD ||
        hdr[0] != 'C' || hdr[1] != 'P' || hdr[2] != 'C' || hdr[3] != '0' ||
        get16(&hdr[6]) != CP_W || get16(&hdr[8]) != CP_H ||
        hdr[5] != CP_LAYERS) {
        plat_close(f);
        return -1;
    }
    if (size < PROJ_HEAD + CP_LAYERS * (CP_W * CP_H * 2 + CP_W * CP_H)) {
        plat_close(f);
        return -1;
    }

    {
        int off = PROJ_HEAD;
        for (l = 0; l < CP_LAYERS; l++) {
            for (y = 0; y < CP_H; y += CHUNK_ROWS) {
                int rows = (y + CHUNK_ROWS <= CP_H) ? CHUNK_ROWS : (CP_H - y);
                int n = rows * CP_W;
                if (plat_read_at(f, off, buf, n * 2) != n * 2) {
                    plat_close(f);
                    return -1;
                }
                for (x = 0; x < n; x++)
                    a->cv.l[l].col[(size_t)y * CP_W + x] = get16(&buf[x * 2]);
                off += n * 2;
            }
            for (y = 0; y < CP_H; y += CHUNK_ROWS) {
                int rows = (y + CHUNK_ROWS <= CP_H) ? CHUNK_ROWS : (CP_H - y);
                int n = rows * CP_W;
                if (plat_read_at(f, off, buf, n) != n) {
                    plat_close(f);
                    return -1;
                }
                memcpy(&a->cv.l[l].a[(size_t)y * CP_W], buf, (size_t)n);
                off += n;
            }
        }
    }
    plat_close(f);
    return 0;
}

/* -------------------------------------------------------------- BMP out */

int app_export_bmp(cp_app *a, const char *name)
{
    const int row = CP_W * 3;         /* 480 bytes, already 4-aligned */
    const int data_size = row * CP_H;
    const int file_size = 54 + data_size;
    uint8_t hdr[54];
    uint8_t buf[CP_W * 3];
    plat_wfile *w;
    int x, y, ok = 0;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFF);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFF);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFF);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFF);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(CP_W & 0xFF);
    hdr[19] = (uint8_t)((CP_W >> 8) & 0xFF);
    hdr[22] = (uint8_t)(CP_H & 0xFF);
    hdr[23] = (uint8_t)((CP_H >> 8) & 0xFF);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (uint8_t)(data_size & 0xFF);
    hdr[35] = (uint8_t)((data_size >> 8) & 0xFF);
    hdr[36] = (uint8_t)((data_size >> 16) & 0xFF);
    hdr[37] = (uint8_t)((data_size >> 24) & 0xFF);

    w = plat_wopen(name);
    if (!w)
        return -1;
    if (plat_write(w, hdr, 54) != 54)
        ok = -1;

    for (y = 0; y < CP_H && ok == 0; y++) {
        int sy = CP_H - 1 - y;        /* BMP rows are bottom-up */
        for (x = 0; x < CP_W; x++) {
            uint16_t c = canvas_composite(&a->cv, a->vis, x, sy);
            buf[x * 3 + 0] = (uint8_t)((c & 0x1F) << 3);
            buf[x * 3 + 1] = (uint8_t)(((c >> 5) & 0x3F) << 2);
            buf[x * 3 + 2] = (uint8_t)(((c >> 11) & 0x1F) << 3);
        }
        if (plat_write(w, buf, row) != row)
            ok = -1;
    }
    if (plat_wclose(w) != 0)
        ok = -1;
    return ok;
}

/* -------------------------------------------------------------- BMP in */

#define BMP_MAX_ROW (1024 * 64)      /* 64 KB: up to 16384 px wide at 32bpp */

typedef struct {
    int mask;
    int shift;
    int bits;
} bmp_channel;

static void mask_init(bmp_channel *ch, uint32_t mask)
{
    int shift = 0;
    int bits = 0;

    ch->mask = (int)mask;
    if (mask) {
        while (shift < 32 && ((mask >> shift) & 1u) == 0)
            shift++;
        while (shift + bits < 32 && ((mask >> (shift + bits)) & 1u) != 0)
            bits++;
    }
    ch->shift = shift;
    ch->bits = bits;
}

static int chan_value(bmp_channel *ch, uint32_t v, int target_bits)
{
    int raw;

    if (ch->bits <= 0 || ch->bits > 16)
        return 0;
    raw = (int)((v & (uint32_t)ch->mask) >> ch->shift);
    if (ch->bits <= target_bits)
        return raw << (target_bits - ch->bits);
    return raw >> (ch->bits - target_bits);
}

/* Load `name` into the active layer.  24/32/16/8/4/1 bit BMPs are accepted,
 * paletted ones through the palette in the file, compressed ones are not. */
int app_load_bmp(cp_app *a, const char *name)
{
    uint8_t hdr[128];
    uint8_t *pal = NULL;
    uint8_t *rowbuf = NULL;
    plat_file *f;
    bmp_channel chr, chg, chb;
    int size, data_off, hdr_size, core = 0;
    int w = 0, h = 0, bpp = 0, planes = 1, comp = 0, top_down = 0;
    int stride, pal_off, pal_count = 0;
    int x, y, cached = -1;
    int rc = 0;

    f = plat_open(name);
    if (!f)
        return BMP_EOPEN;
    size = plat_size(f);
    if (size < 26 || plat_read_at(f, 0, hdr, 26) != 26) {
        plat_close(f);
        return BMP_EOPEN;
    }
    if (hdr[0] != 'B' || hdr[1] != 'M') {
        plat_close(f);
        return BMP_EFMT;
    }
    data_off = (int)get32(hdr + 10);
    hdr_size = (int)get32(hdr + 14);

    if (hdr_size == 12) {                       /* OS/2 BITMAPCOREHEADER */
        w = get16(hdr + 18);
        h = get16(hdr + 20);
        planes = get16(hdr + 22);
        bpp = get16(hdr + 24);
        comp = 0;
        pal_off = 26;
        core = 1;
    } else if (hdr_size >= 16) {
        if (plat_read_at(f, 0, hdr, hdr_size >= (int)sizeof(hdr) ? (int)sizeof(hdr) : hdr_size) !=
            (hdr_size >= (int)sizeof(hdr) ? (int)sizeof(hdr) : hdr_size)) {
            plat_close(f);
            return BMP_EFMT;
        }
        w = (int)get32s(hdr + 18);
        h = (int)get32s(hdr + 22);
        planes = get16(hdr + 26);
        bpp = get16(hdr + 28);
        comp = (int)get32(hdr + 30);
        pal_off = 14 + hdr_size;
        if (h < 0) {
            top_down = 1;
            h = -h;
        }
    } else {
        plat_close(f);
        return BMP_EFMT;
    }

    if (w <= 0 || h <= 0 || planes != 1)
        rc = BMP_EFMT;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32)
        rc = BMP_EFMT;
    if (comp != 0 && comp != 3)
        rc = BMP_EFMT;
    if (comp == 3 && bpp != 16 && bpp != 32)
        rc = BMP_EFMT;
    if (rc != 0) {
        plat_close(f);
        return rc;
    }

    stride = ((w * bpp + 31) / 32) * 4;
    if (stride > BMP_MAX_ROW || h > 32767) {
        plat_close(f);
        return BMP_EBIG;
    }
    if (data_off <= 0 ||
        (uint32_t)data_off + (uint32_t)stride * (uint32_t)h > (uint32_t)size) {
        plat_close(f);
        return BMP_EFMT;
    }

    /* colour table for paletted bitmaps */
    if (bpp <= 8) {
        int entry = core ? 3 : 4;
        pal_count = (data_off - pal_off) / entry;
        if (pal_count > 256)
            pal_count = 256;
        if (pal_count <= 0) {
            plat_close(f);
            return BMP_EFMT;
        }
        pal = (uint8_t *)calloc(256 * 2, 1);
        if (!pal) {
            plat_close(f);
            return BMP_EBIG;
        }
        {
            uint8_t pb[256 * 4];
            int n = pal_count * entry;
            if (n > (int)sizeof(pb) || plat_read_at(f, pal_off, pb, n) != n) {
                free(pal);
                plat_close(f);
                return BMP_EFMT;
            }
            for (x = 0; x < pal_count; x++) {
                uint8_t b = pb[x * entry + 0];
                uint8_t g = pb[x * entry + 1];
                uint8_t r = pb[x * entry + 2];
                ((uint16_t *)pal)[x] = cp_rgb(r, g, b);
            }
            for (x = pal_count; x < 256; x++)
                ((uint16_t *)pal)[x] = 0x0000;
        }
    }

    /* channel masks */
    if (comp == 3) {
        uint8_t mb[12];
        if (plat_read_at(f, 54, mb, 12) != 12) {
            free(pal);
            plat_close(f);
            return BMP_EFMT;
        }
        mask_init(&chr, get32(mb + 0));
        mask_init(&chg, get32(mb + 4));
        mask_init(&chb, get32(mb + 8));
    } else if (bpp == 16) {
        mask_init(&chr, 0x7C00);
        mask_init(&chg, 0x03E0);
        mask_init(&chb, 0x001F);
    } else if (bpp == 32) {
        mask_init(&chr, 0x00FF0000);
        mask_init(&chg, 0x0000FF00);
        mask_init(&chb, 0x000000FF);
    } else {
        mask_init(&chr, 0);
        mask_init(&chg, 0);
        mask_init(&chb, 0);
    }

    rowbuf = (uint8_t *)malloc((size_t)stride);
    if (!rowbuf) {
        free(pal);
        plat_close(f);
        return BMP_EBIG;
    }

    for (y = 0; y < CP_H; y++) {
        int sy = (int)(((long)y * h) / CP_H);
        int src_row = top_down ? sy : (h - 1 - sy);
        long row_off = (long)data_off + (long)src_row * stride;
        size_t dst_row = (size_t)y * CP_W;

        if (src_row != cached) {
            if (plat_read_at(f, (int)row_off, rowbuf, stride) != stride) {
                rc = BMP_EOPEN;
                break;
            }
            cached = src_row;
        }
        for (x = 0; x < CP_W; x++) {
            int sx = (int)(((long)x * w) / CP_W);
            uint16_t c = 0;
            const uint8_t *p = rowbuf;
            switch (bpp) {
            case 1:
                c = ((uint16_t *)pal)[(p[sx >> 3] >> (7 - (sx & 7))) & 1];
                break;
            case 4:
                c = ((uint16_t *)pal)[(sx & 1) ? (p[sx >> 1] & 0x0F)
                                               : (p[sx >> 1] >> 4)];
                break;
            case 8:
                c = ((uint16_t *)pal)[p[sx]];
                break;
            case 16: {
                uint32_t v = get16(p + sx * 2);
                c = (uint16_t)((chan_value(&chr, v, 5) << 11) |
                               (chan_value(&chg, v, 6) << 5) |
                               chan_value(&chb, v, 5));
                break;
            }
            case 24:
                c = cp_rgb(p[sx * 3 + 2], p[sx * 3 + 1], p[sx * 3 + 0]);
                break;
            default: {
                uint32_t v = get32(p + sx * 4);
                c = (uint16_t)((chan_value(&chr, v, 5) << 11) |
                               (chan_value(&chg, v, 6) << 5) |
                               chan_value(&chb, v, 5));
                break;
            }
            }
            a->cv.l[a->cv.active].col[dst_row + x] = c;
            a->cv.l[a->cv.active].a[dst_row + x] = ALPHA_OPAQUE;
        }
    }
    /* rows the loop never reached keep whatever they had; a half loaded image
     * is better than a black canvas, but tell the caller */
    free(rowbuf);
    free(pal);
    plat_close(f);
    return rc;
}
