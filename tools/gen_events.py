"""Emit the same event sequence as tools/stress_win.py (fixed actions + storm)
into tests/out/replay.txt so the host build can replay it offline.

Line format:
  K <vk>            key down
  D <x> <y>         touch down
  M <x> <y>         touch drag
  U <x> <y>         touch up
"""
import random

out = []


def tap(x, y):
    out.append(f"D {x} {y}")
    out.append(f"U {x} {y}")


def drag(pts):
    out.append(f"D {pts[0][0]} {pts[0][1]}")
    for (x, y) in pts[1:]:
        out.append(f"M {x} {y}")
    out.append(f"U {pts[-1][0]} {pts[-1][1]}")


def key(vk):
    out.append(f"K {vk}")


# fixed actions, same order as stress_win.py
tap(50, 512)
drag([(40, 60), (100, 90), (160, 120), (220, 150)])
drag([(40, 300), (90, 320), (140, 300), (200, 320)])
key(0x33)
tap(200, 200)
key(0x5A)
for _ in range(4):
    key(0x0D)
key(0x25)
key(0x31)
drag([(40, 20), (120, 100), (200, 180)])
key(0x0D)
tap(295, 490)
drag([(40, 39), (100, 39), (160, 39), (220, 39)])
drag([(40, 71), (120, 71), (200, 71)])
drag([(40, 103), (120, 103), (200, 103)])
tap(280, 12)
drag([(24, 39), (150, 39)])
drag([(150, 71), (24, 71)])
drag([(150, 103), (24, 103)])
tap(240, 484)
tap(247, 490)
drag([(24, 72), (120, 72), (240, 72)])
drag([(24, 233), (150, 233), (280, 233)])
drag([(24, 315), (150, 315), (280, 315)])
tap(240, 484)
drag([(40, 380), (120, 420), (220, 390)])
key(0x36)
key(0x37)
key(0x38)
key(0x58)
key(0x59)
key(0x39)
for _ in range(3):
    key(0x5A)
key(0x30)
tap(160, 300)

# storm
random.seed(7)
for i in range(150):
    x, y = random.randrange(0, 320), random.randrange(0, 528)
    if random.random() < 0.5:
        tap(x, y)
    else:
        drag([(x, y), (max(0, x - 40), max(0, y - 40)),
              (min(319, x + 40), min(527, y + 40))])

open("tests/out/replay.txt", "w").write("\n".join(out) + "\n")
print("events:", len(out))
