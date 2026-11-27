# 2단계: 세 층 공통 범위(같은 축척·같은 지도 칸)로 잘라 렌더러 입력 json 생성
import json
import numpy as np
from PIL import Image

FLOORS = ['B1', '1F', '2F']
X_TOP, Y_LEFT, SPAN, N = 9300.0, -10400.0, 18600.0, 3840
S = SPAN / N
PX_PER_M = 11.4
FLOOR_Z = {'B1': -569, '1F': 7, '2F': 582}          # 엘리베이터 승강장 높이

boxes = [json.load(open('%s_extract.json' % f))['bbox_xmin_ymin_xmax_ymax'] for f in FLOORS]
wx0 = min(b[0] for b in boxes); wy0 = min(b[1] for b in boxes)
wx1 = max(b[2] for b in boxes); wy1 = max(b[3] for b in boxes)
print('common bounds X %.0f..%.0f Y %.0f..%.0f (%.1f x %.1f m)' % (wx0, wx1, wy0, wy1, (wx1 - wx0) / 100, (wy1 - wy0) / 100))
r0, r1 = int((X_TOP - wx1) / S), int(np.ceil((X_TOP - wx0) / S))
c0, c1 = int((wy0 - Y_LEFT) / S), int(np.ceil((wy1 - Y_LEFT) / S))
# 실제로 자른 픽셀 경계에 맞춘 월드 범위
wx1c, wx0c = X_TOP - r0 * S, X_TOP - r1 * S
wy0c, wy1c = Y_LEFT + c0 * S, Y_LEFT + c1 * S

rows = json.load(open('hotel_new_actors.json'))
landings = [(mn, mx) for n, m, mn, mx in rows if 'Landing' in n]
for f in FLOORS:
    for kind in ('ink', 'hatch'):
        im = Image.open('%s_%s_full.png' % (f, kind)).crop((c0, r0, c1, r1))
        im.save('%s_%s.png' % (f, kind))
    fz = FLOOR_Z[f]
    stairs, elev = [], []
    for name, mesh, mn, mx in rows:
        if mesh == 'SM_Main_Stairs_R_03_001':                      # 꺾음 계단: B1~2F 관통 (그 층 건물 범위 안만)
            fb = json.load(open('%s_extract.json' % f))['bbox_xmin_ymin_xmax_ymax']
            if mn[0] >= fb[0] - 100 and mx[0] <= fb[2] + 100 and mn[1] >= fb[1] - 100 and mx[1] <= fb[3] + 100:
                stairs.append([mn[0], mn[1], mx[0], mx[1], 'y'])
        elif name.startswith('BP_Elevator') and 'Landing' not in name:
            # 이 층에 승강장이 있는 엘리베이터만 (칸 옆 1m 안에 같은 높이 승강장)
            ok = any(abs(lmn[2] - fz) < 60 and lmn[0] < mx[0] + 100 and lmx[0] > mn[0] - 100 and lmn[1] < mx[1] + 100 and lmx[1] > mn[1] - 100
                     for lmn, lmx in landings)
            if ok:
                elev.append([mn[0], mn[1], mx[0], mx[1]])
    data = {
        'floor': f,
        'world_min': [wx0c, wy0c], 'world_max': [wx1c, wy1c],
        'wall_mask': {'png': '%s_ink.png' % f, 'world_min': [wx0c, wy0c], 'world_max': [wx1c, wy1c]},
        'hatch_mask': {'png': '%s_hatch.png' % f, 'world_min': [wx0c, wy0c], 'world_max': [wx1c, wy1c]},
        'stairs': stairs, 'elevators': elev,
        'orient': 'swap', 'px_per_m': PX_PER_M, 'grid_m': [4, 20], 'wall_min_px': 7, 'symbol_min_px': 8,
    }
    json.dump(data, open('%s_plan.json' % f, 'w'), indent=1)
    print(f, 'stairs', len(stairs), 'elevators', len(elev))
json.dump({'world_min': [wx0c, wy0c], 'world_max': [wx1c, wy1c]}, open('common_bounds.json', 'w'))
