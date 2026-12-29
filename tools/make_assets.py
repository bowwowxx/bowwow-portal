#!/usr/bin/env python3
"""把 docs/mockup/assets 的圖和字型轉成韌體用的格式（需要 ffmpeg；字型用高鐵專案的轉換器和 Noto 原檔）。"""
import json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
THSR = os.path.join(os.path.dirname(P), 'Bowwow-THSR-ESP32-S3-Touch-LCD-4.3B')
SRC, OUT = f'{P}/docs/mockup/assets', f'{P}/main/assets'
os.makedirs(OUT, exist_ok=True)

def raw(path, w, h, fmt):
    return subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', f'scale={w}:{h}:flags=lanczos', '-f', 'rawvideo',
                           '-pix_fmt', fmt, '-'], capture_output=True, check=True).stdout

def rgb565(r, g, b):
    return ((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3).to_bytes(2, 'little')

bg = raw(f'{SRC}/city-4.webp', 800, 480, 'rgb24')
open(f'{OUT}/city.bin', 'wb').write(b''.join(rgb565(*bg[i:i + 3]) for i in range(0, len(bg), 3)))

# 工坊熄燈的補丁：只壓暗工坊那一塊
poly = [(429,330),(446,310),(488,300),(486,284),(492,277),(504,277),(510,284),(509,302),(545,316),(545,368),(470,398),(431,372)]
def inside(x, y):
    c = False
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c
out = bytearray()
for y in range(272, 402):
    for x in range(424, 552):
        p = bg[(y * 800 + x) * 3:][:3]
        out += rgb565(*((v + d) // 2 for v, d in zip(p, (10, 12, 36)))) if inside(x, y) else rgb565(*p)
open(f'{OUT}/dark.bin', 'wb').write(out)

for name in ['dog-2', 'deer-2', 'deer-4', 'cat-2', 'cat-4', 'dragon-2', 'dragon-4', 'fox-2', 'fox-4', 'bear-2', 'bear-4']:
    px = raw(f'{SRC}/cast/{name}.png', 128, 128, 'rgba')
    open(f'{OUT}/{name}.bin', 'wb').write(b''.join(rgb565(*px[i:i + 3]) for i in range(0, len(px), 4)) + px[3::4])

# 常用字 5401 個，加上介面和 Hermes 排程名稱裡的字
text = bytes(b for hi in range(0xA4, 0xC7) for lo in [*range(0x40, 0x7F), *range(0xA1, 0xFF)] if hi < 0xC6 or lo <= 0x7E for b in (hi, lo)).decode('big5')
extra = '，。、：；！？「」『』（）《》…—～·×°％／＋－　喵' + open(f'{P}/main/portal_ui.c').read() + open(f'{P}/mac/portal_status.py').read()
jobs = os.path.expanduser('~/.hermes/cron/jobs.json')
if os.path.exists(jobs):
    extra += ''.join(j['name'] for j in json.load(open(jobs))['jobs'])
chars = ''.join(sorted({c for c in text + extra if ord(c) > 0x7E}))
def font(size):
    conv = [f'{THSR}/tools/font-converter/node_modules/.bin/lv_font_conv']
    subprocess.run([*conv, '--font', 'assets/fonts/NotoSansCJKtc-Regular.otf', '--size', str(size), '--bpp', '2', '--format', 'lvgl',
                    '--no-compress', '--range', '0x20-0x7e', '--symbols', chars, '--lv-include', 'lvgl.h', '--lv-font-name', f'portal_font_{size}',
                    '-o', f'{os.path.relpath(P, THSR)}/main/portal_font_{size}.c'], check=True, cwd=THSR)
with ThreadPoolExecutor() as ex:
    list(ex.map(font, (16, 20)))
print('字數', len(chars))
