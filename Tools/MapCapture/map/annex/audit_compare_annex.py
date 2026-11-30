# 별관 검수 2단계: audit/audit_<층>_<축>.json (레벨 충돌) vs 도면에서 옮긴 지도 선(plan/<층>_walls_world.npy) 비교
# 사용: python audit_compare_annex.py <층>   (작업 폴더 Saved/UIMock/map_cap/annex)
# 판정은 본관 audit_compare.py와 같음
#  - 빠진 벽(빨강): 레벨 벽(+60/+120 충돌 + +260 막힘) ±TOL 안에 지도 선 없음 = 도면에 없는데 레벨엔 벽
#  - 남은 벽(주황): 지도 선 ±TOL 안에 아무 충돌도 없음 = 도면엔 벽인데 레벨엔 뚫림
#  - 위치 어긋남(파랑): 같은 광선에서 1.5m 안에 짝
#  - 제외: 계단 기호 안, 지도 범위 밖, (남은 벽) 건물 바깥 경계 60cm 안은 그대로 셈 (별관은 바닥 끝 경계 = 외벽이라 제외 안 함)
#  - 엘리베이터 칸(±50cm) 안 후보는 '예정된 차이'로 따로 표시 (확인 목록에 안 넣음)
import sys, json, glob
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FL = sys.argv[1]
TOL, LONG_RUN, SHIFT, STEP = 60.0, 150.0, 150.0, 400
plan = json.load(open('plan/%s_plan.json' % FL))
(wx0, wy0), (wx1, wy1) = plan['world_min'], plan['world_max']
ink = np.load('plan/%s_walls_world.npy' % FL)       # 행 = +Y, 열 = +X, 2.5cm/px
CM = 2.5
H, W = ink.shape
STAIRS = [r[:4] for r in plan['stairs']]
ELEV = [r[:4] for r in plan['elevators']]


def ink_at(x, y):
    c = int((x - wx0) / CM); r = int((y - wy0) / CM)
    return 0 <= r < H and 0 <= c < W and ink[r, c]


def ink_runs(axis, f, a0, a1):
    runs, cur, t = [], None, a0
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


def in_rects(x, y, rects, m=50):
    return any(r[0] - m <= x <= r[2] + m and r[1] - m <= y <= r[3] + m for r in rects)


def excluded(x, y):
    return in_rects(x, y, STAIRS) or not (wx0 - 100 <= x <= wx1 + 100 and wy0 - 100 <= y <= wy1 + 100)


def xy(axis, f, pos):
    return (pos, f) if axis == 'x' else (f, pos)


missing, leftover, shifted = [], [], []
stats = {'rays': 0, 'wall_hits': 0, 'low_hits': 0, 'ink_runs': 0}
for axis in ('x', 'y'):
    fn = 'audit/audit_%s_%s.json' % (FL, axis)
    for ray in json.load(open(fn, encoding='utf-8'))['rays']:
        f, hits = ray['ray'], ray['hits']
        stats['rays'] += 1
        a0, a1 = (-3000, 3000) if axis == 'x' else (4000, 7950)
        runs = ink_runs(axis, f, a0, a1)
        walls = [h for h, hi in hits if hi]
        anyh = [h for h, hi in hits]
        stats['wall_hits'] += len(walls); stats['low_hits'] += len(anyh) - len(walls); stats['ink_runs'] += len(runs)
        m_here = [h for h in walls if not any(s - TOL <= h <= e + TOL for s, e in runs) and not excluded(*xy(axis, f, h))]
        l_here = [(s + e) / 2 for s, e in runs if e - s <= LONG_RUN and not any(s - TOL <= h <= e + TOL for h in anyh) and not excluded(*xy(axis, f, (s + e) / 2))]
        for h in list(m_here):
            near = [c for c in l_here if abs(c - h) <= SHIFT]
            if near:
                c = min(near, key=lambda c: abs(c - h))
                shifted.append((axis, f, h, c)); m_here.remove(h); l_here.remove(c)
        missing += [(axis, f, h) for h in m_here]
        leftover += [(axis, f, c) for c in l_here]


def group(points):
    out = []
    for axis in ('x', 'y'):
        pts = sorted([p for p in points if p[0] == axis], key=lambda p: (p[1], p[2]))
        used = [False] * len(pts)
        for i, p in enumerate(pts):
            if used[i]:
                continue
            grp, cur = [p], p
            used[i] = True
            for j in range(i + 1, len(pts)):
                q = pts[j]
                if not used[j] and q[1] == cur[1] + STEP and abs(q[2] - cur[2]) <= 40:
                    grp.append(q); used[j] = True; cur = q
            pos = sum(g[2] for g in grp) / len(grp)
            out.append((axis, round(pos), grp[0][1], grp[-1][1], len(grp)))
    return sorted(out, key=lambda g: -g[4])


def rect(g):
    axis, pos, f0, f1, n = g
    half = STEP / 2
    if axis == 'x':
        return [pos - 15, f0 - half, pos + 15, f1 + half]
    return [f0 - half, pos - 15, f1 + half, pos + 15]


def planned(g):
    r = rect(g)
    cx, cy = (r[0] + r[2]) / 2, (r[1] + r[3]) / 2
    return in_rects(cx, cy, ELEV, 60)


gm, gl = group(missing), group(leftover)
items = []
for kind, lst in (('M', gm), ('L', gl)):
    for i, g in enumerate(lst):
        items.append({'id': '%s%s%d' % (FL, kind, i + 1), 'kind': '빠진 벽' if kind == 'M' else '남은 벽', 'axis': g[0], 'pos': g[1],
                      'from': g[2], 'to': g[3], 'rays': g[4], 'rect': [round(v) for v in rect(g)], 'planned_elevator': planned(g)})
json.dump({'floor': FL, 'stats': stats, 'shifted': len(shifted), 'items': items}, open('audit/audit_%s_cand.json' % FL, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)

# 그림: 미리보기(렌더 결과) 위에 표시
tex = Image.open('plan/%s_render.png' % FL).convert('RGBA')
pad = 3.0 * plan['px_per_m']
k = plan['px_per_m'] / 100.0


def P(x, y):
    return (pad + (x - wx0) * k, pad + (y - wy0) * k)


img = Image.new('RGBA', tex.size, (250, 248, 240, 255)); img.alpha_composite(tex)
d = ImageDraw.Draw(img)
font = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 22)
for lst, col in ((missing, (220, 30, 30, 255)), (leftover, (240, 140, 0, 255))):
    for axis, f, pos in lst:
        px, py = P(*xy(axis, f, pos))
        d.ellipse((px - 6, py - 6, px + 6, py + 6), fill=col)
for axis, f, h, c in shifted:
    a = P(*xy(axis, f, h)); b = P(*xy(axis, f, c))
    d.line((a[0], a[1], b[0], b[1]), fill=(40, 90, 220, 255), width=5)
for it in items:
    if it['rays'] < 2:
        continue
    r = it['rect']; a = P(r[0], r[1]); b = P(r[2], r[3])
    col = (150, 150, 150, 255) if it['planned_elevator'] else ((220, 30, 30, 255) if it['kind'] == '빠진 벽' else (240, 140, 0, 255))
    d.rectangle((min(a[0], b[0]) - 4, min(a[1], b[1]) - 4, max(a[0], b[0]) + 4, max(a[1], b[1]) + 4), outline=col, width=4)
    d.text((max(a[0], b[0]) + 6, min(a[1], b[1])), it['id'], font=font, fill=col, stroke_width=3, stroke_fill=(255, 255, 255))
d.text((14, 8), '%s 검수: 빨강 = 레벨엔 벽, 도면엔 없음 / 주황 = 도면엔 벽, 레벨엔 뚫림 / 파랑 = 위치 어긋남 0.6~1.5m / 회색 = 엘리베이터 자리(예정된 차이)' % FL, font=font, fill=(0, 0, 0))
img.convert('RGB').save('audit/annex_audit_%s.png' % FL)
print(FL, stats, 'missing', len(missing), 'leftover', len(leftover), 'shifted', len(shifted),
      'groups>=2', sum(1 for it in items if it['rays'] >= 2 and not it['planned_elevator']),
      'elev', sum(1 for it in items if it['rays'] >= 2 and it['planned_elevator']))
