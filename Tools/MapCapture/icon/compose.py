# 뷰포트 캡처(타일 4장 x 색/알파) -> 1024 투명 PNG 합성
import base64, io, sys
import numpy as np
from PIL import Image

D = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/icon_cap/'
TILE = 640          # 타일 하나의 출력 픽셀 (2x2 -> 1280 RT 공간)
OUT_SIZE = 1024
MARGIN = 0.08       # 칸 안 여백 (한 변 기준)
ALPHA_SCALE = 0.3   # 머티리얼 AlphaScale과 동일


def load(name):
    raw = base64.b64decode(open(D + name + '.txt', encoding='ascii').read())
    return np.asarray(Image.open(io.BytesIO(raw)).convert('RGB')).astype(np.float64) / 255.0


def plane_rect(calib):
    # 화면 평면의 경계(서브픽셀). 축 기즈모(왼쪽 아래) 영향 피하려고 x>=200만 본다
    g = calib[:, :, 0]
    cols = g[:, 200:].max(axis=0) > 0.05
    rows = g[:, 200:].max(axis=1) > 0.05
    xs = np.where(cols)[0] + 200
    ys = np.where(rows)[0]
    return xs.min(), ys.min(), xs.max() + 1, ys.max() + 1


def build_lut(calib, rect):
    # Calib: 표시 세로 방향 = U (아래 0 -> 위 1). 가운데 세로줄로 (입력 U -> 화면값) 곡선을 얻는다
    x0, y0, x1, y1 = rect
    cx = (x0 + x1) // 2
    col = calib[y0:y1, cx - 3:cx + 4, 0].mean(axis=1)
    n = len(col)
    u = 1.0 - (np.arange(n) + 0.5) / n
    order = np.argsort(col)
    disp = np.maximum.accumulate(col[order])
    lin = u[order]
    return disp, lin  # 화면값 -> 선형 입력값


def inv(disp_lut, lin_lut, v):
    return np.interp(v, disp_lut, lin_lut)


def fwd(disp_lut, lin_lut, x):
    o = np.argsort(lin_lut)
    return np.interp(x, lin_lut[o], disp_lut[o])


TILE_SPAN = 0.52    # 타일 하나가 보여 주는 RT 비율 (0.5 + 양옆 0.01 겹침)


def crop_tile(img, rect):
    x0, y0, x1, y1 = rect
    m = (TILE_SPAN - 0.5) / 2 / TILE_SPAN
    w, h = x1 - x0, y1 - y0
    x0, x1 = x0 + w * m, x1 - w * m
    y0, y1 = y0 + h * m, y1 - h * m
    chans = []
    for c in range(3):
        ch = Image.fromarray((np.clip(img[:, :, c], 0, 1) * 255).astype(np.uint8), mode='L')
        ch = ch.transform((TILE, TILE), Image.EXTENT, (x0, y0, x1, y1), resample=Image.BILINEAR)
        chans.append(np.asarray(ch).astype(np.float64) / 255.0)
    t = np.stack(chans, axis=2)
    # 표시 = RT를 반시계 90도 돌린 상태 -> 시계 90도로 되돌림
    return np.rot90(t, k=-1)


# 인벤토리 슬롯 재현 (WBP_InventoryItem: 112x112 슬롯, 아이콘 80x80, 거의 검은 배경 + 1px 베이지 테두리)
SLOT_SCALE = 4
PANEL_RGB = (10, 10, 10)          # 인벤토리 패널 배경
OUTLINE_RGB = (216, 212, 203)     # (0.686, 0.658, 0.604) 선형 -> sRGB


def slot_preview(icon):
    sz = 112 * SLOT_SCALE
    fill = tuple(round(c * 0.75 * 0.65) for c in PANEL_RGB)            # SlotBg 0.25 + SlotFilled 0.35 (검정)
    oa = 1 - (1 - 0.10) * (1 - 0.22)                                    # 두 테두리 알파 합
    outline = tuple(round(f * (1 - oa) + o * oa) for f, o in zip(fill, OUTLINE_RGB))
    from PIL import ImageDraw
    img = Image.new('RGBA', (sz + 64, sz + 64), PANEL_RGB + (255,))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((32, 32, 32 + sz - 1, 32 + sz - 1), radius=4 * SLOT_SCALE, fill=fill + (255,), outline=outline + (255,), width=SLOT_SCALE)
    ic = icon.resize((80 * SLOT_SCALE, 80 * SLOT_SCALE), Image.LANCZOS)
    off = 32 + (sz - ic.width) // 2
    img.alpha_composite(ic, (off, off))
    return img.convert('RGB')


def clip_wire(alpha):
    # 45° 대각선(머리 왼쪽 위 -> 꼬리 오른쪽 아래)에서 꼬리 끝 너머로 튀어나온 가는 철사를 잘라낸다.
    # 몸통 축 방향(1,1)/sqrt2로 투영해 구간별 폭을 보고, 꼬리 쪽에서 폭이 몸통의 30% 미만인 구간을 제거
    ys, xs = np.where(alpha > 0.5)
    t = (xs + ys) / np.sqrt(2)
    bins = np.arange(t.min(), t.max() + 2, 2.0)
    cnt, _ = np.histogram(t, bins)
    body = np.median(cnt[cnt > 0])
    cut = None
    for i in range(len(cnt) - 1, -1, -1):
        if cnt[i] >= body * 0.3:
            cut = bins[i + 1] + 2
            break
    yy, xx = np.mgrid[0:alpha.shape[0], 0:alpha.shape[1]]
    tt = (xx + yy) / np.sqrt(2)
    alpha = alpha.copy()
    alpha[tt > cut] = 0
    print('clip_wire cut at', round(float(cut), 1), 'of', round(float(t.max()), 1))
    return alpha


def main(name, out_png, mirror=False, clipwire=False, margin=MARGIN):
    calib = load('calib')
    amax = np.max([load('%s_t%d%d_a' % (name, tx, ty)) for tx in (0, 1) for ty in (0, 1)], axis=0)
    rect = plane_rect(amax)
    # 평면 가장자리 안티에일리어싱 1px 제외
    dl, ll = build_lut(calib, (rect[0] + 2, rect[1] + 2, rect[2] - 2, rect[3] - 2))
    full_c = np.zeros((TILE * 2, TILE * 2, 3))
    full_a = np.zeros((TILE * 2, TILE * 2))
    for ty in (0, 1):
        for tx in (0, 1):
            c = crop_tile(load('%s_t%d%d_c' % (name, tx, ty)), rect)
            a = crop_tile(load('%s_t%d%d_a' % (name, tx, ty)), rect)
            full_c[ty * TILE:(ty + 1) * TILE, tx * TILE:(tx + 1) * TILE] = c
            full_a[ty * TILE:(ty + 1) * TILE, tx * TILE:(tx + 1) * TILE] = a[:, :, 0]
    # 알파: SceneColorHDR의 A = 1 - 불투명도 (톤매핑 역변환 후)
    alpha = 1.0 - inv(dl, ll, full_a) / ALPHA_SCALE
    alpha = np.clip((alpha - 0.02) / 0.96, 0, 1)
    if clipwire:
        alpha = clip_wire(alpha)
    # 색: 화면값 -> 선형(프리멀티) -> 언프리멀티 -> 다시 화면값
    lin = inv(dl, ll, full_c)
    safe = np.maximum(alpha, 1e-3)[:, :, None]
    unp = np.clip(lin / safe, 0, 1)
    rgb = fwd(dl, ll, unp)
    rgba = np.dstack([rgb, alpha])
    img = Image.fromarray((np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8), mode='RGBA')
    # 물체 bbox 기준으로 정사각 칸에 일정 여백으로 배치
    ys, xs = np.where(alpha > 0.02)
    bx0, bx1, by0, by1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    obj = img.crop((bx0, by0, bx1, by1))
    if mirror:  # 좌우 반전 (조명 방향 때문에 반대 대각선으로 찍은 경우)
        obj = obj.transpose(Image.FLIP_LEFT_RIGHT)
    inner = int(OUT_SIZE * (1 - 2 * margin))
    s = inner / max(obj.width, obj.height)
    obj = obj.resize((max(1, round(obj.width * s)), max(1, round(obj.height * s))), Image.LANCZOS)
    canvas = Image.new('RGBA', (OUT_SIZE, OUT_SIZE), (0, 0, 0, 0))
    canvas.paste(obj, ((OUT_SIZE - obj.width) // 2, (OUT_SIZE - obj.height) // 2))
    canvas.save(out_png)
    slot_preview(canvas).save(out_png.replace('.png', '_onslot.png'))
    print('rect', rect, 'obj bbox', (bx0, by0, bx1, by1), 'scale', round(s, 3))


if __name__ == '__main__':
    opts = sys.argv[3:]
    mg = [float(o.split('=')[1]) for o in opts if o.startswith('margin=')]
    main(sys.argv[1], sys.argv[2], 'mirror' in opts, 'clipwire' in opts, mg[0] if mg else MARGIN)
