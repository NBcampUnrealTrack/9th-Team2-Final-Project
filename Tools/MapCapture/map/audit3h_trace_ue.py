# 본관 재검수 1단계 (MCP ProgrammaticToolset.execute_tool_script 본문): audit_trace_ue.py의 세 높이·문 제외판
# Test_Hotel에서 4m 간격 가로·세로 광선을 바닥 + 50 / 150 / 250cm로 쏴 맞은 면을 모음 (각 높이 끝까지 따라감)
# 문 액터(ALCODoor 계열: 금속문·정문·양닫이 등) 바운드 안 충돌은 버림 -> 문 자리 = 끊김
# 면 판정 (같은 면 = 15cm 안): 벽 = +150·+250 둘 다 / 창 = +50·+250, +150 없음 / 낮은 물체 = +50만 / 문틀 위 = +250만(버림)
# 결과: Saved/UIMock/map_cap/v3/audit3h/audit_<층>_<축>_<I0>.json  (audit_compare.py와 같은 형식: hits = [[위치, 벽 1 / 낮은 물체 0]])
#   + 'raw': 높이별 원래 면 위치
# JOBS: [(층, 축, I0, I1)], 광선 번호 범위마다 파일 하나
import json
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/v3/audit3h/'
FLOOR_Z = {'B1': -569, '1F': 6, '2F': 582}
HEIGHTS = (50, 150, 250)
SAME = 15
RANGE = {'B1': (-3100, 3100, -9400, 2700), '1F': (-8900, 8900, -10300, 3500), '2F': (-8900, 8900, -10300, 3500)}
STEP = 400
JOBS = __JOBS__
S = 'editor_toolset.toolsets.scene.SceneTools.'
A = 'editor_toolset.toolsets.actor.ActorTools.'


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def door_boxes():
    out = []
    for a in T(S + 'find_actors', {'name': '', 'tag': '', 'collision_channels': [], 'actor_type': {'refPath': '/Script/LastCheckOut.LCODoor'}}):
        try:
            b = T(A + 'get_actor_bounds', {'actor': a})
            out.append([b['min']['x'], b['min']['y'], b['min']['z'], b['max']['x'], b['max']['y'], b['max']['z']])
        except Exception:
            pass
    return out


def in_door(p, doors):
    return any(d[0] - 5 <= p[0] <= d[3] + 5 and d[1] - 5 <= p[1] <= d[4] + 5 and d[2] - 5 <= p[2] <= d[5] + 5 for d in doors)


def faces(axis, f, a0, a1, z, doors):
    out, t, cnt = [], a0, 0
    while t < a1 and cnt <= 150:
        P = (lambda u: (u, f, z)) if axis == 'x' else (lambda u: (f, u, z))
        d = tr(P(t), P(a1))
        if d is None:
            break
        h = t + d
        if not in_door(P(h), doors):
            out.append(round(h, 1))
        cnt += 1
        t = h + 5
    return out


def near(v, lst):
    return any(abs(v - u) <= SAME for u in lst)


def run():
    if T(S + 'get_current_level', {}) != '/Game/Map/Test/Test_Hotel':
        return {'error': 'Test_Hotel을 열어 주세요'}
    doors = door_boxes()
    done = []
    for fl, axis, i0, i1 in JOBS:
        x0, x1, y0, y1 = RANGE[fl]
        if axis == 'x':
            fixed = list(range(int(y0) + 200, int(y1), STEP)); a0, a1 = x0, x1
        else:
            fixed = list(range(int(x0) + 200, int(x1), STEP)); a0, a1 = y0, y1
        rays = []
        for f in fixed[i0:i1]:
            raw = {str(h): faces(axis, f, a0, a1, FLOOR_Z[fl] + h, doors) for h in HEIGHTS}
            r50, r150, r250 = raw['50'], raw['150'], raw['250']
            allp = sorted(set(r50 + r150 + r250))
            merged = []
            for p in allp:
                if not merged or p - merged[-1] > SAME:
                    merged.append(p)
            hits = []
            for p in merged:
                a, b, c = near(p, r50), near(p, r150), near(p, r250)
                if b and c:
                    hits.append([p, 1])          # 벽
                elif a and c and not b:
                    hits.append([p, 1])          # 창 (지나갈 수 없음)
                elif a and not b and not c:
                    hits.append([p, 0])          # 낮은 물체
                elif b and not c:
                    hits.append([p, 0])          # 150까지만 (칸막이·가구 위쪽 등) -> 낮은 물체로
                # +250만 = 문틀 위 벽: 버림 (문 자리 = 끊김)
            rays.append({'ray': f, 'hits': hits, 'raw': raw})
        T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 'audit_%s_%s_%d.json' % (fl, axis, i0), 'content': json.dumps({'floor': fl, 'axis': axis, 'heights': list(HEIGHTS), 'doors': len(doors), 'rays': rays})})
        done.append([fl, axis, i0, len(rays)])
    return {'done': done, 'doors': len(doors)}
