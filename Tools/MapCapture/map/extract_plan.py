# 1단계: 층별 절단 촬영(깊이) -> 원본 해상도 선 마스크 + 바깥 공간(중정) 마스크 (촬영 좌표: 위 +X, 오른쪽 +Y)
# 깊이 표시값(빨강 채널): 바닥 약 146, 빈 곳(400cm 너머) 219~220, 절단면을 지나거나 높은 물체 < 130
# 사용: python extract_plan.py <층>
# 규칙: 벽 끊김 1m 미만 무조건 / 2m 이하는 출입구(바닥이 이어짐)가 아니면 이음, 기둥·짧은 조각·외톨이 선 제거,
#       정문 쪽(Y > 140)은 가운데 현관(|X| <= 1939, Y <= 1253)만 남김(정원 줄기·앞 광장·바깥 통로 제외)
import sys, json
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

FLOOR = sys.argv[1]
X_TOP, Y_LEFT, SPAN = 9300.0, -10400.0, 18600.0
ENTRANCE = (1939.0, 1253.0)            # Main_Entrance_Floor: |X| 반폭, +Y 끝
Y_CLIP = 140.0                         # 이보다 +Y는 현관만
GARDENS = [(-6071, -5495, -3306, 89), (3306, -5495, 6071, 89)]   # Outside_Garden_Floor_L/R (x0, y0, x1, y1)

d = np.asarray(Image.open('%s_depth_full.png' % FLOOR))[..., 0].astype(np.int16)
H, W = d.shape
S = SPAN / W
px = lambda cm: max(1, int(round(cm / S)))
row_of = lambda X: int(round((X_TOP - X) / S))
col_of = lambda Y: int(round((Y - Y_LEFT) / S))

void = d >= 200
near = d < 130
isfloor = (d >= 125) & (d < 200)


def filter_components(mask, min_ext_cm, min_px=1):
    lab, n = ndi.label(mask, structure=np.ones((3, 3)))
    if n == 0:
        return mask
    sizes = ndi.sum(mask, lab, range(1, n + 1))
    keep = np.zeros(n + 1, bool)
    for i, sl in enumerate(ndi.find_objects(lab)):
        if sl is None:
            continue
        ext = max(sl[0].stop - sl[0].start, sl[1].stop - sl[1].start) * S
        keep[i + 1] = ext >= min_ext_cm and sizes[i] >= min_px
    return keep[lab]


blob = ndi.binary_opening(near, structure=np.ones((9, 9)))
thin = near & ~ndi.binary_dilation(blob, iterations=2)
wall = filter_components(ndi.binary_closing(thin, structure=np.ones((7, 7))), 150, 60)
edge = void & ndi.binary_dilation(~void, iterations=3)
edge = filter_components(ndi.binary_opening(edge, structure=np.ones((2, 2))), 160, 80)

# 건물 영역: 바닥이나 구조물이 보이는 곳 + 정문 쪽 잘라내기
col = np.asarray(Image.open('%s_color_full.png' % FLOOR)).astype(np.int16)
bld = (col.max(axis=2) > 20) | wall
bld = ndi.binary_closing(bld, structure=np.ones((15, 15)))
lab3, n3 = ndi.label(bld)
s3 = ndi.sum(bld, lab3, range(1, n3 + 1))
bld = np.isin(lab3, np.nonzero(s3 >= 20000)[0] + 1)
bld = ndi.binary_fill_holes(bld)
yy = Y_LEFT + np.arange(W) * S
xx = X_TOP - np.arange(H) * S
# v2 (2026-11-27): 정문 쪽(Y > 140)도 건물은 남기고 정문 앞 광장만 뺌
#  - 가로 통로: Main_Corridor02_Floor/Wall (전체 폭, Y <= 691)
#  - 양쪽 날개: Main_Hotel_4L (|X| 6615~8333, Y <= 3405)
#  - 가운데 현관 + 계단실: |X| <= 3489, Y <= 1354 (Main_Entrance_Wall, EX_Main_Stairs)
#  - 지하 연회장: |X| <= 2100, Y <= 2677 (B1만)
M = 60.0
ax = np.abs(xx)[:, None]; yv = yy[None, :]
keep = (yv <= Y_CLIP) | (yv <= 691 + M)     | ((ax >= 6615 - M) & (ax <= 8333 + M) & (yv <= 3405 + M))     | ((ax <= 3489 + M) & (yv <= 1354 + M))
if FLOOR == 'B1':
    keep = keep | ((ax <= 2100 + M) & (yv <= 2677 + M))
bld[~keep] = False
ink = (wall | edge) & ndi.binary_dilation(bld, iterations=6)

# 벽 끊김 메우기
k = px(40)
fill = np.zeros_like(ink)
for horiz in (True, False):
    se1 = np.ones((1, px(100))) if horiz else np.ones((px(100), 1))
    fill |= ndi.binary_closing(ink, structure=se1) & ~ink
    se = np.ones((1, px(200))) if horiz else np.ones((px(200), 1))
    added = ndi.binary_closing(ink, structure=se) & ~ink
    sh = (k, 0) if horiz else (0, k)
    a = np.roll(isfloor, sh, axis=(0, 1))
    b = np.roll(isfloor, (-sh[0], -sh[1]), axis=(0, 1))
    fill |= added & ~(isfloor & a & b)
ink = ink | fill

# 잡음 제거
ink = filter_components(ink, 400, 150)
lab4, n4 = ndi.label(ink, structure=np.ones((3, 3)))
for i, sl in enumerate(ndi.find_objects(lab4)):
    if sl is None:
        continue
    if max(sl[0].stop - sl[0].start, sl[1].stop - sl[1].start) * S >= 600:
        continue
    comp = lab4 == i + 1
    m = px(150)
    y0_, y1_ = max(0, sl[0].start - m), min(H, sl[0].stop + m)
    x0_, x1_ = max(0, sl[1].start - m), min(W, sl[1].stop + m)
    if not (ink[y0_:y1_, x0_:x1_] & ~comp[y0_:y1_, x0_:x1_]).any():
        ink[comp] = False

# v2: 가로 통로(Main_Corridor02, |X| 3100~9000, Y 129~576) 위·아래 경계
#  촬영 높이에서 벽이 아니라 바닥 사이 틈(깊이 200 이상 가는 선)으로만 보여, 중정 아래처럼 양옆이 바닥이면 선이 빠짐
#  → 띠 안의 가로로 긴 틈을 경계선으로 그림 (날개·건물로 이어지는 곳은 틈이 없어 자연히 열림)
if FLOOR in ('1F', '2F'):
    ax_ = np.abs(xx)[:, None]
    band = (ax_ >= 3050) & (ax_ <= 8990) & (((yy[None, :] >= 60) & (yy[None, :] <= 150)) | ((yy[None, :] >= 560) & (yy[None, :] <= 650)))
    slit = (d >= 200) & band   # 위 경계(Y 약 100)·아래 경계(Y 약 600) 줄만 따로 봄
    slit = ndi.binary_closing(slit, structure=np.ones((px(220), 1)))     # X 방향 끊김(열주 기둥, 약 1.8m) 메움
    lab6, n6 = ndi.label(slit, structure=np.ones((3, 3)))
    for i, sl in enumerate(ndi.find_objects(lab6)):
        if sl is None:
            continue
        if (sl[0].stop - sl[0].start) * S >= 400 and (sl[1].stop - sl[1].start) * S <= 100:   # X로 4m 이상 (Y는 줄 높이 0.9m 안)
            ink |= ndi.binary_dilation(lab6 == i + 1, iterations=2)

# 현관 벽 (1층: 정문 쪽 윤곽을 닫음. 정문 개구부 |X| < 580 은 남김)
if FLOOR == '1F':   # v2: 현관 벽은 촬영에 안 잡혀 계속 그림
    t = px(30)
    ex, ey = ENTRANCE
    r0, r1 = row_of(ex), row_of(-ex)
    c_top, c_bot = col_of(100), col_of(ey)
    ink[r0 - t // 2:r0 + t // 2 + 1, c_top:c_bot + 1] = True          # +X 쪽 옆벽
    ink[r1 - t // 2:r1 + t // 2 + 1, c_top:c_bot + 1] = True          # -X 쪽 옆벽
    for (xa, xb) in ((580, ex), (-ex, -580)):                         # 아래 벽 (가운데 정문 열림)
        ink[row_of(xb):row_of(xa) + 1, c_bot - t // 2:c_bot + t // 2 + 1] = True

# 바깥 공간(중정): 둘레 벽이 실제로 둘러싼 경우만 빗금 마스크
hatch = np.zeros_like(ink)
for (x0, y0, x1, y1) in GARDENS:
    rs, re_ = row_of(x1), row_of(x0)
    cs, ce = col_of(y0), col_of(y1)
    m = px(150)
    sub = ink[rs - m:re_ + m, cs - m:ce + m]
    seal = px(80)                                   # 1.6m 이하 문틈은 막고 영역을 찾음
    sealed = ndi.binary_dilation(sub, iterations=seal)
    lab5, _ = ndi.label(~sealed)
    c = lab5[(re_ - rs) // 2 + m, (ce - cs) // 2 + m]
    if c == 0:
        continue
    reg = lab5 == c
    reg = ndi.binary_dilation(reg, iterations=seal) & ~ndi.binary_dilation(sub, iterations=2)
    if reg[0, :].any() or reg[-1, :].any() or reg[:, 0].any() or reg[:, -1].any():
        # 한쪽이 열려 있으면 중정 바닥 메시(Outside_Garden_Floor) 사각형 안으로 제한
        box = np.zeros_like(reg)
        box[m:m + (re_ - rs), m:m + (ce - cs)] = True
        reg &= box
        if FLOOR == 'B1':
            continue       # 지하에는 바깥 공간 없음
    hatch[rs - m:re_ + m, cs - m:ce + m] |= reg

ys, xs = np.nonzero(ink)
bbox = [float(X_TOP - (ys.max() + 1) * S), float(Y_LEFT + xs.min() * S), float(X_TOP - ys.min() * S), float(Y_LEFT + (xs.max() + 1) * S)]
Image.fromarray((ink * 255).astype(np.uint8)).save('%s_ink_full.png' % FLOOR)
Image.fromarray((hatch * 255).astype(np.uint8)).save('%s_hatch_full.png' % FLOOR)
json.dump({'bbox_xmin_ymin_xmax_ymax': bbox, 'hatch_px': int(hatch.sum())}, open('%s_extract.json' % FLOOR, 'w'))
print(FLOOR, 'ink bbox X %.0f..%.0f Y %.0f..%.0f' % (bbox[0], bbox[2], bbox[1], bbox[3]), 'hatch', int(hatch.sum()))
