# B안 2단계: trace_<층>_*.json(50cm 광선이 부딪힌 벽 면) → <층>_ink_full.png (촬영 마스크와 같은 격자: 3840², 위 = +X, 오른쪽 = +Y)
# 그리는 기준 (수첩 지도 = 길 찾기용)
#  - 그림: 바깥벽, 복도 벽, 방과 방 사이 벽, 문 자리(벽 끊김), 계단·엘리베이터(기호로 따로 그림)
#  - 안 그림: 2m 미만 조각(기둥, 키 큰 가구, 화장실 칸막이 같은 작은 구조), 계단·엘리베이터 칸 안, 중정 안, 정문 앞 광장, 건물 범위 밖
#  - 큰 충돌 덩어리(Cube_060, Box_Some_Thing 등)는 바깥 면이 실제로 길을 막으므로 면만 남음(광선이 안쪽에서 안 맞음)
#  - 바닥이 끝나는 경계(아트리움 둘레 등)는 촬영 깊이(../<층>_depth_full.png)의 바닥↔빈 곳 경계로 더함
# 사용: python build_trace_ink.py <층>   (작업 폴더 v3, 결과 <층>_ink_full.png, <층>_hatch_full.png(v2 복사), <층>_extract.json)
import sys, json, glob, shutil
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

FL = sys.argv[1]
X_TOP, Y_LEFT, SPAN, N = 9300.0, -10400.0, 18600.0, 3840
S = SPAN / N
FACE_DEPTH = 20.0      # 벽 면에서 안쪽으로 칠할 두께 (cm)
MIN_PIECE = 250.0      # 이보다 짧은 조각은 지움 (cm) — 기둥·키 큰 가구
GAP_CLOSE = 60.0       # 이보다 짧은 끊김은 이음 (광선 간격 50cm 사이)
GARDENS = [(-6071, -5495, -3306, 89), (3306, -5495, 6071, 89)]
KEEP_V2 = True         # 정문 쪽(Y > 140) 남길 곳: v2 규칙과 같음

row_of = lambda X: int(round((X_TOP - X) / S))
col_of = lambda Y: int(round((Y - Y_LEFT) / S))
px = lambda cm: max(1, int(round(cm / S)))

ink = np.zeros((N, N), bool)
step = 50
for fn in sorted(glob.glob('trace_%s_*.json' % FL)):
    d = json.load(open(fn, encoding='utf-8'))
    step = d.get('step', 50)
    for ray in d['rays']:
        f = ray['ray']
        for h in ray['hits']:
            if d['axis'] == 'x':      # 광선이 +X로 감: 면 X = h, 벽은 h ~ h+FACE_DEPTH, Y로 광선 간격만큼
                r0, r1 = row_of(h + FACE_DEPTH), row_of(h)
                c0, c1 = col_of(f - step / 2), col_of(f + step / 2)
            else:                     # 광선이 +Y로 감
                c0, c1 = col_of(h), col_of(h + FACE_DEPTH)
                r0, r1 = row_of(f + step / 2), row_of(f - step / 2)
            ink[max(0, min(r0, r1)):max(r0, r1) + 1, max(0, min(c0, c1)):max(c0, c1) + 1] = True

# 바닥이 끝나는 경계(뚫린 공간·아트리움 둘레): 난간이 낮아 광선(+150cm)에 안 맞음 → 촬영 깊이에서 '바닥 ↔ 빈 곳' 경계만 가져옴
dep = np.asarray(Image.open('../%s_depth_full.png' % FL))[..., 0].astype(np.int16)
void = dep >= 200
edge = void & ndi.binary_dilation(~void, iterations=3)
edge = ndi.binary_opening(edge, structure=np.ones((2, 2)))
labe, ne = ndi.label(edge, structure=np.ones((3, 3)))
ke = np.zeros(ne + 1, bool)
for i, sl in enumerate(ndi.find_objects(labe)):
    if sl is not None:
        ke[i + 1] = max(sl[0].stop - sl[0].start, sl[1].stop - sl[1].start) * S >= 160
ink |= ke[labe]

# 제외 구역
yy = Y_LEFT + np.arange(N) * S
xx = X_TOP - np.arange(N) * S
ax_ = np.abs(xx)[:, None]; yv = yy[None, :]
M = 60.0
keep = (yv <= 140) | (yv <= 691 + M) | ((ax_ >= 6615 - M) & (ax_ <= 8333 + M) & (yv <= 3405 + M)) | ((ax_ <= 3489 + M) & (yv <= 1354 + M))
if FL == 'B1':
    keep = keep | ((ax_ <= 2100 + M) & (yv <= 2677 + M))
ink &= keep
ink &= (ax_ <= 8870)                          # 건물 바깥벽(X ±8850) 밖: 촬영 가장자리 경계 등 제외
if FL == 'B1':                                  # 지하는 광선 범위(X ±3100, Y -9400 ~ 2700) 안만
    ink &= (ax_ <= 3150) & (yv >= -9450) & (yv <= 2750)
for (x0, y0, x1, y1) in GARDENS:              # 중정 안 (둘레 벽은 남기도록 50cm 안쪽만)
    ink[row_of(x1 - 50):row_of(x0 + 50), col_of(y0 + 50):col_of(y1 - 50)] = False
# 화장실 인스턴스 안 칸막이: 인스턴스 범위 안쪽 60cm 안은 지우고 바깥 벽만 남김 (층 높이가 맞는 것만)
RESTROOMS = [(-605.9, -5331.9, -2.4, 756.5, -4640, 449.9), (-605.9, -5331.9, 572.8, 756.5, -4640, 1025.1),
             (-752.6, -4558, -5.0, 622.0, -3830.0, 493.5), (-752.6, -4558, 570.8, 622.0, -3830.0, 1069.3)]
FZ = {'B1': -419, '1F': 156, '2F': 732}[FL]
for (x0, y0, z0, x1, y1, z1) in RESTROOMS:
    if z0 <= FZ <= z1:
        ink[row_of(x1 - 60):row_of(x0 + 60), col_of(y0 + 60):col_of(y1 - 60)] = False
# 건물 북쪽 끝(Y -10215) 밖으로 이어지는 큰 덩어리 면(Box_Some_Thing) 자르기
ink[:, :col_of(-10215)] = False
plan = json.load(open('../v2/%s_plan.json' % FL))
for r in plan['stairs'] + plan['elevators']:   # 계단·엘리베이터 칸 안 (기호로 그림)
    ink[row_of(r[2] + 30):row_of(r[0] - 30), col_of(r[1] - 30):col_of(r[3] + 30)] = False

# 끊김 메우기(가로·세로 각각) + 짧은 조각 지우기
g = px(GAP_CLOSE)
ink = ink | ndi.binary_closing(ink, structure=np.ones((1, g))) | ndi.binary_closing(ink, structure=np.ones((g, 1)))
lab, n = ndi.label(ink, structure=np.ones((3, 3)))
keepc = np.zeros(n + 1, bool)
for i, sl in enumerate(ndi.find_objects(lab)):
    if sl is None:
        continue
    ext = max(sl[0].stop - sl[0].start, sl[1].stop - sl[1].start) * S
    keepc[i + 1] = ext >= MIN_PIECE
ink = keepc[lab]

ys, xs = np.nonzero(ink)
bbox = [float(X_TOP - (ys.max() + 1) * S), float(Y_LEFT + xs.min() * S), float(X_TOP - ys.min() * S), float(Y_LEFT + (xs.max() + 1) * S)]
Image.fromarray((ink * 255).astype(np.uint8)).save('%s_ink_full.png' % FL)
shutil.copy('../v2/%s_hatch_full.png' % FL, '%s_hatch_full.png' % FL)
json.dump({'bbox_xmin_ymin_xmax_ymax': bbox, 'source': 'trace', 'hatch_px': 0}, open('%s_extract.json' % FL, 'w'))
print(FL, 'ink bbox X %.0f..%.0f Y %.0f..%.0f' % (bbox[0], bbox[2], bbox[1], bbox[3]), 'pieces kept', int(keepc.sum()))
