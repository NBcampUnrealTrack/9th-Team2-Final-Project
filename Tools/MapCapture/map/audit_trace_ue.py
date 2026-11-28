# 검수 1단계 (MCP ProgrammaticToolset.execute_tool_script로 실행): Test_Hotel에서 격자 광선을 쏴 벽 위치를 모음
# __FLOOR__, __AXIS__('x' = X 방향 광선 / 'y' = Y 방향 광선), __I0__/__I1__(광선 번호 범위, 12개씩 권장)를 바꿔 묶음마다 실행 (묶음당 약 5~6분: 낮은 광선 2개 높이)
# 결과: Saved/UIMock/map_cap/v3/audit_<층>_<축>_<I0>.json  [{ 'ray': 고정 좌표, 'hits': [[위치, 높은 곳도 막힘 0/1], ...] }]
# 낮은 광선은 +60·+120 두 높이로 쏴서 합침: +120만 쏘면 낮은 난간(60~150cm)을 뚫고 지나가 '벽 없음'으로 잘못 봄 (2026-11-28 중정 남쪽 변)
# +60에서만 맞은 곳은 높은 곳 확인(+260)에서 0 → audit_compare.py에서 '낮은 물체'로 셈 (지도 선이 그 자리에 있으면 '남은 벽' 후보에서 빠짐)
import json
FLOOR = '__FLOOR__'
AXIS = '__AXIS__'
I0, I1 = __I0__, __I1__
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/v3/'
FLOOR_Z = {'B1': -569, '1F': 6, '2F': 582}
ZLS = (60, 120)                       # 바닥 위 높이: 낮은 광선들 (낮은 난간·가구 포함)
ZH = 260                              # 확인 광선(벽만)
MERGE = 10                            # 두 높이에서 이만큼(cm) 안에 맞은 건 같은 면으로 봄
RANGE = {'B1': (-3100, 3100, -9400, 2700), '1F': (-8900, 8900, -10300, 3500), '2F': (-8900, 8900, -10300, 3500)}
STEP = 400
S = 'editor_toolset.toolsets.scene.SceneTools.'


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def run():
    x0, x1, y0, y1 = RANGE[FLOOR]
    fz = FLOOR_Z[FLOOR]
    zls, zh = [fz + z for z in ZLS], fz + ZH
    rays = []
    if AXIS == 'x':
        fixed = list(range(int(y0) + 200, int(y1), STEP)); a0, a1 = x0, x1
    else:
        fixed = list(range(int(x0) + 200, int(x1), STEP)); a0, a1 = y0, y1
    n = 0
    for f in fixed[I0:I1]:
        def P(t, z):
            return (t, f, z) if AXIS == 'x' else (f, t, z)
        pos = []
        for zl in zls:                # 높이마다 광선 끝까지 따라가며 맞은 면 모음
            t = a0
            cnt = 0
            while t < a1 and cnt <= 120:
                d = tr(P(t, zl), P(a1, zl)); n += 1
                if d is None:
                    break
                h = t + d
                pos.append(h); cnt += 1
                t = h + 5
        merged = []
        for h in sorted(pos):         # 두 높이에서 같은 면을 맞은 건 하나로
            if not merged or h - merged[-1] > MERGE:
                merged.append(h)
        hits = []
        for h in merged[:241]:
            hi = tr(P(h - 30, zh), P(h + 30, zh)); n += 1
            hits.append([round(h, 1), 0 if hi is None else 1])
        rays.append({'ray': f, 'hits': hits})
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 'audit_%s_%s_%d.json' % (FLOOR, AXIS, I0), 'content': json.dumps({'floor': FLOOR, 'axis': AXIS, 'zl': zls, 'zh': zh, 'rays': rays})})
    return {'floor': FLOOR, 'axis': AXIS, 'rays': len(rays), 'traces': n}
