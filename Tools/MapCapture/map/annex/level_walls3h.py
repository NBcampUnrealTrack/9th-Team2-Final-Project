# 별관 재검사 2단계: trace3h/t3_<이름>.json (바닥 +50/150/250 광선) -> 레벨 벽 마스크 (게임 좌표, 2.5cm/px, 지도와 같은 격자)
# 판정 (지나갈 수 없으면 선, 지나갈 수 있으면 끊김)
#   벽  = +150 과 +250 모두 막힘
#   창  = +50 과 +250 막힘, +150 뚫림 (창턱 + 창 윗벽) -> 지나갈 수 없으니 벽으로 그림
#   문  = +50 과 +150 뚫림 (+250 문틀 위 벽은 있어도 됨) -> 끊김
#   낮은 물체 = +50 만 막힘 (가구·난간) -> 벽 아님
# 면 짝: 한 광선에서 들어간 면과 나온 면이 60cm 안이면 그 사이를 채움, 짝이 없으면 20cm 두께
# 사용: python level_walls3h.py <이름>  -> trace3h/w3_<이름>.npz (wall, h50, h150, h250, 범위)
import json, sys
import numpy as np
from scipy import ndimage as ndi

NAME = sys.argv[1]
d = json.load(open('trace3h/t3_%s.json' % NAME))
x0, x1, y0, y1 = d['region']
CM = 2.5
W, H = int((x1 - x0) / CM), int((y1 - y0) / CM)
st = d['step']


def mask_for(h):
    m = np.zeros((H, W), bool)
    for axis in ('x', 'y'):
        for ray in d[axis][str(h)]:
            f, hits = ray['ray'], ray['hits']
            i = 0
            spans = []
            while i < len(hits):
                a = hits[i]
                if i + 1 < len(hits) and hits[i + 1] - a <= 60:
                    spans.append((a, hits[i + 1])); i += 2
                else:
                    spans.append((a, a + 20)); i += 1
            for a, b in spans:
                if axis == 'x':
                    c0, c1 = int((a - x0) / CM), int((b - x0) / CM) + 1
                    r0, r1 = int((f - st / 2 - y0) / CM), int((f + st / 2 - y0) / CM)
                else:
                    r0, r1 = int((a - y0) / CM), int((b - y0) / CM) + 1
                    c0, c1 = int((f - st / 2 - x0) / CM), int((f + st / 2 - x0) / CM)
                m[max(r0, 0):max(r1, 0), max(c0, 0):max(c1, 0)] = True
    return m


h50, h150, h250 = (mask_for(h) for h in (50, 150, 250))
grow = lambda m: ndi.binary_dilation(m, iterations=4)          # 높이마다 면 위치가 조금 달라도 같은 벽 (10cm)
wall = (h150 & grow(h250)) | (h50 & grow(h250) & ~grow(h150))
wall = ndi.binary_closing(wall, structure=np.ones((3, 3)))
np.savez_compressed('trace3h/w3_%s.npz' % NAME, wall=wall, h50=h50, h150=h150, h250=h250, region=np.array([x0, x1, y0, y1]))
print(NAME, d['floor'], 'wall px', int(wall.sum()), 'h50', int(h50.sum()), 'h150', int(h150.sum()), 'h250', int(h250.sum()))
