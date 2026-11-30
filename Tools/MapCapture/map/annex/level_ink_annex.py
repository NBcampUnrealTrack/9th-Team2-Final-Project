# 별관 2단계: trace_<층>_*.json (50cm 광선이 맞은 벽 면) -> 레벨 벽 마스크 + 축별 벽 위치 분포
# 사용: python level_ink_annex.py <층>   (작업 폴더 Saved/UIMock/map_cap/annex)
# 결과: level/<층>_level_ink.png (5cm/px, 오른쪽 = +X, 아래 = +Y, 범위 RANGE), level/<층>_profile.json
#   profile: 'x' = X 방향 광선이 맞은 면의 X 위치별 광선 수 (세로 벽), 'y' = 같은 방식 (가로 벽)
import sys, json, glob, os
import numpy as np
from PIL import Image

FL = sys.argv[1]
RANGE = (-3000, 3000, 4000, 7950)
CM_PER_PX = 5.0
FACE_DEPTH = 20.0
X0, X1, Y0, Y1 = RANGE
W, H = int((X1 - X0) / CM_PER_PX), int((Y1 - Y0) / CM_PER_PX)
os.makedirs('level', exist_ok=True)
ink = np.zeros((H, W), bool)
prof = {'x': {}, 'y': {}}
cx = lambda X: int(round((X - X0) / CM_PER_PX))
cy = lambda Y: int(round((Y - Y0) / CM_PER_PX))
for fn in sorted(glob.glob('trace/trace_%s_*.json' % FL)):
    d = json.load(open(fn, encoding='utf-8'))
    st = d.get('step', 50)
    for ray in d['rays']:
        f = ray['ray']
        for h in ray['hits']:
            k = str(int(round(h / 10.0) * 10))
            prof[d['axis']][k] = prof[d['axis']].get(k, 0) + 1
            if d['axis'] == 'x':
                c0, c1 = cx(h), cx(h + FACE_DEPTH)
                r0, r1 = cy(f - st / 2), cy(f + st / 2)
            else:
                r0, r1 = cy(h), cy(h + FACE_DEPTH)
                c0, c1 = cx(f - st / 2), cx(f + st / 2)
            ink[max(0, r0):max(0, r1) + 1, max(0, c0):max(0, c1) + 1] = True
Image.fromarray((ink * 255).astype(np.uint8)).save('level/%s_level_ink.png' % FL)
json.dump({'range': RANGE, 'cm_per_px': CM_PER_PX, 'x': prof['x'], 'y': prof['y']}, open('level/%s_profile.json' % FL, 'w'))
print(FL, 'ink px', int(ink.sum()), 'size', W, H)
