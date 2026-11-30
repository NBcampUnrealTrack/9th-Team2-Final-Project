# 별관 검수 1단계 (MCP ProgrammaticToolset.execute_tool_script 본문): Test_HotelAnnex에서 본관 audit_trace_ue.py와 같은 방식
#   4m 간격 가로·세로 광선, 바닥 + 60 / +120에서 연속 충돌을 모아 합치고(10cm 안 = 같은 면), 맞은 곳마다 +260에서 벽인지 확인
# __FLOORS__ 를 층 목록(예: ['B1','1F','2F','3F','4F'])으로 바꿔 실행. 별관은 작아서 층당 약 4~5분
# 결과: Saved/UIMock/map_cap/annex/audit/audit_<층>_<축>.json  {'rays': [{'ray': 고정 좌표, 'hits': [[위치, 높은 곳도 막힘 0/1], ...]}]}
import json
FLOORS = __FLOORS__
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/annex/audit/'
FLOOR_Z = {'B1': -900, '1F': -450, '2F': 0, '3F': 450, '4F': 900}
ZLS = (60, 120)
ZH = 260
MERGE = 10
RANGE = (-3000, 3000, 4000, 7950)
STEP = 400
S = 'editor_toolset.toolsets.scene.SceneTools.'


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def one(fl, axis):
    x0, x1, y0, y1 = RANGE
    fz = FLOOR_Z[fl]
    zls, zh = [fz + z for z in ZLS], fz + ZH
    if axis == 'x':
        fixed = list(range(int(y0) + 175, int(y1), STEP)); a0, a1 = x0, x1
    else:
        fixed = list(range(int(x0) + 200, int(x1), STEP)); a0, a1 = y0, y1
    rays, n = [], 0
    for f in fixed:
        def P(t, z):
            return (t, f, z) if axis == 'x' else (f, t, z)
        pos = []
        for zl in zls:
            t, cnt = a0, 0
            while t < a1 and cnt <= 120:
                d = tr(P(t, zl), P(a1, zl)); n += 1
                if d is None:
                    break
                h = t + d
                pos.append(h); cnt += 1
                t = h + 5
        merged = []
        for h in sorted(pos):
            if not merged or h - merged[-1] > MERGE:
                merged.append(h)
        hits = []
        for h in merged[:241]:
            hi = tr(P(h - 30, zh), P(h + 30, zh)); n += 1
            hits.append([round(h, 1), 0 if hi is None else 1])
        rays.append({'ray': f, 'hits': hits})
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 'audit_%s_%s.json' % (fl, axis), 'content': json.dumps({'floor': fl, 'axis': axis, 'zl': zls, 'zh': zh, 'step': STEP, 'rays': rays})})
    return n


def run():
    if T(S + 'get_current_level', {}) != '/Game/Map/Test/Test_HotelAnnex':
        return {'error': 'Test_HotelAnnex를 열어 주세요'}
    done = []
    for fl in FLOORS:
        for axis in ('x', 'y'):
            done.append([fl, axis, one(fl, axis)])
    return {'done': done}
