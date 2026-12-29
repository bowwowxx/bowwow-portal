#!/usr/bin/env python3
"""產生待機動畫用的小圖（需要 ffmpeg）。座標都是 800×480 畫面上的位置，和 main/portal_idle.c 對應。"""
import math, os, subprocess
P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC, OUT = f'{P}/docs/mockup/assets', f'{P}/main/assets'

def raw(path, w, h, fmt):
    return subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', f'scale={w}:{h}:flags=lanczos', '-f', 'rawvideo',
                           '-pix_fmt', fmt, '-'], capture_output=True, check=True).stdout

bg = raw(f'{SRC}/city-4.webp', 800, 480, 'rgb24')
def city(x, y): return tuple(bg[(y * 800 + x) * 3:][:3])
def clamp(v): return max(0, min(255, round(v)))

def save(name, w, h, f):
    """f(x, y) 回傳 r, g, b, a；存成 RGB565A8"""
    color, alpha = bytearray(), bytearray()
    for y in range(h):
        for x in range(w):
            r, g, b, a = map(clamp, f(x, y))
            color += ((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3).to_bytes(2, 'little')
            alpha.append(a)
    open(f'{OUT}/{name}.bin', 'wb').write(color + alpha)

def inside(poly, x, y):
    c = False
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c

# 飛行車和流星要從這些大樓後面過
FRONT = [[(292,70),(354,40),(366,40),(424,70),(424,300),(292,300)], [(446,112),(478,96),(512,112),(512,300),(446,300)],
         [(553,146),(590,120),(594,85),(605,85),(610,120),(645,146),(645,300),(553,300)], [(170,172),(230,142),(260,154),(260,300),(170,300)]]
save('front', 480, 116, lambda x, y: (*city(168 + x, 34 + y), 255 * any(inside(p, 168 + x, 34 + y) for p in FRONT)))

# 熄掉的窗戶：DGX 左面和 Hermes 左面，各 6 排 3 格
def windows(cols, height, step, ox, oy):
    return [[(ox + x0 / 4, oy + (y0 + r * step) / 4), (ox + x1 / 4, oy + (y1 + r * step) / 4),
             (ox + x1 / 4, oy + (y1 + r * step + height) / 4), (ox + x0 / 4, oy + (y0 + r * step + height) / 4)]
            for r in range(6) for x0, y0, x1, y1 in cols]
W1 = windows([(107,244,158,263), (163,262,209,281), (214,281,266,303)], 25, 63.6, 280, 30)
W2 = windows([(488,494,517,504), (527,511,559,522), (572,530,602,541)], 37, 57.6, 440, 50)
save('win_dgx', 44, 106, lambda x, y: (0x4a, 0x24, 0x38, 255 * any(inside(p, 304.5 + x, 88.5 + y) for p in W1)))
save('win_hermes', 34, 96, lambda x, y: (0x12, 0x3a, 0x78, 255 * any(inside(p, 560.5 + x, 171.5 + y) for p in W2)))

def lamp(x, y):
    r, g, b = city(579 + x, 57 + y)
    return min(r, 30), min(g, 52), min(b, 95), 255 * max(0, min(1, (20 - math.hypot(x - 20, y - 20)) / 6))
save('lamp', 41, 41, lamp)
def neon(x, y):
    r, g, b = city(176 + x, 238 + y)
    return r * .36 + 12, g * .42 + 8, b * .46 + 14, 255 * min(1, min(x, y, 35 - x, 39 - y) / 5)
save('neon', 36, 40, neon)

def flash(x, y):
    d = math.hypot(x - 45.5, y - 45.5) / 46
    mix = lambda a, b, t: [p + (q - p) * t for p, q in zip(a, b)]
    if d >= 1: return 0x3f, 0x8c, 0xff, 0
    return mix((255, 255, 255, 255), (0x9f, 0xe4, 0xff, 208), d / .25) if d < .25 else mix((0x9f, 0xe4, 0xff, 208), (0x3f, 0x8c, 0xff, 0), (d - .25) / .75)
save('flash', 92, 92, flash)

# 兩道火痕，4 格動畫直向排在一起，每格 160×18
def flame(x, y):
    n, y = divmod(y, 18)
    r = g = b = a = 0
    for base in (10, 15):
        w, p = x * .183, n * math.pi / 2
        k = max(.12, .35 + .35 * math.sin(w + p) + .3 * math.sin(w * 2.7 - p)) * min(1, x / 24)
        up = base - y
        for height, col, op in ((9, (255, 74, 12), .45), (5, (255, 154, 42), .7), (1.8, (255, 240, 176), 1)):
            if 0 <= up <= height * k or up == 0:
                r, g, b = (c * op + o * (1 - op) if a else c for c, o in zip(col, (r, g, b)))
                a = op + a * (1 - op)
    return r, g, b, 255 * a
save('flame', 160, 72, flame)

car = raw(f'{SRC}/car.png', 76, 30, 'rgba')
save('car', 76, 30, lambda x, y: tuple(car[(y * 76 + x) * 4:][:4]))
