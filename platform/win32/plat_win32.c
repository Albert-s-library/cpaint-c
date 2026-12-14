/* plat_win32.c - Windows desktop platform layer (mouse + keyboard + window)
 *
 * Lets the exact same src/ run on a PC for testing before building the .hh3.
 * Left mouse button = touch screen, keyboard keys = calculator keys.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat.h"

#define QSIZE 128

static uint16_t g_fb[SCREEN_W * SCREEN_H];
static uint32_t g_rgb[SCREEN_W * SCREEN_H];
static HWND g_hwnd;
static int g_scale = 2;
static cp_event g_queue[QSIZE];
static int g_qh, g_qt;
static char g_dir[MAX_PATH];

struct plat_file {
    FILE *fp;
    long size;
};

struct plat_wfile {
    FILE *fp;
    int failed;
};

static void push_event(const cp_event *e)
{
    int next = (g_qt + 1) % QSIZE;
    if (next == g_qh)
        return;                 /* queue full: drop */
    g_queue[g_qt] = *e;
    g_qt = next;
    /* wake the message loop: SendMessage()-only input would otherwise leave
     * GetMessage() waiting and the queued event unprocessed. */
    if (g_hwnd)
        PostMessageW(g_hwnd, WM_NULL, 0, 0);
}

uint16_t *plat_fb(void)
{
    return g_fb;
}

void plat_sleep(int ms)
{
    if (ms > 0)
        Sleep((DWORD)ms);
}

int plat_any_key_down(void)
{
    return 0;   /* Windows already repeats WM_KEYDOWN for a held key */
}

int plat_key_down_known(void)
{
    return 0;   /* WM_KEYUP always arrives */
}

/* a desktop PC has no calculator battery: report "unknown" so the menu shows
 * BATTERY N/A instead of an invented percentage */
int plat_battery_cv(void)
{
    return -1;
}

static void convert_frame(void)
{
    int i;
    for (i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint16_t c = g_fb[i];
        uint8_t r = (uint8_t)(((c >> 11) & 0x1F) << 3);
        uint8_t g = (uint8_t)(((c >> 5) & 0x3F) << 2);
        uint8_t b = (uint8_t)((c & 0x1F) << 3);
        g_rgb[i] = (uint32_t)b | ((uint32_t)g << 8) | ((uint32_t)r << 16);
    }
}

static void convert_rect(int x0, int y0, int x1, int y1)
{
    int x, y;
    for (y = y0; y < y1; y++) {
        size_t row = (size_t)y * SCREEN_W;
        for (x = x0; x < x1; x++) {
            uint16_t c = g_fb[row + x];
            uint8_t r = (uint8_t)(((c >> 11) & 0x1F) << 3);
            uint8_t g = (uint8_t)(((c >> 5) & 0x3F) << 2);
            uint8_t b = (uint8_t)((c & 0x1F) << 3);
            g_rgb[row + x] = (uint32_t)b | ((uint32_t)g << 8) | ((uint32_t)r << 16);
        }
    }
}

static void paint(HDC hdc)
{
    BITMAPINFO bmi;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = SCREEN_W;
    bmi.bmiHeader.biHeight = -SCREEN_H;   /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(hdc, COLORONCOLOR);
    StretchDIBits(hdc, 0, 0, SCREEN_W * g_scale, SCREEN_H * g_scale,
                  0, 0, SCREEN_W, SCREEN_H,
                  g_rgb, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

void plat_present(void)
{
    RECT r;
    convert_frame();
    if (g_hwnd) {
        r.left = 0;
        r.top = 0;
        r.right = SCREEN_W * g_scale;
        r.bottom = SCREEN_H * g_scale;
        InvalidateRect(g_hwnd, &r, FALSE);
        UpdateWindow(g_hwnd);
    }
}

void plat_present_rect(int x0, int y0, int x1, int y1)
{
    RECT r;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x0 >= x1 || y0 >= y1)
        return;
    convert_rect(x0, y0, x1, y1);
    if (g_hwnd) {
        r.left = x0 * g_scale;
        r.top = y0 * g_scale;
        r.right = x1 * g_scale;
        r.bottom = y1 * g_scale;
        InvalidateRect(g_hwnd, &r, FALSE);
        UpdateWindow(g_hwnd);
    }
}

static int map_vk(WPARAM vk)
{
    int shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    switch (vk) {
    case VK_UP:    return K_UP;
    case VK_DOWN:  return K_DOWN;
    case VK_LEFT:  return K_LEFT;
    case VK_RIGHT: return K_RIGHT;
    case VK_RETURN: return K_EXE;
    case VK_ADD: case VK_OEM_PLUS:   return K_ADD;
    case VK_SUBTRACT: case VK_OEM_MINUS: return K_SUB;
    case 'Z': return shift ? K_REDO : K_Z;
    case 'R': return K_REDO;
    case 'X': return K_X;
    case VK_OEM_3: return K_CARET;      /* `~ key, the "^" stand-in on a PC */
    case VK_OEM_5: return K_CARET;
    case VK_OEM_6: return K_EQUALS;     /* ] key */
    case '1': return K_1;
    case '2': return K_2;
    case '3': return K_3;
    case '4': return K_4;
    case '5': return K_5;
    case '6': return K_6;
    case '7': return K_7;
    case '8': return K_8;
    case '9': return K_9;
    case '0': return K_0;
    case VK_BACK: return K_BACK;
    case VK_ESCAPE: return K_CLEAR;
    default: return K_OTHER;
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    cp_event ev;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paint(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        paint((HDC)wp);
        return 0;
    case WM_ERASEBKGND:
        return 1;

    case WM_KEYDOWN:
        memset(&ev, 0, sizeof(ev));
        ev.type = EV_KEY;
        ev.key = map_vk(wp);
        ev.dir = KEYDIR_DOWN;
        if (ev.key != K_OTHER)
            push_event(&ev);
        return 0;

    case WM_KEYUP:
        /* the calculator layer sends a release as well; without it the app
         * cannot tell a new press of z from a repeat of the one still held */
        memset(&ev, 0, sizeof(ev));
        ev.type = EV_KEY;
        ev.key = map_vk(wp);
        ev.dir = KEYDIR_UP;
        if (ev.key != K_OTHER)
            push_event(&ev);
        return 0;

    case WM_CHAR: {
        int ch = (int)wp;
        if (ch >= 32 && ch < 127) {
            memset(&ev, 0, sizeof(ev));
            ev.type = EV_KEY;
            ev.key = K_CHAR;
            ev.dir = KEYDIR_DOWN;
            ev.ch = ch;
            push_event(&ev);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = (int)(short)LOWORD(lp) / g_scale;
        int y = (int)(short)HIWORD(lp) / g_scale;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x >= SCREEN_W) x = SCREEN_W - 1;
        if (y >= SCREEN_H) y = SCREEN_H - 1;
        SetCapture(hwnd);
        SetFocus(hwnd);
        memset(&ev, 0, sizeof(ev));
        ev.type = EV_TOUCH;
        ev.dir = KEYDIR_DOWN;
        ev.x = x;
        ev.y = y;
        push_event(&ev);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (wp & MK_LBUTTON) {
            int x = (int)(short)LOWORD(lp) / g_scale;
            int y = (int)(short)HIWORD(lp) / g_scale;
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            if (x >= SCREEN_W) x = SCREEN_W - 1;
            if (y >= SCREEN_H) y = SCREEN_H - 1;
            memset(&ev, 0, sizeof(ev));
            ev.type = EV_TOUCH;
            ev.dir = KEYDIR_HELD;
            ev.x = x;
            ev.y = y;
            push_event(&ev);
        }
        return 0;

    case WM_LBUTTONUP: {
        int x = (int)(short)LOWORD(lp) / g_scale;
        int y = (int)(short)HIWORD(lp) / g_scale;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x >= SCREEN_W) x = SCREEN_W - 1;
        if (y >= SCREEN_H) y = SCREEN_H - 1;
        ReleaseCapture();
        memset(&ev, 0, sizeof(ev));
        ev.type = EV_TOUCH;
        ev.dir = KEYDIR_UP;
        ev.x = x;
        ev.y = y;
        push_event(&ev);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

int plat_poll(cp_event *ev)
{
    MSG msg;

    for (;;) {
        if (g_qh != g_qt) {
            *ev = g_queue[g_qh];
            g_qh = (g_qh + 1) % QSIZE;
            return 1;
        }
        if (!GetMessage(&msg, NULL, 0, 0))
            return 0;                  /* window closed */
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

int plat_poll_nowait(cp_event *ev)
{
    MSG msg;

    if (g_qh != g_qt) {
        *ev = g_queue[g_qh];
        g_qh = (g_qh + 1) % QSIZE;
        return 1;
    }
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT)
            return 0;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (g_qh != g_qt) {
            *ev = g_queue[g_qh];
            g_qh = (g_qh + 1) % QSIZE;
            return 1;
        }
    }
    return 0;
}

/* -------------------------------------------------------------- files */

static void storage_path(char *out, size_t n, const char *name)
{
    snprintf(out, n, "%s\\%s", g_dir, name);
}

plat_file *plat_open(const char *name)
{
    char path[MAX_PATH + 64];
    plat_file *f;
    FILE *fp;

    storage_path(path, sizeof(path), name);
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
    char path[MAX_PATH + 64];
    plat_wfile *f;
    FILE *fp;

    storage_path(path, sizeof(path), name);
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

/* Creates the window and stores the handle and the file directory. */
int plat_win_setup(HINSTANCE inst, int show);

int plat_win_setup(HINSTANCE inst, int show)
{
    static const char cls[] = "PixelStudioWindow";
    WNDCLASSA wc;
    RECT r;
    char path[MAX_PATH];

    GetModuleFileNameA(NULL, path, MAX_PATH);
    {
        char *p = strrchr(path, '\\');
        if (p)
            *p = 0;
        snprintf(g_dir, sizeof(g_dir), "%s", path);
    }

    g_scale = GetSystemMetrics(SM_CYSCREEN) >= 1150 ? 2 : 1;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = cls;
    RegisterClassA(&wc);

    r.left = 0;
    r.top = 0;
    r.right = SCREEN_W * g_scale;
    r.bottom = SCREEN_H * g_scale;
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);

    g_hwnd = CreateWindowA(cls, "PixelStudio  (LMB = touch, keys = calculator)",
                           WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top,
                           NULL, NULL, inst, NULL);
    if (!g_hwnd)
        return -1;

    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);
    SetForegroundWindow(g_hwnd);
    return 0;
}
