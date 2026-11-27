# 청사진 종이 위젯용 모눈 반복 타일 (투명 배경 RGBA): 타일 1장 = 큰 칸 1개(20m) = 작은 칸 5x5(4m)
# 색: 기존 지도 텍스처의 모눈(종이 214,226,234 위 가는 선 190,207,220 / 굵은 선 165,186,205)과 같게 보이도록 반투명 선
import sys
from PIL import Image, ImageDraw

N = 256
LINE = (150, 175, 200)
A_MINOR = int(255 * (214 - 190) / (214 - 150))   # 0.375
A_MAJOR = int(255 * (214 - 165) / (214 - 150))   # 0.77
img = Image.new('RGBA', (N, N), LINE + (0,))
d = ImageDraw.Draw(img)
for k in range(1, 5):
    p = round(N * k / 5)
    d.line((p, 0, p, N), fill=LINE + (A_MINOR,), width=4)
    d.line((0, p, N, p), fill=LINE + (A_MINOR,), width=4)
# 굵은 선은 타일 가장자리(반씩 나눠 이어 붙였을 때 한 줄이 되도록)
d.rectangle((0, 0, 3, N), fill=LINE + (A_MAJOR,))
d.rectangle((N - 4, 0, N, N), fill=LINE + (A_MAJOR,))
d.rectangle((0, 0, N, 3), fill=LINE + (A_MAJOR,))
d.rectangle((0, N - 4, N, N), fill=LINE + (A_MAJOR,))
img.save(sys.argv[1])
print('saved', sys.argv[1])
