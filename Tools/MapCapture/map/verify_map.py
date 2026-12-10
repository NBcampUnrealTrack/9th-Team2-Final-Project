# 수첩 지도 검증: DA_NotebookMap 본관 값 + FLCONotebookMapFloor::WorldToUV / ContainsLocation / 마커 각도(Yaw + MarkerYawOffset)를
# 그대로 옮겨, Test_Hotel의 아는 지점과 계단·엘리베이터를 지도 텍스처 위에 찍고 그려진 기호와 어긋남을 잰다.
import json, math, os
from PIL import Image, ImageDraw, ImageFont

R = 'C:/GitHub/9th-Team2-Final-Project/'
OUT = R + 'Saved/UIMock/'

# ---- DA_NotebookMap 본관 (에디터에서 읽은 값) ----
DA = {
    '2F': dict(min=(-9153, -10514, 350), max=(9146, 3705, 1300), swap=True, fu=False, fv=False, yawoff=90),
    '1F': dict(min=(-9153, -10514, -250), max=(9146, 3705, 350), swap=True, fu=False, fv=False, yawoff=90),
    # B1: 2026-12-04 본관 지하 지도 삭제 (T_Map_HotelNew_B1 / DA 항목 제거)
}
ORDER = ['2F', '1F']   # DA 배열 순서 = 위젯 판정 순서


def contains(f, p):
    return all(f['min'][k] <= p[k] <= f['max'][k] for k in range(3))


def world_to_uv(f, p):
    sx = f['max'][0] - f['min'][0]; sy = f['max'][1] - f['min'][1]
    rx = (p[0] - f['min'][0]) / sx; ry = (p[1] - f['min'][1]) / sy
    u = rx if f['swap'] else ry
    v = ry if f['swap'] else 1 - rx
    if f['fu']: u = 1 - u
    if f['fv']: v = 1 - v
    return min(max(u, 0), 1), min(max(v, 0), 1)


def floor_of(p):
    for n in ORDER:
        if contains(DA[n], p):
            return n
    return None


# ---- Test_Hotel 지점 (에디터에서 읽은 값; 플레이어 판정 Z는 캡슐 중심 = 바닥 + 약 96) ----
POINTS = [
    ('PS_FromOutdoor', (0, 1050, 100), -90),
    ('PlayerStart', (0, -1500, 100), -90),
    ('BP_Manager', (-581, -2205, 94), None),
    ('Trigger_ToOutdoor', (0, 1500, 150), None),
]
FLOOR_Z = {'1F': 102, '2F': 678}   # 승강장 바닥(6.8 / 582) + 96

font = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 13)
fontb = ImageFont.truetype('C:/Windows/Fonts/malgunbd.ttf', 15)
rows = []          # 어긋남 표
floor_rows = []    # 층 판정 표

for fl in reversed(ORDER):
    f = DA[fl]
    tex_path = R + 'Content/UI/Maps/T_Map_HotelNew_%s.png' % fl
    if not os.path.exists(tex_path):
        print('skip %s: no texture png (%s)' % (fl, tex_path))
        continue
    tex = Image.open(tex_path).convert('RGBA')
    W, H = tex.size
    alpha = tex.split()[3]
    ppm_u = W / ((f['max'][0] - f['min'][0]) / 100.0)   # 지도 px / m (가로)
    ppm_v = H / ((f['max'][1] - f['min'][1]) / 100.0)
    img = Image.new('RGBA', (W, H), (250, 248, 240, 255)); img.alpha_composite(tex)
    d = ImageDraw.Draw(img)

    def px(p):
        u, v = world_to_uv(f, p)
        return u * W, v * H

    def label(x, y, t, col):
        d.text((x + 7, y - 9), t, font=font, fill=col, stroke_width=2, stroke_fill=(255, 255, 255))

    plan = json.load(open(R + 'Saved/UIMock/map_cap/v3/%s_plan.json' % fl, encoding='utf8'))
    z = FLOOR_Z[fl]
    # 계단·엘리베이터: 예측 사각형(빨강) vs 그려진 기호 바운드(초록)
    items = [('계단%d' % (i + 1), s[:4]) for i, s in enumerate(plan['stairs'])] + \
            [('EV%d' % (i + 1), e[:4]) for i, e in enumerate(plan['elevators'])]
    for name, r in items:
        a = px((r[0], r[1], z)); b = px((r[2], r[3], z))
        x0, y0, x1, y1 = min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])
        # 그려진 기호 찾기: 예측 사각형 안쪽(가장자리 2px 안) 잉크의 바운드 → 바깥으로 6px까지 확장해 선 끝 찾기
        m = 6
        win = alpha.crop((int(x0) - m, int(y0) - m, int(x1) + m + 1, int(y1) + m + 1))
        ww, wh = win.size
        pix = win.load()
        cols = [sum(1 for yy in range(wh) if pix[xx, yy] > 100) for xx in range(ww)]
        rws = [sum(1 for xx in range(ww) if pix[xx, yy] > 100) for yy in range(wh)]
        # 기호 테두리 = 잉크가 길게 이어진 열/행 중 가장 바깥 (예측 크기의 50% 이상)
        cx_ = [i for i, c in enumerate(cols) if c >= 0.5 * (y1 - y0)]
        ry_ = [i for i, c in enumerate(rws) if c >= 0.5 * (x1 - x0)]
        d.rectangle((x0, y0, x1, y1), outline=(220, 30, 30, 255), width=1)
        if cx_ and ry_:
            gx0, gx1 = cx_[0] + int(x0) - m, cx_[-1] + int(x0) - m
            gy0, gy1 = ry_[0] + int(y0) - m, ry_[-1] + int(y0) - m
            d.rectangle((gx0, gy0, gx1, gy1), outline=(20, 160, 60, 255), width=1)
            dcx = (gx0 + gx1) / 2 - (x0 + x1) / 2
            dcy = (gy0 + gy1) / 2 - (y0 + y1) / 2
            rows.append((fl, name, round(dcx, 1), round(dcy, 1), round(math.hypot(dcx / ppm_u, dcy / ppm_v), 2)))
        else:
            rows.append((fl, name, None, None, None))
        label(x1, (y0 + y1) / 2, name, (150, 20, 20))
        floor_rows.append((name, fl, (round((r[0] + r[2]) / 2), round((r[1] + r[3]) / 2), z), floor_of(((r[0] + r[2]) / 2, (r[1] + r[3]) / 2, z))))

    # Test_Hotel 지점 (1층 지점은 1F 그림에만 — 위젯도 플레이어가 있는 층에서만 마커 표시)
    for name, p, yaw in POINTS:
        if floor_of(p) != fl:
            continue
        x, y = px(p)
        d.ellipse((x - 5, y - 5, x + 5, y + 5), fill=(200, 30, 30, 255), outline=(255, 255, 255, 255))
        label(x, y, name, (120, 10, 10))
        if yaw is not None:
            ang = math.radians(yaw + f['yawoff'])          # UMG 각도: 0 = 위, 양수 = 시계 방향
            L = 40
            tx, ty = x + L * math.sin(ang), y - L * math.cos(ang)
            d.line((x, y, tx, ty), fill=(200, 30, 30, 255), width=3)
            for s in (150, -150):
                a2 = ang + math.radians(s)
                d.line((tx, ty, tx + 12 * math.sin(a2), ty - 12 * math.cos(a2)), fill=(200, 30, 30, 255), width=3)

    d.text((12, 8), '%s  빨강 = DA 공식으로 찍은 위치, 초록 = 지도에 그려진 기호 테두리' % fl, font=fontb, fill=(20, 20, 20))
    img.convert('RGB').save(OUT + 'map_verify_%s.png' % fl)

for name, p, yaw in POINTS:
    floor_rows.insert(0, (name, None, p, floor_of(p)))

json.dump({'offsets': rows, 'floors': floor_rows}, open(OUT + 'map_verify.json', 'w', encoding='utf8'), ensure_ascii=False, indent=1)
for r in rows: print(r)
for r in floor_rows: print(r)
