# 층 절단 촬영 타일(3x3 카메라 x 2x2 화면 타일) -> 큰 이미지 (색, 깊이)
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'icon'))
import numpy as np
from PIL import Image
import compose as C   # load / plane_rect / crop_tile (아이콘 합성과 같은 화면 평면 처리)

D = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tiles') + '/'
C.D = D
FLOOR = sys.argv[1]
T = C.TILE  # 640
N = 3

depth_all = [C.load('%s_r%dc%d_d_t%d%d' % (FLOOR, r, c, tx, ty)) for r in range(N) for c in range(N) for tx in (0, 1) for ty in (0, 1)]
rect = (481, 30, 1125, 673)  # 아이콘 촬영과 같은 화면 평면 위치 (깊이 패스는 밝기가 넘쳐 자동 검출 불가)
print('plane rect', rect)
out = {}
for tag in ('c', 'd'):
    big = np.zeros((T * 2 * N, T * 2 * N, 3))
    for r in range(N):
        for c in range(N):
            for ty in (0, 1):
                for tx in (0, 1):
                    t = C.crop_tile(C.load('%s_r%dc%d_%s_t%d%d' % (FLOOR, r, c, tag, tx, ty)), rect)
                    y0, x0 = r * 2 * T + ty * T, c * 2 * T + tx * T
                    big[y0:y0 + T, x0:x0 + T] = t
    out[tag] = big
    Image.fromarray((np.clip(big, 0, 1) * 255).astype(np.uint8)).save(os.path.join(os.path.dirname(D[:-1]), '%s_%s_full.png' % (FLOOR, 'color' if tag == 'c' else 'depth')))
print('done', out['c'].shape)
