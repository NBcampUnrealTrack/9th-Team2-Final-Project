# B안 1단계 (MCP ProgrammaticToolset.execute_tool_script 본문): Test_Hotel에서 50cm 간격 광선으로 벽 면 위치 수집
# 높이: 층 바닥 + 150cm (침대·책상·소파·카운터 위, 벽·기둥·키 큰 가구는 맞음 → 작은 조각은 2단계에서 거름)
# 광선 묶음(40개)마다 파일 저장: Saved/UIMock/map_cap/v3/trace_<층>_<축>_<I0>.json  {'rays': [{'ray': 고정 좌표, 'hits': [면 위치, ...]}]}
# JOBS를 바꿔 남은 묶음만 다시 돌릴 수 있음 (MCP 연결이 끊겨도 에디터 쪽 실행은 계속됨)
import json
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/v3/'
FLOOR_Z = {'B1': -569, '1F': 6, '2F': 582}
ZH = 150
RANGE = {'B1': (-3100, 3100, -9400, 2700), '1F': (-8900, 8900, -10300, 3500), '2F': (-8900, 8900, -10300, 3500)}
STEP = 50
CHUNK = 40
S = 'editor_toolset.toolsets.scene.SceneTools.'


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def fixed_list(fl, axis):
    x0, x1, y0, y1 = RANGE[fl]
    return list(range(int(y0) + 25, int(y1), STEP)) if axis == 'x' else list(range(int(x0) + 25, int(x1), STEP))


def job(fl, axis, i0):
    x0, x1, y0, y1 = RANGE[fl]
    z = FLOOR_Z[fl] + ZH
    a0, a1 = (x0, x1) if axis == 'x' else (y0, y1)
    rays = []
    for f in fixed_list(fl, axis)[i0:i0 + CHUNK]:
        hits = []
        t = a0
        while t < a1 and len(hits) < 200:
            p = (t, f, z) if axis == 'x' else (f, t, z)
            q = (a1, f, z) if axis == 'x' else (f, a1, z)
            d = tr(p, q)
            if d is None:
                break
            h = t + d
            hits.append(round(h, 1))
            t = h + 5
        rays.append({'ray': f, 'hits': hits})
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 'trace_%s_%s_%d.json' % (fl, axis, i0), 'content': json.dumps({'floor': fl, 'axis': axis, 'z': z, 'step': STEP, 'rays': rays})})
    return len(rays)


def run():
    if T(S + 'get_current_level', {}) != '/Game/Map/Test/Test_Hotel':
        return {'error': 'Test_Hotel을 열어 주세요'}
    jobs = []
    for fl in ('1F', '2F', 'B1'):
        for axis in ('x', 'y'):
            for i0 in range(0, len(fixed_list(fl, axis)), CHUNK):
                jobs.append((fl, axis, i0))
    done = []
    for j in jobs:
        done.append([j[0], j[1], j[2], job(*j)])
    return {'jobs': len(jobs), 'done': done}
