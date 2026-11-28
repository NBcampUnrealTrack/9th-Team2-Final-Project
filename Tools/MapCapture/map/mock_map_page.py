# 수첩 지도 페이지 합성본 (WBP_Notebook 지도 페이지 배치 값으로 재현: 디자이너에서는 지도 페이지가 숨겨져 직접 촬영 불가)
# 레이아웃(2026-11-27 갱신)
#   VBox_MapLeft 폭 562 -> Ov_Blueprint(좌우 여백 12) 폭 538, 높이 = 지도 높이에 맞춤(자동), 페이지 위쪽 정렬
#   Img_Blueprint(종이) + Img_BlueprintGrid(모눈 반복 52.6px = 20m) 모두 -1.2도
#   SizeBox_Map: 위 56 / 좌우 24 / 아래 22, MaxMapSize 490x340, -1.2도
#   테이프 2장(-32도, +30도), Txt_MapPlanTitle(왼쪽 위 26,16, -1.2도), Img_MapStamp(오른쪽 위 80,18, 8도)
# 사용: python mock_map_page.py <지도 png> <출력> <제목 층 이름> [층 탭 목록 예: 2F,1F,B1] [ANNEX]
import base64, io, sys
from PIL import Image, ImageDraw, ImageFont

MAP_PNG, OUT, FLOOR = sys.argv[1], sys.argv[2], sys.argv[3]
TABS = sys.argv[4].split(',') if len(sys.argv) > 4 else ['2F', '1F', 'B1']
ANNEX = len(sys.argv) > 5 and sys.argv[5] == 'ANNEX'
MARKER = tuple(float(v) for v in sys.argv[6].split(',')) if len(sys.argv) > 6 else None   # 월드 X,Y,Yaw
S = 2
PAGE_PAD = 30 * S
PAPER_PAGE = (240, 233, 214)
BP = (209, 222, 230)                          # T_NB_Blueprint 색
NAVY = (31, 56, 107)
OV_W = 538 * S
MAPMAX = (490 * S, 340 * S)

mp = Image.open(MAP_PNG).convert('RGBA')
sc = min(MAPMAX[0] / mp.width, MAPMAX[1] / mp.height)
mp = mp.resize((int(mp.width * sc), int(mp.height * sc)), Image.LANCZOS)
OV_H = 56 * S + mp.height + 52 * S

TAB_H = 12 * S + 40 * S + 30 * S
W, H = OV_W + 2 * PAGE_PAD + 24 * S, TAB_H + OV_H + 6 * S + 220 * S
img = Image.new('RGBA', (W, H), PAPER_PAGE + (255,))
d = ImageDraw.Draw(img)
ox, oy = PAGE_PAD + 12 * S, TAB_H + 6 * S


def rot_paste(layer, angle_deg_cw, x, y):
    # 레이어를 가운데 기준으로 회전해 (x, y)에 놓았던 것처럼 붙임 (UMG 각도: 양수 = 시계 방향)
    r = layer.rotate(-angle_deg_cw, expand=True, resample=Image.BICUBIC)
    img.alpha_composite(r, (int(x - (r.width - layer.width) / 2), int(y - (r.height - layer.height) / 2)))


# 종이 + 모눈 (같은 레이어로 -1.2도)
paper = Image.new('RGBA', (OV_W, OV_H), BP + (255,))
tile = Image.open('../../../../Content/UI/NoteBook/Textures/Deco/T_NB_BlueprintGrid.png').convert('RGBA')
t = int(round(52.6 * S))
tile = tile.resize((t, t), Image.LANCZOS)
for yy in range(0, OV_H, t):
    for xx in range(0, OV_W, t):
        paper.alpha_composite(tile, (xx, yy))
rot_paste(paper, -1.2, ox, oy)

# 지도 (-1.2도, 위쪽 정렬)
rot_paste(mp, -1.2, ox + (OV_W - mp.width) // 2, oy + 56 * S)

# 테이프
tape = Image.open(io.BytesIO(base64.b64decode(open('T_NB_Tape.txt').read()))).convert('RGBA').resize((130 * S, 38 * S))
rot_paste(tape, -32, ox - 30 * S, oy - 18 * S)
rot_paste(tape, 30, ox + OV_W - 130 * S + 30 * S, oy - 18 * S)

# 제목
f = ImageFont.truetype('C:/Windows/Fonts/NotoSerifKR-VF.ttf', 17 * S)
try:
    f.set_variation_by_axes([700])
except Exception:
    pass
title = ('HOTEL HOSTIA ANNEX \u2014 %s PLAN' if ANNEX else 'HOTEL HOSTIA \u2014 %s PLAN') % FLOOR
tb = d.textbbox((0, 0), title, font=f)
tl = Image.new('RGBA', (tb[2] + 8, tb[3] + 8), (0, 0, 0, 0))
ImageDraw.Draw(tl).text((0, 0), title, font=f, fill=NAVY + (255,))
rot_paste(tl, -1.2, ox + 26 * S, oy + 16 * S)

# 도장
st = Image.open('../../../../Content/UI/NoteBook/Textures/Deco/T_NB_Stamp_Copy1993.png').convert('RGBA').resize((130 * S, 27 * S), Image.LANCZOS)
rot_paste(st, 8, ox + OV_W - 22 * S - st.width, oy + OV_H - 10 * S - st.height)

# 현재 위치 마커 예시 (Canvas_MapMarker: 지도와 같은 크기·같은 -1.2도. 위치 = UV x 지도 크기, 화살표 각도 = Yaw + 90)
if MARKER:
    (mx, my, yaw) = MARKER
    u = (mx + 9153) / 18299.0
    v = (my + 10514) / 14219.0
    mk = Image.open('../../../../Content/UI/NoteBook/Textures/Deco/T_NB_MapMarker.png').convert('RGBA').resize((18 * S, 18 * S), Image.LANCZOS)
    layer = Image.new('RGBA', mp.size, (0, 0, 0, 0))
    mkr = mk.rotate(-(yaw + 90), expand=True, resample=Image.BICUBIC)
    layer.alpha_composite(mkr, (int(u * mp.width - mkr.width / 2), int(v * mp.height - mkr.height / 2)))
    rot_paste(layer, -1.2, ox + (OV_W - mp.width) // 2, oy + 56 * S)

# 층 탭 (위젯이 그림: 위치 표시용)
fx = ImageFont.truetype('C:/Windows/Fonts/NotoSansKR-VF.ttf', 15 * S)
x = ox + OV_W // 2 - (len(TABS) * 64 * S - 12 * S) // 2
for fl in TABS:
    sel = fl == FLOOR
    d.rounded_rectangle((x, 12 * S, x + 52 * S, 40 * S), radius=6 * S, outline=(90, 80, 70), width=S, fill=(225, 215, 195) if sel else None)
    d.text((x + 14 * S, 15 * S), fl, font=fx, fill=(40, 35, 30))
    x += 64 * S

img = img.resize((W // S, H // S), Image.LANCZOS).convert('RGB')
img.save(OUT)
print('saved', OUT, img.size, 'paper', OV_W // S, 'x', OV_H // S)
