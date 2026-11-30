# 지도 벽(plan/<층>_walls_world.npy) vs 레벨 세 높이 벽(trace3h/w3_<이름>.npz) 비교 그림
# 검정 = 둘 다 벽, 파랑 = 지도에만(레벨은 뚫림 = 입구일 수 있음), 빨강 = 레벨에만(지도에 빠진 벽)
import sys, json, numpy as np
from PIL import Image, ImageDraw, ImageFont
NAME, FL = sys.argv[1], sys.argv[2]
SUF = sys.argv[3] if len(sys.argv) > 3 else ''
cb = json.load(open('plan/common_bounds.json')); wx0, wy0 = cb['line_min']
z = np.load('trace3h/w3_%s.npz' % NAME); x0, x1, y0, y1 = z['region']
mp = np.load('plan/%s_walls_world%s.npy' % (FL, SUF))
c0, r0 = int((x0 - wx0) / 2.5), int((y0 - wy0) / 2.5)
lv = z['wall']; H, W = lv.shape
m = np.zeros((H, W), bool)
rs, cs = max(r0, 0), max(c0, 0)
sub = mp[rs:r0 + H, cs:c0 + W]
m[rs - r0:rs - r0 + sub.shape[0], cs - c0:cs - c0 + sub.shape[1]] = sub
img = np.full((H, W, 3), 250, np.uint8)
img[m] = (120, 160, 255); img[lv] = (220, 30, 30); img[m & lv] = (20, 20, 20)
im = Image.fromarray(img)
S = 0.5 if W > 1200 else 1.0
im = im.resize((int(W * S), int(H * S)))
out = Image.new('RGB', (im.width, im.height + 26), 'white'); out.paste(im, (0, 26))
d = ImageDraw.Draw(out); f = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 14)
for X in range(int(x0 // 200 * 200), int(x1) + 1, 200):
    px = (X - x0) / 2.5 * S
    if 0 <= px < out.width:
        d.line((px, 18, px, 26), fill=(0, 120, 0)); d.text((px - 14, 2), str(X), font=f, fill=(0, 120, 0))
out.save('trace3h/cmp_%s%s.png' % (NAME, SUF))
print('map-only px', int((m & ~lv).sum()), 'level-only px', int((lv & ~m).sum()))
