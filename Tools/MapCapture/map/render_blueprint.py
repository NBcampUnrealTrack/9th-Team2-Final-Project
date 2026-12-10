# 층 도면 데이터(json) -> 청사진 스타일 PNG (손으로 그린 느낌)
# 입력 json: {"floor":"1F","world_min":[x,y],"world_max":[x,y],
#   "walls":[[x0,y0,x1,y1],...]      월드 좌표 사각형 (위에서 본 벽 단면)
#   "wall_mask": {"png": 경로, "world_min":[x,y], "world_max":[x,y]}  (선택) 촬영본에서 뽑은 벽 마스크
#   "doors":[[x0,y0,x1,y1],...]      문 개구부 사각형
#   "stairs":[[x0,y0,x1,y1,axis],...] axis 'x' 또는 'y' = 계단 진행 방향
#   "elevators":[[x0,y0,x1,y1],...]}
# 지도 방향: 이미지 위쪽 = 월드 +X, 오른쪽 = 월드 +Y (DA 기본값, bSwapAxes/Flip 없음)
# 출력: 게임 텍스처용(모눈 + 도면 선 + 기호만), deco 옵션이면 비교용 사본(제목·도장 추가)
import json, sys, math, random
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

PAPER = (214, 226, 234)       # 연한 청사진 종이
GRID_MINOR = (190, 207, 220)
GRID_MAJOR = (165, 186, 205)
INK = (28, 46, 92)            # 남색 선
STAMP = (52, 64, 92)          # 도장: 남색·회색 계열 (잉크 빠진 느낌)
SERIF = 'C:/Windows/Fonts/NotoSerifKR-VF.ttf'
SANS = 'C:/Windows/Fonts/NotoSansKR-VF.ttf'
MAX_MAP_SIZE = (500, 340)     # WBP_Notebook MaxMapSize (수첩 화면에서 지도 최대 크기)


def font(path, size, weight=None):
    f = ImageFont.truetype(path, size)
    if weight:
        try:
            f.set_variation_by_axes([weight])
        except Exception:
            pass
    return f


def smooth_noise(w, h, cell, seed):
    # 저주파 노이즈 (-1~1): 격자 난수를 bicubic으로 키움
    rng = np.random.default_rng(seed)
    gw, gh = max(2, w // cell + 3), max(2, h // cell + 3)
    g = (rng.random((gh, gw)) * 255).astype(np.uint8)
    im = Image.fromarray(g, 'L').resize((gw * cell, gh * cell), Image.BICUBIC).crop((cell, cell, cell + w, cell + h))
    return np.asarray(im, dtype=np.float32) / 127.5 - 1.0


def warp(mask, amp, cell, seed):
    # 잉크 마스크를 부드러운 변위장으로 살짝 휘게 함 (손떨림)
    h, w = mask.shape
    dx = smooth_noise(w, h, cell, seed) * amp
    dy = smooth_noise(w, h, cell, seed + 1) * amp
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    sx = np.clip(xx + dx, 0, w - 1.001)
    sy = np.clip(yy + dy, 0, h - 1.001)
    x0, y0 = sx.astype(np.int32), sy.astype(np.int32)
    fx, fy = sx - x0, sy - y0
    m = mask.astype(np.float32)
    a = m[y0, x0] * (1 - fx) + m[y0, x0 + 1] * fx
    b = m[y0 + 1, x0] * (1 - fx) + m[y0 + 1, x0 + 1] * fx
    return a * (1 - fy) + b * fy


def render(data, out, px_per_m=34, margin_m=3.0, ss=2, deco=False, grid_m=(1, 5), wall_min_px=0, transparent=False):
    # transparent=True: 종이·모눈 없이 도면 선·기호·빗금만 (배경 투명 RGBA). 모눈은 위젯 종이에 반복 텍스처로 깖
    # swap=True: 이미지 오른쪽 = +X, 아래 = +Y (DA bSwapAxes=true). 기본은 위 = +X, 오른쪽 = +Y
    swap = data.get('orient') == 'swap'
    px_per_m = data.get('px_per_m', px_per_m)
    grid_m = tuple(data.get('grid_m', grid_m))
    wall_min_px = data.get('wall_min_px', wall_min_px)
    (wx0, wy0), (wx1, wy1) = data['world_min'], data['world_max']
    sc = px_per_m / 100.0 * ss
    pad = int(margin_m * px_per_m * ss)
    tu = max(px_per_m, 34) * ss          # 제목·도장 크기 기준 (작은 축척에서도 읽히게)
    title_h = int(2.6 * tu) if deco else 0
    if swap:
        W = int((wx1 - wx0) * sc) + pad * 2
        H = int((wy1 - wy0) * sc) + pad * 2 + title_h
    else:
        W = int((wy1 - wy0) * sc) + pad * 2
        H = int((wx1 - wx0) * sc) + pad * 2 + title_h

    def P(x, y):
        if swap:
            return (pad + (x - wx0) * sc, title_h + pad + (y - wy0) * sc)
        return (pad + (y - wy0) * sc, title_h + pad + (wx1 - x) * sc)

    def R(r):
        ax, ay = P(r[0], r[1]); bx, by = P(r[2], r[3])
        return (min(ax, bx), min(ay, by), max(ax, bx), max(ay, by))

    # 종이 + 모눈 (모눈은 인쇄된 것이라 흔들림 없음)
    img = Image.new('RGB', (W, H), PAPER)
    d = ImageDraw.Draw(img)
    step = max(4, int(round(grid_m[0] * px_per_m * ss)))
    every = max(1, int(round(grid_m[1] / grid_m[0])))
    for i, x in enumerate(range(0, W, step)):
        d.line((x, 0, x, H), fill=GRID_MAJOR if i % every == 0 else GRID_MINOR, width=ss * (2 if i % every == 0 else 1))
    for i, y in enumerate(range(0, H, step)):
        d.line((0, y, W, y), fill=GRID_MAJOR if i % every == 0 else GRID_MINOR, width=ss * (2 if i % every == 0 else 1))

    # 잉크는 별도 마스크에 그린 뒤 흔들림·농도 얼룩을 입혀 합성
    ink = Image.new('L', (W, H), 0)
    k = ImageDraw.Draw(ink)
    lw = max(2, int(0.22 * px_per_m * ss), data.get('symbol_min_px', 0) * ss)   # 기호 선 굵기 (작은 축척이면 최소값)
    thin, hair = max(1, lw // 3), max(1, lw // 4)

    if 'wall_mask' in data:
        wm = data['wall_mask']
        m = Image.open(wm['png']).convert('L')
        (mx0, my0), (mx1, my1) = wm['world_min'], wm['world_max']
        if swap:   # 마스크는 촬영 방향(위 +X, 오른쪽 +Y) -> 시계 90도 돌리면 (오른쪽 +X, 아래 +Y)
            m = m.transpose(Image.ROTATE_270)
            a = P(mx0, my0); b = P(mx1, my1)
        else:
            a = P(mx1, my0); b = P(mx0, my1)      # 마스크 좌상단 = (+X 최대, Y 최소)
        m = m.resize((int(b[0] - a[0]), int(b[1] - a[1])), Image.BOX)
        m = m.point(lambda v: 255 if v > 40 else int(v * 6))   # 축소로 흐려진 가는 선 살림
        if wall_min_px:
            m = m.filter(ImageFilter.MaxFilter(wall_min_px * ss // 2 * 2 + 1))   # 수첩 화면에서도 보이게 최소 두께
        ink.paste(255, (int(a[0]), int(a[1])), m)

    for s in data.get('stairs', []):
        r = R(s[:4]); axis = s[4] if len(s) > 4 else 'x'
        if swap:   # 화면 기준 축으로 변환 ('x' = 화면 세로 방향으로 그리는 분기)
            axis = 'y' if axis == 'x' else 'x'
        k.rectangle(r, fill=0)   # 계단 자리의 촬영 선은 지우고 기호로 대체
        k.rectangle(r, outline=255, width=thin)
        n = max(4, int(((r[3] - r[1]) if axis == 'x' else (r[2] - r[0])) / max(0.3 * px_per_m * ss, 7 * ss)))   # 디딤판 간격 (최소 7px)
        if axis == 'x':
            for i in range(1, n):
                y = r[1] + (r[3] - r[1]) * i / n
                k.line((r[0], y, r[2], y), fill=255, width=hair)
            cx = (r[0] + r[2]) / 2
            k.line((cx, r[3] - 6 * ss, cx, r[1] + 6 * ss), fill=255, width=hair)
            k.polygon([(cx, r[1] + 4 * ss), (cx - 6 * ss, r[1] + 16 * ss), (cx + 6 * ss, r[1] + 16 * ss)], fill=255)
        else:
            for i in range(1, n):
                x = r[0] + (r[2] - r[0]) * i / n
                k.line((x, r[1], x, r[3]), fill=255, width=hair)
            cy = (r[1] + r[3]) / 2
            k.line((r[0] + 6 * ss, cy, r[2] - 6 * ss, cy), fill=255, width=hair)
            k.polygon([(r[2] - 4 * ss, cy), (r[2] - 16 * ss, cy - 6 * ss), (r[2] - 16 * ss, cy + 6 * ss)], fill=255)
    for e in data.get('elevators', []):
        r = R(e)
        k.rectangle(r, fill=0)
        k.rectangle(r, outline=255, width=max(1, lw // 2))
        k.line((r[0], r[1], r[2], r[3]), fill=255, width=hair)
        k.line((r[0], r[3], r[2], r[1]), fill=255, width=hair)
    for w in data.get('walls', []):
        k.rectangle(R(w), fill=255)
    for dr in data.get('doors', []):
        r = R(dr)
        k.rectangle(r, fill=0)
        w_, h_ = r[2] - r[0], r[3] - r[1]
        if w_ >= h_:
            hx, hy, L = r[0], (r[1] + r[3]) / 2, w_
            k.line((hx, hy, hx, hy + L), fill=255, width=hair)
        else:
            hx, hy, L = (r[0] + r[2]) / 2, r[1], h_
            k.line((hx, hy, hx + L, hy), fill=255, width=hair)
        k.arc((hx - L, hy - L, hx + L, hy + L), 0, 90, fill=200, width=max(1, lw // 5))

    # 바깥 공간(중정 등): 아주 옅은 45도 빗금
    hatch_a = None
    if 'hatch_mask' in data:
        hm = data['hatch_mask']
        hmask = Image.open(hm['png']).convert('L')
        (hx0, hy0), (hx1, hy1) = hm['world_min'], hm['world_max']
        if swap:
            hmask = hmask.transpose(Image.ROTATE_270)
            a_ = P(hx0, hy0); b_ = P(hx1, hy1)
        else:
            a_ = P(hx1, hy0); b_ = P(hx0, hy1)
        hmask = hmask.resize((int(b_[0] - a_[0]), int(b_[1] - a_[1])), Image.BOX)
        lines = Image.new('L', (W, H), 0)
        ld = ImageDraw.Draw(lines)
        sp = max(6 * ss, int(1.2 * px_per_m * ss))                 # 빗금 간격 약 1.2m
        for o in range(-H, W, sp):
            ld.line((o, H, o + H, 0), fill=255, width=max(1, ss))
        hm_full = Image.new('L', (W, H), 0)
        hm_full.paste(hmask, (int(a_[0]), int(a_[1])))
        hatch_a = (np.asarray(lines, np.float32) / 255.0) * (np.asarray(hm_full, np.float32) / 255.0) * 0.22

    m = np.asarray(ink, dtype=np.float32) / 255.0
    m = warp(m, amp=0.35 * ss, cell=28 * ss, seed=7)                    # 미세한 흔들림
    dens = 0.80 + 0.14 * smooth_noise(W, H, 60 * ss, 11) + 0.06 * smooth_noise(W, H, 6 * ss, 12)   # 농도 얼룩 + 종이 결
    a = np.clip(m * np.clip(dens, 0.6, 1.0), 0, 1)
    if hatch_a is not None:
        a = np.maximum(a, hatch_a)
    a_img = Image.fromarray((a * 255).astype(np.uint8), 'L').filter(ImageFilter.GaussianBlur(0.45 * ss))
    if transparent:
        img = Image.new('RGBA', (W, H), INK + (0,))
        img.putalpha(a_img)
    else:
        img.paste(Image.new('RGB', (W, H), INK), (0, 0), a_img)

    if deco:
        d = ImageDraw.Draw(img)
        tf = font(SERIF, int(1.15 * tu), 700)
        d.text((pad, int(0.7 * tu)), 'HOTEL HOSTIA \u2014 %s PLAN' % data['floor'], font=tf, fill=INK)
        d.line((pad, title_h - int(0.35 * tu), W - pad, title_h - int(0.35 * tu)), fill=INK, width=ss * 2)
        sf = font(SANS, int(0.95 * tu), 800)
        txt = 'COPY \u00b7 1993'
        tb = d.textbbox((0, 0), txt, font=sf)
        sw, sh = tb[2] - tb[0] + 40 * ss, tb[3] - tb[1] + 28 * ss
        st = Image.new('L', (sw, sh), 0)
        sd = ImageDraw.Draw(st)
        sd.rectangle((3 * ss, 3 * ss, sw - 3 * ss, sh - 3 * ss), outline=255, width=4 * ss)
        sd.text((20 * ss - tb[0], 14 * ss - tb[1]), txt, font=sf, fill=255)
        rnd = random.Random(1993)
        px = st.load()
        for _ in range(sw * sh // 7):
            x, y = rnd.randrange(sw), rnd.randrange(sh)
            px[x, y] = int(px[x, y] * 0.3)
        st = st.rotate(8, expand=True, resample=Image.BICUBIC)
        img.paste(Image.new('RGB', st.size, STAMP), (W - pad - st.width, int(0.35 * tu)), st.point(lambda v: int(v * 0.7)))

    img = img.resize((W // ss, H // ss), Image.LANCZOS)
    img.save(out)
    # 수첩 화면 크기 사본 (MaxMapSize 안에 비율 유지)
    s = min(MAX_MAP_SIZE[0] / img.width, MAX_MAP_SIZE[1] / img.height)
    img.resize((max(1, round(img.width * s)), max(1, round(img.height * s))), Image.LANCZOS).save(out.replace('.png', '_ingame.png'))
    print('saved', out, img.size)


if __name__ == '__main__':
    render(json.load(open(sys.argv[1], encoding='utf-8')), sys.argv[2], deco='deco' in sys.argv[3:], transparent='transparent' in sys.argv[3:])
