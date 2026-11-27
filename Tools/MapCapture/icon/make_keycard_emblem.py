# 카드키 앞면 마스크 텍스처: 가운데 세리프 "H" 엠블럼 + 오른쪽 아래 비접촉 표시(호 3개)
# 흰색 = 금색 부분. 글꼴을 쓰지 않고 도형으로 직접 그림 (라이선스 문제 없음)
import math, sys
from PIL import Image, ImageDraw, ImageFilter

W, H = 2048, 1292          # 카드 비율 8.56 : 5.4
SS = 3                     # 슈퍼샘플
w, h = W * SS, H * SS
img = Image.new('L', (w, h), 0)
d = ImageDraw.Draw(img)

# ---- H 엠블럼 ----
eh = h * 0.40              # H 높이
cx, cy = w * 0.5, h * 0.47
stem = eh * 0.145          # 굵은 기둥 폭
gap = eh * 0.44            # 기둥 사이(안쪽) 간격
hair = eh * 0.032          # 헤어라인 두께
serif = eh * 0.085         # 세리프가 기둥 밖으로 나오는 길이
top, bot = cy - eh / 2, cy + eh / 2
for sx in (cx - gap / 2 - stem, cx + gap / 2):
    d.rectangle((sx, top, sx + stem, bot), fill=255)
    for y0 in (top, bot - hair):
        d.rectangle((sx - serif, y0, sx + stem + serif, y0 + hair), fill=255)
    # 세리프와 기둥 사이 브래킷(오목한 곡선 채움)
    br = serif * 0.9
    for (yy, sgn) in ((top + hair, 1), (bot - hair, -1)):
        for side in (-1, 1):
            ex = sx if side < 0 else sx + stem
            pts = []
            for i in range(17):
                t = i / 16
                a = t * math.pi / 2
                px = ex + side * br * (1 - math.sin(a))
                py = yy + sgn * br * (1 - math.cos(a))
                pts.append((px, py))
            pts.append((ex, yy))
            d.polygon(pts, fill=255)
# 가는 가로획 (가운데보다 살짝 위)
by = cy - eh * 0.04
d.rectangle((cx - gap / 2 - 1, by - hair / 2, cx + gap / 2 + 1, by + hair / 2), fill=255)

# 가로 물결 장식: 왼쪽 기둥 밖에서 시작해 가로획 아래를 지나 오른쪽 기둥 밖으로 빠지는 가늘어지는 곡선
L0, L1 = cx - gap / 2 - stem - serif * 2.2, cx + gap / 2 + stem + serif * 2.6
N = 200
upper, lower = [], []
for i in range(N + 1):
    t = i / N
    x = L0 + (L1 - L0) * t
    y = cy + eh * (0.16 - 0.20 * t) - eh * 0.075 * math.sin(2 * math.pi * t)  # S자: 왼쪽 아래에서 시작해 오른쪽 위로 빠짐
    thick = eh * 0.045 * math.sin(math.pi * min(max(t, 0.02), 0.98)) ** 0.8
    upper.append((x, y - thick / 2))
    lower.append((x, y + thick / 2))
d.polygon(upper + lower[::-1], fill=255)

# ---- 비접촉 표시 (호 3개 + 점) ----
mx, my = w * 0.855, h * 0.80
r0 = h * 0.018
lw = max(int(h * 0.0075), 2)
d.ellipse((mx - lw, my - lw, mx + lw, my + lw), fill=255)
for k in range(1, 4):
    r = r0 * k
    d.arc((mx - r, my - r, mx + r, my + r), start=-50, end=50, fill=255, width=lw)

img = img.resize((W, H), Image.LANCZOS)
out = sys.argv[1] if len(sys.argv) > 1 else 'T_KeyCard_EmblemMask.png'
img.save(out)
# 미리보기 (어두운 카드 + 금색)
prev = Image.new('RGB', (W, H), (14, 15, 19))
gold = Image.new('RGB', (W, H), (200, 160, 90))
prev.paste(gold, (0, 0), img)
prev.resize((W // 3, H // 3), Image.LANCZOS).save(out.replace('.png', '_preview.png'))
print('ok', out)
