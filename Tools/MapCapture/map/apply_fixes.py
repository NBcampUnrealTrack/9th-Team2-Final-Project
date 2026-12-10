# 1.5단계: map_fixes.json(수동 보정)을 층별 선 마스크에 적용 → <층>_ink_full.png, <층>_extract.json(선 범위) 갱신
# 순서: extract_plan.py <층> → apply_fixes.py <층> → build_plans.py → render_blueprint.py
# 좌표: 월드 cm [x0, y0, x1, y1]. 촬영 마스크는 위 = +X, 오른쪽 = +Y, 3840² (extract_plan.py와 같은 기준)
import sys, json
import numpy as np
from PIL import Image

FLOOR = sys.argv[1]
X_TOP, Y_LEFT, SPAN = 9300.0, -10400.0, 18600.0
MIN_WALL_CM = 30.0

fixes = json.load(open('map_fixes.json', encoding='utf-8')).get(FLOOR, {})
ink = np.asarray(Image.open('%s_ink_full.png' % FLOOR)) > 0
H, W = ink.shape
S = SPAN / W


def box(r, min_cm=0.0):
    x0, y0, x1, y1 = min(r[0], r[2]), min(r[1], r[3]), max(r[0], r[2]), max(r[1], r[3])
    if x1 - x0 < min_cm:
        c = (x0 + x1) / 2; x0, x1 = c - min_cm / 2, c + min_cm / 2
    if y1 - y0 < min_cm:
        c = (y0 + y1) / 2; y0, y1 = c - min_cm / 2, c + min_cm / 2
    r0, r1 = int(np.floor((X_TOP - x1) / S)), int(np.ceil((X_TOP - x0) / S))
    c0, c1 = int(np.floor((y0 - Y_LEFT) / S)), int(np.ceil((y1 - Y_LEFT) / S))
    return max(r0, 0), min(r1, H), max(c0, 0), min(c1, W)


n_e = n_w = 0
for e in fixes.get('erase', []):
    r0, r1, c0, c1 = box(e['rect'])
    ink[r0:r1, c0:c1] = False
    n_e += 1
for w in fixes.get('walls', []):
    r0, r1, c0, c1 = box(w['rect'], MIN_WALL_CM)
    ink[r0:r1, c0:c1] = True
    n_w += 1

ys, xs = np.nonzero(ink)
bbox = [float(X_TOP - (ys.max() + 1) * S), float(Y_LEFT + xs.min() * S), float(X_TOP - ys.min() * S), float(Y_LEFT + (xs.max() + 1) * S)]
Image.fromarray((ink * 255).astype(np.uint8)).save('%s_ink_full.png' % FLOOR)
ex = json.load(open('%s_extract.json' % FLOOR))
ex['bbox_xmin_ymin_xmax_ymax'] = bbox
ex['fixes'] = {'erase': n_e, 'walls': n_w}
json.dump(ex, open('%s_extract.json' % FLOOR, 'w'))
print(FLOOR, 'fixes erase', n_e, 'walls', n_w, '-> ink bbox X %.0f..%.0f Y %.0f..%.0f' % (bbox[0], bbox[2], bbox[1], bbox[3]))
