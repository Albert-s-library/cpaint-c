"""Stress the Win32 preview: drive it like a user and detect hangs.

Uses SendMessageTimeout with SMTO_ABORTIFHUNG so a frozen app is reported
instead of blocking the script.
"""
import ctypes
import random
import time
from ctypes import wintypes

user32 = ctypes.windll.user32

TITLE = "PixelStudio  (LMB = touch, keys = calculator)"
SMTO_ABORTIFHUNG = 0x0002
WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE, WM_KEYDOWN = 0x0201, 0x0202, 0x0200, 0x0100
MK_LBUTTON = 0x0001


def send(hwnd, msg, wp, lp, timeout=2000):
    res = ctypes.c_size_t(0)
    ok = user32.SendMessageTimeoutW(hwnd, msg, wp, lp, SMTO_ABORTIFHUNG,
                                    timeout, ctypes.byref(res))
    if not ok:
        err = ctypes.windll.kernel32.GetLastError()
        raise RuntimeError(f"app not responding (msg {msg:04X}, err {err})")
    return ok


def lp(x, y):
    return (y << 16) | (x & 0xFFFF)


def tap(hwnd, x, y, scale=1):
    send(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp(x * scale, y * scale))
    send(hwnd, WM_LBUTTONUP, 0, lp(x * scale, y * scale))


def drag(hwnd, pts, scale=1):
    send(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp(pts[0][0] * scale, pts[0][1] * scale))
    for (x, y) in pts[1:]:
        send(hwnd, WM_MOUSEMOVE, MK_LBUTTON, lp(x * scale, y * scale))
    send(hwnd, WM_LBUTTONUP, 0, lp(pts[-1][0] * scale, pts[-1][1] * scale))


def key(hwnd, vk):
    send(hwnd, WM_KEYDOWN, vk, 0)


def main():
    hwnd = user32.FindWindowW(None, TITLE)
    if not hwnd:
        raise SystemExit("window not found")
    user32.ShowWindow(hwnd, 9)
    print("window", hwnd)

    actions = [
        ("tap swatch", lambda: tap(hwnd, 50, 512)),
        ("stroke", lambda: drag(hwnd, [(40, 60), (100, 90), (160, 120), (220, 150)])),
        ("stroke 2", lambda: drag(hwnd, [(40, 300), (90, 320), (140, 300), (200, 320)])),
        ("key 3 fill", lambda: key(hwnd, 0x33)),
        ("fill", lambda: tap(hwnd, 200, 200)),
        ("undo", lambda: key(hwnd, 0x5A)),
        ("zoom 8", lambda: [key(hwnd, 0x0D) for _ in range(4)]),
        ("pan", lambda: key(hwnd, 0x25)),
        ("pencil", lambda: key(hwnd, 0x31)),
        ("stroke at 8x", lambda: drag(hwnd, [(40, 20), (120, 100), (200, 180)])),
        ("zoom back", lambda: key(hwnd, 0x0D)),
        ("color screen", lambda: tap(hwnd, 295, 490)),
        ("hue drag", lambda: drag(hwnd, [(40, 39), (100, 39), (160, 39), (220, 39)])),
        ("sat drag", lambda: drag(hwnd, [(40, 71), (120, 71), (200, 71)])),
        ("val drag", lambda: drag(hwnd, [(40, 103), (120, 103), (200, 103)])),
        ("mode", lambda: tap(hwnd, 280, 12)),
        ("rgb sliders", lambda: [drag(hwnd, [(24, 39), (150, 39)]),
                                 drag(hwnd, [(150, 71), (24, 71)]),
                                 drag(hwnd, [(150, 103), (24, 103)])]),
        ("color ok", lambda: tap(hwnd, 240, 484)),
        ("brush screen", lambda: tap(hwnd, 247, 490)),
        ("size drag", lambda: drag(hwnd, [(24, 72), (120, 72), (240, 72)])),
        ("opacity drag", lambda: drag(hwnd, [(24, 233), (150, 233), (280, 233)])),
        ("flow drag", lambda: drag(hwnd, [(24, 315), (150, 315), (280, 315)])),
        ("brush ok", lambda: tap(hwnd, 240, 484)),
        ("thick stroke", lambda: drag(hwnd, [(40, 380), (120, 420), (220, 390)])),
        ("save", lambda: key(hwnd, 0x36)),
        ("load", lambda: key(hwnd, 0x37)),
        ("export", lambda: key(hwnd, 0x38)),
        ("layer", lambda: key(hwnd, 0x58)),
        ("vis", lambda: key(hwnd, 0x59)),
        ("clear", lambda: key(hwnd, 0x39)),
        ("undo x3", lambda: [key(hwnd, 0x5A) for _ in range(3)]),
        ("help", lambda: key(hwnd, 0x30)),
        ("close help", lambda: tap(hwnd, 160, 300)),
    ]

    for name, fn in actions:
        t0 = time.time()
        fn()
        time.sleep(0.15)
        print(f"ok  {name:<16} {1000*(time.time()-t0):5.0f} ms")

    # random storm
    random.seed(7)
    for i in range(150):
        x, y = random.randrange(0, 320), random.randrange(0, 528)
        kind = "tap" if random.random() < 0.5 else "drag"
        print(f"storm {i} {kind} ({x},{y})", flush=True)
        try:
            if kind == "tap":
                tap(hwnd, x, y)
            else:
                drag(hwnd, [(x, y), (max(0, x - 40), max(0, y - 40)),
                            (min(319, x + 40), min(527, y + 40))])
        except RuntimeError as e:
            print(f"HANG at storm {i} {kind} ({x},{y}): {e}", flush=True)
            raise
    print("all actions ok")

    user32.PostMessageW(hwnd, 0x0010, 0, 0)


if __name__ == "__main__":
    main()
