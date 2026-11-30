# 별관 3단계: 도면 벽·계단·엘리베이터(도면 m) -> 게임 좌표(cm)로 옮겨 렌더러 입력(<층>_plan.json) 생성
# 사용: python build_annex_plan.py <층>   (작업 폴더 Saved/UIMock/map_cap/annex, knots.json 필요)
# 변환: 축별 구간 선형 (knots.json: 도면 기준선·벽 위치 <-> 레벨 광선으로 잰 같은 벽 위치). 회전 없음, 도면 오른쪽 = +X, 아래 = +Y
# 결과: plan/<층>_walls_cap.png (렌더러 마스크 방향: 위 = +X, 오른쪽 = +Y), plan/<층>_plan.json
import json, os, sys
import numpy as np
from PIL import Image

FL = sys.argv[1]
CM_PER_PX = 2.5
PX_PER_M = 35            # 텍스처 축척 (본관 11.4보다 크게: 별관이 작아 수첩에서 크게 보이므로 선 굵기를 비슷하게)
K = json.load(open('knots.json'))
K = K.get(FL, K['default'])
kx, ky = np.array(K['x'], float), np.array(K['y'], float)
ex = K.get('edge', [190, 190, 190, 190])


def fx(x):
    x = np.asarray(x, float)
    return np.interp(x, kx[:, 0], kx[:, 1]) + np.where(x < kx[0, 0], (x - kx[0, 0]) * ex[0], 0) + np.where(x > kx[-1, 0], (x - kx[-1, 0]) * ex[1], 0)


def fy(y):
    y = np.asarray(y, float)
    return np.interp(y, ky[:, 0], ky[:, 1]) + np.where(y < ky[0, 0], (y - ky[0, 0]) * ex[2], 0) + np.where(y > ky[-1, 0], (y - ky[-1, 0]) * ex[3], 0)


S = json.load(open('dwg/dwg_summary.json'))
mx0, my0, mx1, my1 = S['mask_bounds_m']
dpm = S['px_per_m']
dw = np.asarray(Image.open('dwg/%s_dwg_walls.png' % FL)) > 0
# 도면 벽 범위 -> 게임 범위
# 다섯 층 공통 범위 (모든 층 도면 벽의 합집합) -> 층마다 같은 텍스처 크기·같은 DA 범위
bxs, bys = [], []
for f_ in S['floors']:
    rows, cols = np.where(np.asarray(Image.open('dwg/%s_dwg_walls.png' % f_)) > 0)
    bxs += [mx0 + cols.min() / dpm, mx0 + cols.max() / dpm]
    bys += [my0 + rows.min() / dpm, my0 + rows.max() / dpm]
bx0, bx1 = fx(min(bxs)), fx(max(bxs))
by0, by1 = fy(min(bys)), fy(max(bys))
wx0, wx1 = float(np.floor(bx0 / 10) * 10), float(np.ceil(bx1 / 10) * 10)
wy0, wy1 = float(np.floor(by0 / 10) * 10), float(np.ceil(by1 / 10) * 10)
json.dump({'line_min': [wx0, wy0], 'line_max': [wx1, wy1], 'margin_m': 3.0, 'px_per_m': PX_PER_M},
          open('plan/common_bounds.json', 'w'))
# 게임 격자 -> 도면 좌표 (역변환, 단조 보간)
Xs = wx0 + (np.arange(int((wx1 - wx0) / CM_PER_PX)) + 0.5) * CM_PER_PX
Ys = wy0 + (np.arange(int((wy1 - wy0) / CM_PER_PX)) + 0.5) * CM_PER_PX
xs = np.linspace(mx0, mx1, 20000)
ys = np.linspace(my0, my1, 20000)
dx = np.interp(Xs, fx(xs), xs)
dy = np.interp(Ys, fy(ys), ys)
ci = np.clip(((dx - mx0) * dpm).astype(int), 0, dw.shape[1] - 1)
ri = np.clip(((dy - my0) * dpm).astype(int), 0, dw.shape[0] - 1)
warped = dw[ri[:, None], ci[None, :]]          # 행 = +Y 아래로, 열 = +X 오른쪽
os.makedirs('plan', exist_ok=True)
# 수동 보정 (map_fixes_annex.json, 게임 cm): erase -> walls -> erase_after 순서. 'nofix' 인자면 건너뜀 (비교용)
NOFIX = 'nofix' in sys.argv[2:]
if not NOFIX and os.path.exists('map_fixes_annex.json'):
    fixes = json.load(open('map_fixes_annex.json', encoding='utf-8')).get(FL, {})

    def box(r, minw=0.0):
        x0, y0, x1, y1 = r
        if minw and x1 - x0 < minw:
            c = (x0 + x1) / 2; x0, x1 = c - minw / 2, c + minw / 2
        if minw and y1 - y0 < minw:
            c = (y0 + y1) / 2; y0, y1 = c - minw / 2, c + minw / 2
        c0, c1 = int(round((x0 - wx0) / CM_PER_PX)), int(round((x1 - wx0) / CM_PER_PX))
        r0, r1 = int(round((y0 - wy0) / CM_PER_PX)), int(round((y1 - wy0) / CM_PER_PX))
        return slice(max(r0, 0), max(r1, 0)), slice(max(c0, 0), max(c1, 0))
    for it in fixes.get('erase', []):
        warped[box(it['rect'])] = False
    for it in fixes.get('walls', []):
        warped[box(it['rect'], 20.0)] = True
    for it in fixes.get('erase_after', []):
        warped[box(it['rect'])] = False
    print(FL, 'fixes', {k: len(v) for k, v in fixes.items()})
cap = warped.T[::-1, :]                          # 렌더러 마스크 방향 (위 = +X, 오른쪽 = +Y)
SUF = '_nofix' if NOFIX else ''
Image.fromarray((cap * 255).astype(np.uint8)).save('plan/%s_walls_cap%s.png' % (FL, SUF))
np.save('plan/%s_walls_world%s.npy' % (FL, SUF), warped)

fs = S['floors'][FL]
stairs = []
for name, st in fs['stairs'].items():
    z = st['zone']
    stairs.append([float(fx(z[0])), float(fy(z[1] + 0.15)), float(fx(z[2])), float(fy(z[3] - 0.15)), 'x'])
elevators = [[float(fx(e[0])), float(fy(e[1])), float(fx(e[2])), float(fy(e[3]))] for e in fs['elevators']]
data = {
    'floor': FL,
    'world_min': [wx0, wy0], 'world_max': [wx1, wy1],
    'wall_mask': {'png': 'plan/%s_walls_cap%s.png' % (FL, SUF), 'world_min': [wx0, wy0], 'world_max': [wx1, wy1]},
    'stairs': stairs, 'elevators': elevators,
    'orient': 'swap', 'px_per_m': PX_PER_M, 'grid_m': [4, 20], 'wall_min_px': 7, 'symbol_min_px': 8,
    'source': 'Annex_B1F-4F_Architectural.pdf p%d' % fs['page'],
}
json.dump(data, open('plan/%s_plan%s.json' % (FL, SUF), 'w'), indent=1)
print(FL, 'bounds X %.0f..%.0f Y %.0f..%.0f' % (wx0, wx1, wy0, wy1), 'stairs', len(stairs), 'elev', len(elevators))
