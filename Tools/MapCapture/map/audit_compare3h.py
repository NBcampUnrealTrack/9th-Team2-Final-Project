# 본관 재검수 2단계 (세 높이·문 제외판): audit3h/audit_<층>_x/y_*.json vs <층>_ink_full.png(지금 지도 선) 비교
# audit3h_trace_ue.py 결과용. 판정 규칙은 audit_compare.py와 같고, 벽 = +150·+250 둘 다 막힘(또는 창 +50·+250), 문 액터 충돌은 이미 빠져 있음
# 사용: python audit_compare3h.py <층>   (작업 폴더: Saved/UIMock/map_cap/v3) -> ../../map_audit3h_<층>.md/.png, audit3h/audit_<층>_cand.json
# 출력: ../../map_audit3h_<층>.md (빠진 벽 / 남은 벽 후보 표), ../../map_audit3h_<층>.png (표시 그림), audit3h/audit_<층>_cand.json (map_fixes 후보)
# 판정
#  - 트레이스 벽 = +150·+250 둘 다 막힘 또는 창(+50·+250 막힘, +150 뚫림). +50만 = 낮은 물체, +250만 = 문틀 위(버림). 문 액터 충돌 제외
#  - 지도 선 = 광선을 따라 읽은 선 마스크의 짧은 구간(1.5m 이하; 더 길면 광선이 선을 따라 지나간 것)
#  - 빠진 벽: 트레이스 벽 ±TOL 안에 지도 선이 없음 / 남은 벽: 지도 선 ±TOL 안에 아무 충돌(낮은 것 포함)도 없음
#  - 이웃 광선(4m 간격)에서 같은 자리(±40cm)로 이어지는 점은 한 구간으로 묶어 후보 사각형을 만듦
import sys, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FL = sys.argv[1]
X_TOP, Y_LEFT, SPAN = 9300.0, -10400.0, 18600.0
TOL = 60.0
LONG_RUN = 150.0
STEP = 400

ink = np.asarray(Image.open('%s_ink_full.png' % FL)) > 0
H, W = ink.shape
S = SPAN / W


dep = np.asarray(Image.open('../%s_depth_full.png' % FL))[..., 0]
voidm = dep >= 200


def near_void(x, y, r=TOL):
    # 바닥이 끝나는 경계(아트리움·중정·건물 밖) 근처: 지도 선이 충돌 없이 그려지는 게 정상
    r0 = int(round((X_TOP - x - r) / S)); r1 = int(round((X_TOP - x + r) / S))
    c0 = int(round((y - r - Y_LEFT) / S)); c1 = int(round((y + r - Y_LEFT) / S))
    return voidm[max(r0, 0):r1 + 1, max(c0, 0):c1 + 1].any()


def ink_at(x, y):
    r = int(round((X_TOP - x) / S)); c = int(round((y - Y_LEFT) / S))
    return 0 <= r < H and 0 <= c < W and ink[r, c]


def ink_runs(axis, f, a0, a1):
    runs, cur = [], None
    t = a0
    while t <= a1:
        v = ink_at(t, f) if axis == 'x' else ink_at(f, t)
        if v and cur is None:
            cur = t
        if not v and cur is not None:
            runs.append((cur, t - 5)); cur = None
        t += 5
    if cur is not None:
        runs.append((cur, a1))
    return runs


missing, leftover = [], []   # (axis, ray, pos)
shifted = []                 # (axis, ray, 트레이스 위치, 지도 선 위치) 같은 광선 1.5m 안 짝
SHIFT = 150.0
plan0 = json.load(open('%s_plan.json' % FL))
SYMBOLS = [r[:4] for r in plan0['stairs']] + [r[:4] for r in plan0['elevators']]


def excluded(x, y):
    # 계단·엘리베이터 기호 안(±50cm), 정문 앞 광장(지도에서 뺀 곳), 건물 범위 밖
    for r in SYMBOLS:
        if r[0] - 50 <= x <= r[2] + 50 and r[1] - 50 <= y <= r[3] + 50:
            return True
    if abs(x) <= 6200 and y >= 700 and not (abs(x) <= 3489 and y <= 1354) and not (FL == 'B1' and abs(x) <= 2100 and y <= 2677):
        return True
    (bx0, by0), (bx1, by1) = plan0['world_min'], plan0['world_max']
    return not (bx0 <= x <= bx1 and by0 <= y <= by1)


# 레벨 인스턴스(지도 촬영 때 안쪽이 안 불러와졌을 수 있음) 범위: Inst_Hotel_New 인구조사 값
LIS = [('LI_Restaurant', -139.5, -10176.1, 526.7, 2439.5, -8216.1, 1061.7), ('LI_Bar', -2442.3, -10261.7, 1.7, 110.3, -8217.7, 484.7),
       ('LI_Restroom_FeMale', -605.9, -5331.9, -2.4, 756.5, -4640, 449.9), ('LI_Restroom_FeMale2', -605.9, -5331.9, 572.8, 756.5, -4640, 1025.1),
       ('LI_Restroom_Male', -752.6, -4558, -5.0, 622.0, -3830.0, 493.5), ('LI_Restroom_Male2', -752.6, -4558, 570.8, 622.0, -3830.0, 1069.3)]
FZ = {'B1': -449, '1F': 126, '2F': 702}[FL]


def li_of(x0, y0, x1, y1):
    for n, a, b, c, d_, e, f_ in LIS:
        if c <= FZ <= f_ and x1 >= a - 50 and x0 <= d_ + 50 and y1 >= b - 50 and y0 <= e + 50:
            return n
    return ''


def xy(axis, f, pos):
    return (pos, f) if axis == 'x' else (f, pos)
stats = {'rays': 0, 'wall_hits': 0, 'low_hits': 0, 'ink_runs': 0}
for axis in ('x', 'y'):
    import glob
    rays_all = []
    for fn in sorted(glob.glob('audit3h/audit_%s_%s_*.json' % (FL, axis))):
        if fn.endswith('_cand.json'):
            continue
        rays_all += json.load(open(fn, encoding='utf-8'))['rays']
    seen = set()
    for ray in rays_all:
        if ray['ray'] in seen:
            continue
        seen.add(ray['ray'])
        f = ray['ray']; hits = ray['hits']
        stats['rays'] += 1
        a0 = -9300 if axis == 'x' else -10500
        a1 = 9300 if axis == 'x' else 3800
        last = hits[-1][0] if hits else a0   # 마지막 충돌 뒤는 광선이 끝까지 비어 있었음
        runs = ink_runs(axis, f, a0, a1)
        walls = [h for h, hi in hits if hi]
        anyh = [h for h, hi in hits]
        stats['wall_hits'] += len(walls); stats['low_hits'] += len(anyh) - len(walls); stats['ink_runs'] += len(runs)
        m_here = [h for h in walls if not any(s - TOL <= h <= e + TOL for s, e in runs) and not excluded(*xy(axis, f, h))]
        l_here = [(s + e) / 2 for s, e in runs if e - s <= LONG_RUN and not any(s - TOL <= h <= e + TOL for h in anyh) and not excluded(*xy(axis, f, (s + e) / 2)) and not near_void(*xy(axis, f, (s + e) / 2))]
        for h in list(m_here):
            near = [c for c in l_here if abs(c - h) <= SHIFT]
            if near:
                c = min(near, key=lambda c: abs(c - h))
                shifted.append((axis, f, h, c)); m_here.remove(h); l_here.remove(c)
        missing += [(axis, f, h) for h in m_here]
        leftover += [(axis, f, c) for c in l_here]


def group(points):
    # 같은 축, 이웃 광선, 같은 자리(±40cm)로 이어지는 점 묶기 → (axis, pos, f0, f1, n)
    out = []
    for axis in ('x', 'y'):
        pts = sorted([p for p in points if p[0] == axis], key=lambda p: (p[1], p[2]))
        used = [False] * len(pts)
        for i, p in enumerate(pts):
            if used[i]:
                continue
            grp = [p]; used[i] = True
            cur = p
            for j in range(i + 1, len(pts)):
                q = pts[j]
                if not used[j] and q[1] == cur[1] + STEP and abs(q[2] - cur[2]) <= 40:
                    grp.append(q); used[j] = True; cur = q
            pos = sum(g[2] for g in grp) / len(grp)
            out.append((axis, round(pos), grp[0][1], grp[-1][1], len(grp)))
    return sorted(out, key=lambda g: -g[4])


gm, gl = group(missing), group(leftover)


def rect(g):
    axis, pos, f0, f1, n = g
    half = STEP / 2
    if axis == 'x':   # X 방향 광선이 가로지른 벽 = Y 방향으로 뻗은 벽(X = pos)
        return [pos - 15, f0 - half, pos + 15, f1 + half]
    return [f0 - half, pos - 15, f1 + half, pos + 15]


# 그림: 보정 적용한 지도 미리보기 위에 표시 (빨강 = 빠진 벽, 주황 = 남은 벽). 묶음 2점 이상은 굵게
plan = json.load(open('%s_plan.json' % FL))
(wx0, wy0), (wx1, wy1) = plan['world_min'], plan['world_max']
tex = Image.open('preview_fix_%s.png' % FL).convert('RGBA')
TW, TH = tex.size
pad = 34
k = 0.114


def P(x, y):
    return (pad + (x - wx0) * k, pad + (y - wy0) * k)


img = Image.new('RGBA', tex.size, (250, 248, 240, 255)); img.alpha_composite(tex)
d = ImageDraw.Draw(img)
font = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 12)
for lst, col in ((missing, (220, 30, 30, 255)), (leftover, (240, 140, 0, 255))):
    for axis, f, pos in lst:
        x, y = (pos, f) if axis == 'x' else (f, pos)
        px, py = P(x, y)
        d.ellipse((px - 3, py - 3, px + 3, py + 3), fill=col)
for axis, f, h, c in shifted:
    a = P(*xy(axis, f, h)); b = P(*xy(axis, f, c))
    d.line((a[0], a[1], b[0], b[1]), fill=(40, 90, 220, 255), width=3)
for i, g in enumerate(gm + gl):
    if g[4] < 2:
        continue
    r = rect(g); a = P(r[0], r[1]); b = P(r[2], r[3])
    col = (220, 30, 30, 255) if i < len(gm) else (240, 140, 0, 255)
    d.rectangle((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])), outline=col, width=2)
    tag = ('M%d' % (i + 1)) if i < len(gm) else ('L%d' % (i - len(gm) + 1))
    d.text((max(a[0], b[0]) + 3, min(a[1], b[1])), tag, font=font, fill=col, stroke_width=2, stroke_fill=(255, 255, 255))
d.text((10, 6), '%s 검수: 빨강 = 빠진 벽, 주황 = 남은 벽(실제 뚫림), 파랑 선 = 위치 어긋남(지도 선 ↔ 실제 벽 0.6~1.5m). 사각형 = 이웃 광선 2개 이상 이어진 후보' % FL, font=font, fill=(0, 0, 0))
img.convert('RGB').save('../../map_audit3h_%s.png' % FL)

cand = {'missing': [{'id': 'M%d' % (i + 1), 'rect': rect(g), 'rays': g[4], 'axis': g[0], 'li': li_of(*rect(g))} for i, g in enumerate(gm)],
        'leftover': [{'id': 'L%d' % (i + 1), 'rect': rect(g), 'rays': g[4], 'axis': g[0]} for i, g in enumerate(gl)]}
json.dump(cand, open('audit3h/audit_%s_cand.json' % FL, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)

L = ['# 수첩 지도 재검수 %s (세 높이·문 제외 트레이스 vs 지도 선)' % FL, '',
     '- 광선: 4m 간격 가로·세로, 바닥 +50 / +150 / +250cm 연속 충돌. 벽 = +150·+250 둘 다(또는 창 +50·+250), 낮은 물체 = +50만, 문틀 위(+250만)는 버림. 문 액터(ALCODoor 계열) 충돌 제외',
     '- 광선 %d개, 벽 충돌 %d, 낮은 물체 %d, 지도 선 구간 %d' % (stats['rays'], stats['wall_hits'], stats['low_hits'], stats['ink_runs']),
     '- 빠진 벽 점 %d개 → 묶음 %d (2광선 이상 %d) / 남은 벽 점 %d개 → 묶음 %d (2광선 이상 %d)' % (
         len(missing), len(gm), sum(1 for g in gm if g[4] >= 2), len(leftover), len(gl), sum(1 for g in gl if g[4] >= 2)),
     '- 위치 어긋남(지도 선이 실제 벽에서 0.6~1.5m 비킴) %d곳 — 최대 %.0fcm' % (len(shifted), max([abs(a[2] - a[3]) for a in shifted] or [0])),
     '- 제외: 계단·엘리베이터 기호 안, 정문 앞 광장, 지도 범위 밖, (남은 벽) 바닥이 끝나는 경계 60cm 안',
     '- 그림: `map_audit3h_%s.png`, 후보 좌표: `map_cap/v3/audit3h/audit_%s_cand.json`' % (FL, FL), '',
     '주의: 광선 한 개에만 걸린 점은 문틀·기둥·난간·계단 손잡이일 가능성이 큼. 2광선(4m) 이상 이어진 묶음 위주로 보면 됨.', '',
     '## 빠진 벽 후보 (map_fixes walls 후보)', '', '| ID | 벽 방향 | 위치 | 구간 | 광선 수 | 후보 rect [x0, y0, x1, y1] | 레벨 인스턴스 |', '|---|---|---|---|---|---|---|']
for i, g in enumerate(gm):
    axis, pos, f0, f1, n = g
    if n < 2:
        continue
    L.append('| M%d | %s | %s = %d | %s %d ~ %d | %d | %s | %s |' % (i + 1, '세로(Y로 뻗음)' if axis == 'x' else '가로(X로 뻗음)', 'X' if axis == 'x' else 'Y', pos, 'Y' if axis == 'x' else 'X', f0, f1, n, [round(v) for v in rect(g)], li_of(*rect(g))))
L += ['', '## 남은 벽 후보 (map_fixes erase 후보)', '', '| ID | 벽 방향 | 위치 | 구간 | 광선 수 | 후보 rect | 레벨 인스턴스 |', '|---|---|---|---|---|---|---|']
for i, g in enumerate(gl):
    axis, pos, f0, f1, n = g
    if n < 2:
        continue
    L.append('| L%d | %s | %s = %d | %s %d ~ %d | %d | %s | %s |' % (i + 1, '세로(Y로 뻗음)' if axis == 'x' else '가로(X로 뻗음)', 'X' if axis == 'x' else 'Y', pos, 'Y' if axis == 'x' else 'X', f0, f1, n, [round(v) for v in rect(g)], li_of(*rect(g))))
L += ['', '## 광선 하나에만 걸린 점 (참고)', '', '- 빠진 벽 %d점, 남은 벽 %d점 (그림의 작은 점)' % (sum(1 for g in gm if g[4] < 2), sum(1 for g in gl if g[4] < 2))]
open('../../map_audit3h_%s.md' % FL, 'w', encoding='utf-8').write('\n'.join(L) + '\n')
print(FL, 'shifted', len(shifted)); print(FL, 'missing groups>=2 in LI', sum(1 for g in gm if g[4] >= 2 and li_of(*rect(g)))); print(FL, stats, 'missing', len(missing), 'groups>=2', sum(1 for g in gm if g[4] >= 2), 'leftover', len(leftover), 'groups>=2', sum(1 for g in gl if g[4] >= 2))
