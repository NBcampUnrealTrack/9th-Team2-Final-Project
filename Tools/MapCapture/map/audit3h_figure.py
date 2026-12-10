# 본관 재검수 그림: 지금 지도 선 / 제안 적용(메모리에서만, 파일 안 바꿈) / 제안 + 레벨 세 높이 충돌점
import json, glob, numpy as np
from PIL import Image, ImageDraw, ImageFont
X_TOP, Y_LEFT, SPAN = 9300.0, -10400.0, 18600.0
font = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 16)
PROPOSE = {   # 층: (erase, walls)  게임 cm
 'B1': ([[-230, -5800, -170, -4600], [165, -5800, 225, -4600]], []),
 '1F': ([[1760, -9000, 1820, -8400]], [[2397, -2081, 2597, -2041], [2271, -2330, 2321, -2230]]),
}
CASES = [('B1 L1·L2 지하 가운데 복도 벽 (레벨에서 벽 메시 삭제됨)', 'B1', (-1200, -6300, 1200, -4100), True),
         ('1F L1 식당 안쪽 선 (칸막이 소품 삭제)', '1F', (1000, -9600, 2600, -7800), True),
         ('1F M4·M5 동쪽 중요실 새 짧은 벽 (SM_Wall_27·28·42·44)', '1F', (1500, -3000, 3300, -1500), True),
         ('2F M9·M10 새 객실 템플릿 (L_Room_Template_C)', '2F', (-5800, -6700, -4000, -5000), False),
         ('2F M3·M4·M6~M8 서쪽 날개 복도 (창 메시·문 앞 판 겹침, 확인 필요)', '2F', (-7400, -4500, -5800, 0), False),
         ('1F·2F M1·M2 북쪽 창 메시 (건물 밖, 바닥 없음)', '1F', (-6500, -9000, -3000, -7000), False)]
def rays(fl):
    out = []
    for fn in glob.glob('audit3h/audit_%s_*_*.json' % fl):
        if 'cand' in fn: continue
        d = json.load(open(fn))
        for r in d['rays']: out.append((d['axis'], r['ray'], r['raw']))
    return out
def tile(fl, box, propose):
    x0, y0, x1, y1 = box
    ink = np.asarray(Image.open('%s_ink_full.png' % fl)) > 0
    S = SPAN / ink.shape[0]
    r0, r1 = int((X_TOP - x1) / S), int((X_TOP - x0) / S); c0, c1 = int((y0 - Y_LEFT) / S), int((y1 - Y_LEFT) / S)
    def to_img(m):
        sub = m[r0:r1, c0:c1].T[:, ::-1]            # 행 = +Y 아래, 열 = +X 오른쪽 (지도 텍스처 방향)
        im = Image.fromarray(np.where(sub, 40, 250).astype(np.uint8)).convert('RGB')
        return im
    after = ink.copy()
    if propose and fl in PROPOSE:
        er, wl = PROPOSE[fl]
        for (a, b, c, d) in er:
            after[int((X_TOP - c) / S):int((X_TOP - a) / S) + 1, int((b - Y_LEFT) / S):int((d - Y_LEFT) / S) + 1] = False
        for (a, b, c, d) in wl:
            cx, cy = (a + c) / 2, (b + d) / 2; a, c = min(a, cx - 15), max(c, cx + 15); b, d = min(b, cy - 15), max(d, cy + 15)
            after[int((X_TOP - c) / S):int((X_TOP - a) / S) + 1, int((b - Y_LEFT) / S):int((d - Y_LEFT) / S) + 1] = True
    t0, t1 = to_img(ink), to_img(after)
    t2 = t1.copy(); dr = ImageDraw.Draw(t2)
    def P(X, Y): return ((X - x0) / S, (Y - y0) / S)
    for axis, f, raw in rays(fl):
        for h, col in (('250', (40, 90, 220)), ('150', (220, 30, 30)), ('50', (240, 150, 0))):
            for p in raw[h]:
                X, Y = (p, f) if axis == 'x' else (f, p)
                if x0 <= X <= x1 and y0 <= Y <= y1:
                    px, py = P(X, Y); dr.ellipse((px - 3, py - 3, px + 3, py + 3), outline=col, width=2)
    return t0, t1, t2
rows = []
for title, fl, box, prop in CASES:
    a, b, c = tile(fl, box, prop)
    sc = max(1.0, 260 / a.height)
    a, b, c = [t.resize((int(t.width * sc), int(t.height * sc))) for t in (a, b, c)]
    w, h = a.size
    row = Image.new('RGB', (w * 3 + 40, h + 30), 'white'); d = ImageDraw.Draw(row)
    d.text((4, 4), '%s [%s] — 지금 지도 / %s / 레벨 충돌점(빨강 +150, 파랑 +250, 주황 +50, 문 제외)' % (title, fl, '제안 적용' if prop else '제안 없음(확인 필요)'), font=font, fill=(0, 0, 0))
    for i, t in enumerate((a, b, c)): row.paste(t, (i * (w + 20), 28))
    rows.append(row)
W = max(r.width for r in rows); H = sum(r.height + 8 for r in rows)
out = Image.new('RGB', (W, H), 'white'); y = 0
for r in rows: out.paste(r, (0, y)); y += r.height + 8
out.save('../../map_audit3h_compare.png'); print(out.size)
