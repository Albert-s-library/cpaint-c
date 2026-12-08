/* plat_win32.c - Windows desktop platform layer (mouse + keyboard + window)
 *
 * Lets the exact same src/ run on a PC for testing before building the .hh3.
 * Left mouse button = touch screen, keyboard keys = calculator keys.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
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
    convert_frame();
    if (g_hwnd) {
        InvalidateRect(g_hwnd, NULL, FALSE);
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
    case 'Y': return K_Y;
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

static void storage_path(char *out, size_t n, const char *name)
{
    snprintf(out, n, "%s\\%s", g_dir, name);
}

int plat_read_file(const char *name, void *buf, int maxlen)
{
    char path[MAX_PATH + 64];
    FILE *f;
    size_t n;

    storage_path(path, sizeof(path), name);
    f = fopen(path, "rb");
    if (!f)
        return -1;
    n = fread(buf, 1, (size_t)maxlen, f);
    fclose(f);
    return (int)n;
}

int plat_write_file(const char *name, const void *buf, int len)
{
    char path[MAX_PATH + 64];
    FILE *f;
    size_t n;

    storage_path(path, sizeof(path), name);
    f = fopen(path, "wb");
    if (!f)
        return -1;
    n = fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return (int)n;
}

/* Creates the window and stores its handle and the file directory. */
int plat_win_setup(HINSTANCE inst, int show);

int plat_win_setup(HINSTANCE inst, int show)
{
    static const char cls[] = "CPaintCWindow";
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

    g_hwnd = CreateWindowA(cls, "CPaint-C  (LMB = touch, keys = calculator)",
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
