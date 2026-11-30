# 별관 1단계 (MCP ProgrammaticToolset.execute_tool_script 본문): Test_HotelAnnex에서 50cm 간격 광선으로 벽 면 위치 수집
# 본관 trace_walls_ue.py와 같은 방식. 층 바닥 + 150cm, 층마다 X·Y 두 방향
# __FLOOR__ 를 층 이름으로 바꿔 층마다 한 번씩 실행 (층당 약 8~9분, 에디터 멈춤)
# 광선 묶음(40개)마다 파일: Saved/UIMock/map_cap/annex/trace/trace_<층>_<축>_<I0>.json  {'rays': [{'ray': 고정 좌표, 'hits': [면 위치, ...]}]}
import json
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/annex/trace/'
FLOOR = '__FLOOR__'
FLOOR_Z = {'B1': -900, '1F': -450, '2F': 0, '3F': 450, '4F': 900}   # 계단 경사로 끝 높이 (Inst_Hotel_Annex)
ZH = 150
RANGE = (-3000, 3000, 4000, 7950)    # X0, X1, Y0, Y1
STEP = 50
CHUNK = 40
S = 'editor_toolset.toolsets.scene.SceneTools.'


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def fixed_list(axis):
    x0, x1, y0, y1 = RANGE
    return list(range(int(y0) + 25, int(y1), STEP)) if axis == 'x' else list(range(int(x0) + 25, int(x1), STEP))


def job(axis, i0):
    x0, x1, y0, y1 = RANGE
    z = FLOOR_Z[FLOOR] + ZH
    a0, a1 = (x0, x1) if axis == 'x' else (y0, y1)
    rays = []
    for f in fixed_list(axis)[i0:i0 + CHUNK]:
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
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 'trace_%s_%s_%d.json' % (FLOOR, axis, i0), 'content': json.dumps({'floor': FLOOR, 'axis': axis, 'z': z, 'step': STEP, 'rays': rays})})
    return len(rays)


def run():
    if T(S + 'get_current_level', {}) != '/Game/Map/Test/Test_HotelAnnex':
        return {'error': 'Test_HotelAnnex를 열어 주세요'}
    done = []
    for axis in ('x', 'y'):
        for i0 in range(0, len(fixed_list(axis)), CHUNK):
            done.append([axis, i0, job(axis, i0)])
    return {'floor': FLOOR, 'done': done}
