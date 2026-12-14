"""Drive the Win32 preview without touching the desktop mouse/keyboard.

Input is posted straight to the PixelStudio window as window messages, and the
frame is captured with PrintWindow (works even when the window is occluded).

usage: python tools/preview_win.py
"""
import ctypes
import time
from ctypes import wintypes

from PIL import Image

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32

TITLE = "PixelStudio  (LMB = touch, keys = calculator)"
WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE = 0x0201, 0x0202, 0x0200
WM_KEYDOWN = 0x0100
MK_LBUTTON = 0x0001
SW_RESTORE = 9


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD), ("biWidth", ctypes.c_long),
        ("biHeight", ctypes.c_long), ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", ctypes.c_long),
        ("biYPelsPerMeter", ctypes.c_long), ("biClrUsed", wintypes.DWORD),
        ("biClrImportant", wintypes.DWORD),
    ]


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER),
                ("bmiColors", wintypes.DWORD * 3)]


def find():
    hwnd = user32.FindWindowW(None, TITLE)
    if not hwnd:
        raise SystemExit("window not found - is pixelstudio_win.exe running?")
    return hwnd


def client_size(hwnd):
    rc = wintypes.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(rc))
    return rc.right, rc.bottom


def capture(hwnd, path):
    w, h = client_size(hwnd)
    hdc_screen = user32.GetDC(None)
    hdc_mem = gdi32.CreateCompatibleDC(hdc_screen)

    bmi = BITMAPINFO()
    bmi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.bmiHeader.biWidth = w
    bmi.bmiHeader.biHeight = -h
    bmi.bmiHeader.biPlanes = 1
    bmi.bmiHeader.biBitCount = 32
    bmi.bmiHeader.biCompression = 0

    bits = ctypes.c_void_p()
    hbm = gdi32.CreateDIBSection(hdc_mem, ctypes.byref(bmi), 0,
                                 ctypes.byref(bits), None, 0)
    gdi32.SelectObject(hdc_mem, hbm)

    ok = user32.PrintWindow(hwnd, hdc_mem, 1)   # PW_CLIENTONLY -> WM_PRINTCLIENT
    buf = ctypes.string_at(bits, w * h * 4)
    im = Image.frombuffer("RGB", (w, h), buf, "raw", "BGRX", 0, 1).copy()
    im.save(path)
    print("saved", path, im.size, "printwindow=", ok)

    gdi32.DeleteObject(hbm)
    gdi32.DeleteDC(hdc_mem)
    user32.ReleaseDC(None, hdc_screen)


def lparam(x, y):
    return (y << 16) | (x & 0xFFFF)


def send_down(hwnd, x, y, scale):
    user32.SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON,
                        lparam(x * scale, y * scale))


def send_drag(hwnd, x, y, scale):
    user32.SendMessageW(hwnd, WM_MOUSEMOVE, MK_LBUTTON,
                        lparam(x * scale, y * scale))


def send_up(hwnd, x, y, scale):
    user32.SendMessageW(hwnd, WM_LBUTTONUP, 0, lparam(x * scale, y * scale))


def stroke(hwnd, s, points):
    send_down(hwnd, points[0][0], points[0][1], s)
    for (x, y) in points[1:]:
        send_drag(hwnd, x, y, s)
        time.sleep(0.01)
    send_up(hwnd, points[-1][0], points[-1][1], s)
    time.sleep(0.05)


def tap(hwnd, s, x, y):
    send_down(hwnd, x, y, s)
    send_up(hwnd, x, y, s)
    time.sleep(0.05)


def key(hwnd, vk):
    user32.SendMessageW(hwnd, WM_KEYDOWN, vk, 0)
    time.sleep(0.05)


def main():
    hwnd = find()
    user32.ShowWindow(hwnd, SW_RESTORE)
    w, h = client_size(hwnd)
    scale = max(1, w // 320)
    print("client", w, h, "scale", scale)

    time.sleep(0.4)
    capture(hwnd, "docs/win_preview_0.png")

    tap(hwnd, scale, 90, 512)            # blue swatch (bottom row)
    time.sleep(0.3)
    stroke(hwnd, scale, [(40, 60), (80, 100), (140, 130), (200, 170), (260, 200)])
    stroke(hwnd, scale, [(40, 240), (120, 260), (200, 240), (280, 220)])
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_1.png")

    key(hwnd, 0x5A)                      # 'Z' undo last stroke
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_2.png")

    key(hwnd, 0x52)                      # 'R' redo
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_2b.png")

    # colour screen, HSB bars
    tap(hwnd, scale, 295, 490)           # COLR button
    time.sleep(0.4)
    tap(hwnd, scale, 168, 39)            # hue
    tap(hwnd, scale, 249, 71)            # saturation
    tap(hwnd, scale, 271, 103)           # value
    time.sleep(0.4)
    capture(hwnd, "docs/win_preview_3.png")

    # switch to 0..31 RGB bars and pick pure red
    tap(hwnd, scale, 280, 12)            # HSV / RGB toggle
    time.sleep(0.3)
    tap(hwnd, scale, 311, 39)            # R = 31
    tap(hwnd, scale, 24, 71)             # G = 0
    tap(hwnd, scale, 24, 103)            # B = 0
    time.sleep(0.4)
    capture(hwnd, "docs/win_preview_4.png")
    tap(hwnd, scale, 240, 484)           # OK
    time.sleep(0.4)

    stroke(hwnd, scale, [(30, 300), (120, 330), (220, 300), (290, 330)])
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_5.png")

    # brush screen
    tap(hwnd, scale, 247, 490)           # BRSH button
    time.sleep(0.4)
    tap(hwnd, scale, 8 + 7 * 303 // 15, 72)      # size 8
    tap(hwnd, scale, 8 + 60 * 303 // 100, 233)   # opacity 60
    tap(hwnd, scale, 8 + 70 * 303 // 100, 315)   # flow 70
    time.sleep(0.4)
    capture(hwnd, "docs/win_preview_6.png")
    tap(hwnd, scale, 240, 484)           # OK
    time.sleep(0.3)

    stroke(hwnd, scale, [(30, 380), (120, 420), (220, 390), (290, 430)])
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_7.png")

    # file dialog: save
    key(hwnd, 0x36)                      # '6'
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_8.png")
    key(hwnd, 0x1B)                      # Esc -> cancel dialog
    time.sleep(0.3)

    # file dialog: load
    key(hwnd, 0x37)                      # '7'
    time.sleep(0.5)
    capture(hwnd, "docs/win_preview_9.png")
    key(hwnd, 0x1B)                      # Esc -> cancel dialog
    time.sleep(0.3)

    user32.PostMessageW(hwnd, 0x0010, 0, 0)     # WM_CLOSE
    print("done")


if __name__ == "__main__":
    main()
