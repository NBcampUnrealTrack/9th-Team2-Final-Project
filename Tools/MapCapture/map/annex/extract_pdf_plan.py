# 별관 건축 도면(벡터 PDF) -> 층별 벽 마스크·계단 선·엘리베이터 칸 (도면 좌표, m)
# 사용: python extract_pdf_plan.py <도면.pdf> <출력 폴더>
# 도면 좌표: 원점 = 기준선 1·A 교점, +x = 오른쪽(동, 기준선 1->5), +y = 아래(남, 기준선 A->D), 단위 m
# 쪽 순서: 0 B1, 1 1F, 2 2F, 3 3F, 4 4F
# 남기는 것(선 굵기·색으로 구분, 도면 범례 기준)
#   외벽: 검정 선 굵기 > 6pt / 내벽: 검정 4.5~5.5pt (+ 회색 속선) / 칸막이: 검정 2.3~2.6pt
#   문 자리: 벽 위에 덮인 흰 사각형(두께 5~8.5pt) 중 창호 선이 없는 것 -> 벽을 지움 (문 열림 호는 안 그림)
#   계단: 계단 칸(기준선 B~C, 양 끝 날개) 안의 가는 선 / 엘리베이터: 테두리 0.6~0.75pt 사각형(1.5~3.5m)
# 빼는 것: 글자, 치수선, 기준선, 가구·설비, 범례·제목 칸, 수영장 무늬 (위 조건에 안 걸림)
import json, os, sys
import pymupdf
from PIL import Image, ImageDraw

PX_PER_M = 100                       # 마스크 해상도 (1px = 1cm)
X0, Y0, X1, Y1 = -3.0, -3.0, 32.4, 22.0   # 마스크 범위 (도면 m)
FLOORS = ['B1', '1F', '2F', '3F', '4F']
GRID_X_M = {'1': 0.0, '2': 8.4, '3': 16.8, '4': 25.2, '5': 29.4}
GRID_Y_M = {'A': 0.0, 'B': 6.6, 'C': 12.4, 'D': 19.0}
# 계단 칸 (도면 m): A = 서쪽 날개, B = 동쪽 날개. 층에 계단이 없으면 선이 없어 자동으로 빠짐
STAIR_ZONES = {'A': (-1.55, 6.6, 2.25, 12.4), 'B': (27.15, 6.6, 30.95, 12.4)}


def page_grid(page):
    # 기준선 번호 동그라미 글자(맨 위 줄 1~5, 왼쪽 줄 A~D) 위치로 pt -> m 변환을 구함
    xs, ys = {}, {}
    for w in page.get_text('words'):
        t = w[4]
        if t in GRID_X_M and w[1] < 40:
            xs[t] = (w[0] + w[2]) / 2
        if t in GRID_Y_M and w[0] < 40:
            ys[t] = (w[1] + w[3]) / 2
    sx = (xs['5'] - xs['1']) / 29.4
    sy = (ys['D'] - ys['A']) / 19.0
    return xs['1'], ys['A'], sx, sy


def is_white(c):
    return c is not None and min(c) > 0.99


def is_black(c):
    return c is not None and max(c) < 0.15


def path_points(items, step=12):
    # 경로 항목 -> 연속 점 목록들 (곡선은 잘게 나눔)
    polys, cur = [], []
    for it in items:
        if it[0] == 'l':
            a, b = it[1], it[2]
            if cur and (abs(cur[-1][0] - a.x) > 1e-3 or abs(cur[-1][1] - a.y) > 1e-3):
                polys.append(cur); cur = []
            if not cur:
                cur = [(a.x, a.y)]
            cur.append((b.x, b.y))
        elif it[0] == 'c':
            p0, p1, p2, p3 = it[1], it[2], it[3], it[4]
            if cur and (abs(cur[-1][0] - p0.x) > 1e-3 or abs(cur[-1][1] - p0.y) > 1e-3):
                polys.append(cur); cur = []
            if not cur:
                cur = [(p0.x, p0.y)]
            for i in range(1, step + 1):
                t = i / step
                x = (1 - t) ** 3 * p0.x + 3 * (1 - t) ** 2 * t * p1.x + 3 * (1 - t) * t * t * p2.x + t ** 3 * p3.x
                y = (1 - t) ** 3 * p0.y + 3 * (1 - t) ** 2 * t * p1.y + 3 * (1 - t) * t * t * p2.y + t ** 3 * p3.y
                cur.append((x, y))
        elif it[0] == 're':
            r = it[1]
            if cur:
                polys.append(cur); cur = []
            polys.append([(r.x0, r.y0), (r.x1, r.y0), (r.x1, r.y1), (r.x0, r.y1), (r.x0, r.y0)])
        elif it[0] == 'qu':
            q = it[1]
            if cur:
                polys.append(cur); cur = []
            polys.append([(q.ul.x, q.ul.y), (q.ur.x, q.ur.y), (q.lr.x, q.lr.y), (q.ll.x, q.ll.y), (q.ul.x, q.ul.y)])
    if cur:
        polys.append(cur)
    return polys


def main(pdf, out):
    os.makedirs(out, exist_ok=True)
    doc = pymupdf.open(pdf)
    W, H = int((X1 - X0) * PX_PER_M), int((Y1 - Y0) * PX_PER_M)
    summary = {}
    for pi, fl in enumerate(FLOORS):
        page = doc[pi]
        gx, gy, sx, sy = page_grid(page)

        def M(x, y):   # pt -> 도면 m
            return (x - gx) / sx, (y - gy) / sy

        def PX(x, y):  # pt -> 마스크 px
            mx, my = M(x, y)
            return ((mx - X0) * PX_PER_M, (my - Y0) * PX_PER_M)

        dr = page.get_drawings()
        wall = Image.new('L', (W, H), 0)
        wd = ImageDraw.Draw(wall)
        stair = Image.new('L', (W, H), 0)
        sd = ImageDraw.Draw(stair)
        kinds = {'ext': 0, 'int': 0, 'part': 0, 'door': 0, 'window': 0}
        elev = []
        thin_after = []   # (index, rect) 가는 선: 창호 판정용
        for i, g in enumerate(dr):
            if g['type'] == 's' and (g.get('width') or 0) < 1.0 and not is_white(g.get('color')):
                thin_after.append((i, g['rect']))
        for i, g in enumerate(dr):
            w = g.get('width') or 0
            col, fill = g.get('color'), g.get('fill')
            if g['type'] == 's' and is_black(col) and (w > 6 or 4.5 < w < 5.5 or 2.3 < w < 2.6):
                k = 'ext' if w > 6 else ('int' if w > 4.5 else 'part')
                kinds[k] += 1
                lw = max(1, int(round(w / sx * PX_PER_M)))
                for poly in path_points(g['items']):
                    pts = [PX(*p) for p in poly]
                    wd.line(pts, fill=255, width=lw, joint='curve')
                    for p in (pts[0], pts[-1]):   # 끝 모서리 (각진 끝 대신 정사각)
                        h = lw / 2
                        wd.rectangle((p[0] - h, p[1] - h, p[0] + h, p[1] + h), fill=255)
            elif g['type'] == 'f' and is_white(fill) and len(g['items']) == 1 and g['items'][0][0] == 're':
                r = g['rect']
                t, L = min(r.width, r.height), max(r.width, r.height)
                if 5.0 <= t <= 8.5 and L < 140:
                    # 이 사각형 뒤에 그려진 가는 선이 안에 있으면 창호(벽 유지), 없으면 문 자리(벽 지움)
                    rr = pymupdf.Rect(r.x0 - 0.5, r.y0 - 0.5, r.x1 + 0.5, r.y1 + 0.5)
                    win = any(j > i and rr.contains(q) for j, q in thin_after if j < i + 12)
                    if win:
                        kinds['window'] += 1
                    else:
                        kinds['door'] += 1
                        a, b = PX(r.x0, r.y0), PX(r.x1, r.y1)
                        wd.rectangle((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])), fill=0)
            elif g['type'] == 'fs' and 0.6 <= w <= 0.75 and not is_white(col) and len(g['items']) == 1 and g['items'][0][0] == 're':
                r = g['rect']
                (ax, ay), (bx, by) = M(r.x0, r.y0), M(r.x1, r.y1)
                if 1.5 <= bx - ax <= 3.6 and 1.5 <= by - ay <= 3.6 and 6.0 <= ay and by <= 13.0:
                    elev.append([round(ax, 3), round(ay, 3), round(bx, 3), round(by, 3)])
        # 계단 선: 계단 칸 안의 가는 선 (흰색·글자 제외)
        stairs = {}
        for name, (zx0, zy0, zx1, zy1) in STAIR_ZONES.items():
            n = 0
            for g in dr:
                w = g.get('width') or 0
                if g['type'] != 's' or w >= 1.0 or is_white(g.get('color')):
                    continue
                (ax, ay), (bx, by) = M(g['rect'].x0, g['rect'].y0), M(g['rect'].x1, g['rect'].y1)
                if ax >= zx0 and bx <= zx1 and ay >= zy0 and by <= zy1:
                    n += 1
                    for poly in path_points(g['items']):
                        sd.line([PX(*p) for p in poly], fill=255, width=2)
            if n:
                stairs[name] = {'zone': [zx0, zy0, zx1, zy1], 'lines': n}
        # 엘리베이터 겹침 정리
        uniq = []
        for e in sorted(elev):
            if not any(abs(e[0] - u[0]) < 0.3 and abs(e[1] - u[1]) < 0.3 for u in uniq):
                uniq.append(e)
        wall.save(os.path.join(out, '%s_dwg_walls.png' % fl))
        stair.save(os.path.join(out, '%s_dwg_stairs.png' % fl))
        summary[fl] = {'page': pi, 'scale_pt_per_m': [round(sx, 3), round(sy, 3)], 'kinds': kinds,
                       'elevators': uniq, 'stairs': stairs}
        print(fl, summary[fl])
    json.dump({'mask_bounds_m': [X0, Y0, X1, Y1], 'px_per_m': PX_PER_M, 'floors': summary},
              open(os.path.join(out, 'dwg_summary.json'), 'w'), indent=1)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
