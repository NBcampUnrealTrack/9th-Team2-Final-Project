# 카드키 메시 OBJ 생성: 8.56 x 5.4 x 0.076 cm, 둥근 모서리, 윗면에 얇은 금색 테두리(돌출)
import math

W, H, T = 8.56, 5.40, 0.076     # 카드 크기 (cm)
R = 0.32                        # 모서리 반경
INSET = 0.28                    # 테두리 안쪽 들여쓰기
TW = 0.07                       # 테두리 폭
TH = 0.012                      # 테두리 높이 (윗면 위로)
SEG = 10                        # 모서리 분할


def rrect(w, h, r, seg):
    pts = []
    cs = [(w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)]
    for cx, cy, a0 in cs:
        for i in range(seg + 1):
            a = math.radians(a0 + 90 * i / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts  # 반시계


verts, faces = [], {'Body': [], 'Trim': []}


def add(p):
    verts.append(p)
    return len(verts)


def prism(outline, z0, z1, mat):
    # 볼록 외곽선을 위아래 뚜껑 + 옆면으로 (팬 삼각형)
    n = len(outline)
    b = [add((x, y, z0)) for x, y in outline]
    t = [add((x, y, z1)) for x, y in outline]
    cb = add((0, 0, z0)); ct = add((0, 0, z1))
    for i in range(n):
        j = (i + 1) % n
        faces[mat].append((ct, t[i], t[j]))
        faces[mat].append((cb, b[j], b[i]))
        faces[mat].append((b[i], b[j], t[j], t[i]))


def ring(outer, inner, z0, z1, mat):
    n = len(outer)
    ob = [add((x, y, z0)) for x, y in outer]; ot = [add((x, y, z1)) for x, y in outer]
    ib = [add((x, y, z0)) for x, y in inner]; it = [add((x, y, z1)) for x, y in inner]
    for i in range(n):
        j = (i + 1) % n
        faces[mat].append((ot[i], ot[j], it[j], it[i]))      # 윗면
        faces[mat].append((ob[i], ob[j], ot[j], ot[i]))      # 바깥 옆면
        faces[mat].append((ib[j], ib[i], it[i], it[j]))      # 안쪽 옆면


prism(rrect(W, H, R, SEG), -T / 2, T / 2, 'Body')
ro = max(R - INSET, 0.05)
outer = rrect(W - 2 * INSET, H - 2 * INSET, ro, SEG)
inner = rrect(W - 2 * (INSET + TW), H - 2 * (INSET + TW), max(ro - TW, 0.02), SEG)
ring(outer, inner, T / 2 - 0.002, T / 2 + TH, 'Trim')

def normal(fc):
    a, b, c = (verts[i - 1] for i in fc[:3])
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    l = math.sqrt(sum(x * x for x in n)) or 1
    return [x / l for x in n]


with open('SM_KeyCard.obj', 'w') as f:
    f.write('# keycard\n')
    for x, y, z in verts:
        # 임포터가 (x, -y, z)로 받아들이므로(거울 변환) 미리 y를 뒤집고, 면 순서도 뒤집어 앞면 유지
        f.write('v %.5f %.5f %.5f\n' % (x, -y, z))
    # UV: 앞면(법선 +Z)만 카드 전체에 평면 투영, 나머지 면은 마스크가 0인 구석 한 점
    f.write('vt 0.001 0.001\n')
    ti = 1
    ni = 0
    for m, fl in faces.items():
        f.write('g %s\nusemtl %s\n' % (m, m))
        for fc in fl:
            n = normal(fc)
            f.write('vn %.5f %.5f %.5f\n' % (n[0], -n[1], n[2]))
            ni += 1
            ids = []
            for i in reversed(fc):
                if n[2] > 0.5:
                    x, y, _ = verts[i - 1]
                    f.write('vt %.5f %.5f\n' % ((x + W / 2) / W, (H / 2 - y) / H))
                    ti += 1
                    ids.append('%d/%d/%d' % (i, ti, ni))
                else:
                    ids.append('%d/1/%d' % (i, ni))
            f.write('f ' + ' '.join(ids) + '\n')
print(len(verts), {k: len(v) for k, v in faces.items()})
