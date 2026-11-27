# Inst_Hotel_New 액터 바운드(json) -> 층 구성/높이/전체 크기 요약
import json, sys, collections
rows = json.load(open(sys.argv[1], encoding='utf-8'))
print('actors', len(rows))
# 바닥 후보: 넓고 얇은 메시 (두께 < 40, 면적 > 4m2)
floors = []
for n, m, mn, mx in rows:
    dx, dy, dz = mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]
    if dz < 40 and dx * dy > 40000 and ('loor' in m or 'Floor' in m or 'floor' in m):
        floors.append(round(mn[2] / 10) * 10)
c = collections.Counter(floors)
print('floor Z (top 30):', sorted(c.items())[:40])
allmn = [min(r[2][k] for r in rows) for k in range(3)]
allmx = [max(r[3][k] for r in rows) for k in range(3)]
print('all bounds', allmn, allmx)
# 메시 이름 분류 통계
kw = ['Wall', 'Door', 'Stair', 'EV', 'Elev', 'Floor', 'Window', 'Column', 'Pillar', 'Ceiling']
cnt = collections.Counter()
for n, m, mn, mx in rows:
    for k in kw:
        if k.lower() in (m + n).lower():
            cnt[k] += 1
print(cnt)
