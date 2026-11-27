# 수첩 지도 현재 위치 마커: 위쪽을 가리키는 작은 화살표 (적갈색 #8C1F14 + 남색 얇은 외곽선, 투명 배경)
# 위젯 표시 크기 18px 기준, 텍스처 64x64 (밉 있음)
import sys
from PIL import Image, ImageDraw

N, SS = 64, 4
FILL = (0x8C, 0x1F, 0x14)
LINE = (31, 56, 107)
M = N * SS
img = Image.new('RGBA', (M, M), FILL + (0,))
d = ImageDraw.Draw(img)
# 화살촉 + 뒤쪽이 파인 모양 (위 = 진행 방향)
pts = [(0.50, 0.06), (0.88, 0.90), (0.50, 0.70), (0.12, 0.90)]
poly = [(x * M, y * M) for x, y in pts]
d.polygon(poly, fill=LINE + (255,))                      # 외곽선용 (조금 크게)
inner = []
cx, cy = 0.5 * M, 0.62 * M
for x, y in poly:                                       # 중심 쪽으로 줄여 안쪽 채움
    inner.append((cx + (x - cx) * 0.80, cy + (y - cy) * 0.80))
d.polygon(inner, fill=FILL + (255,))
img = img.resize((N, N), Image.LANCZOS)
img.save(sys.argv[1])
print('saved', sys.argv[1])
