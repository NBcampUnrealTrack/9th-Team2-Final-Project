# 수첩 지도 도장 "COPY · 1993" (남색·회색, 잉크 빠진 느낌, 투명 배경) -> T_NB_Stamp_Copy1993.png
# 위젯에서 8도 기울여 얹으므로 텍스처 자체는 수평
import sys, random
from PIL import Image, ImageDraw, ImageFont

SANS = 'C:/Windows/Fonts/NotoSansKR-VF.ttf'
STAMP = (52, 64, 92)
SS = 2
f = ImageFont.truetype(SANS, 64 * SS)
try:
    f.set_variation_by_axes([800])
except Exception:
    pass
txt = 'COPY \u00b7 1993'
tmp = ImageDraw.Draw(Image.new('L', (10, 10)))
tb = tmp.textbbox((0, 0), txt, font=f)
pad_x, pad_y, border = 36 * SS, 24 * SS, 7 * SS
w, h = tb[2] - tb[0] + pad_x * 2, tb[3] - tb[1] + pad_y * 2
m = Image.new('L', (w, h), 0)
d = ImageDraw.Draw(m)
d.rounded_rectangle((border // 2, border // 2, w - border // 2 - 1, h - border // 2 - 1), radius=10 * SS, outline=255, width=border)
d.text((pad_x - tb[0], pad_y - tb[1]), txt, font=f, fill=255)
rnd = random.Random(1993)
px = m.load()
for _ in range(w * h // 90):                       # 잉크가 덜 묻은 자국
    x, y = rnd.randrange(w), rnd.randrange(h)
    r = rnd.randrange(1, 2 * SS)
    for yy in range(max(0, y - r), min(h, y + r)):
        for xx in range(max(0, x - r), min(w, x + r)):
            px[xx, yy] = int(px[xx, yy] * 0.35)
m = m.resize((w // SS, h // SS), Image.LANCZOS).point(lambda v: int(v * 0.85))
out = Image.new('RGBA', m.size, STAMP + (0,))
out.putalpha(m)
out.save(sys.argv[1])
print('saved', sys.argv[1], out.size)
