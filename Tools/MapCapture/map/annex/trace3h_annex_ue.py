# 별관 재검사 (MCP ProgrammaticToolset.execute_tool_script 본문): 바닥 + 50 / 150 / 250cm 세 높이, 50cm 간격 가로·세로 광선으로 벽 면 수집
# 문 액터(ALCODoor·ALCODoubleDoor 등)의 바운드 안 충돌은 버림 (문 자리 = 지도에서 끊김). 2026-11-30 기준 Test_HotelAnnex 안에는 문 액터 없음
# REGIONS: (이름, 층, X0, X1, Y0, Y1). 결과: Saved/UIMock/map_cap/annex/trace3h/t3_<이름>.json
#   {'floor', 'region', 'heights': [50,150,250], 'x': {높이: [{'ray': Y, 'hits': [X...]}]}, 'y': {높이: [{'ray': X, 'hits': [Y...]}]}, 'doors': [...]}
import json
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/annex/trace3h/'
FLOOR_Z = {'B1': -900, '1F': -450, '2F': 0, '3F': 450, '4F': 900}
HEIGHTS = (50, 150, 250)
STEP = 50
REGIONS = __REGIONS__
S = 'editor_toolset.toolsets.scene.SceneTools.'
A = 'editor_toolset.toolsets.actor.ActorTools.'
DOOR_CLASSES = ['/Script/LastCheckOut.LCODoor']


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def tr(a, b):
    return T(S + 'trace_world', {'start': {'x': a[0], 'y': a[1], 'z': a[2]}, 'end': {'x': b[0], 'y': b[1], 'z': b[2]}})


def door_boxes():
    out = []
    for cls in DOOR_CLASSES:
        for a in T(S + 'find_actors', {'name': '', 'tag': '', 'collision_channels': [], 'actor_type': {'refPath': cls}}):
            b = T(A + 'get_actor_bounds', {'actor': a})
            out.append([b['min']['x'], b['min']['y'], b['min']['z'], b['max']['x'], b['max']['y'], b['max']['z']])
    return out


def in_door(p, doors):
    return any(d[0] - 5 <= p[0] <= d[3] + 5 and d[1] - 5 <= p[1] <= d[4] + 5 and d[2] <= p[2] <= d[5] for d in doors)


def scan(axis, f, a0, a1, z, doors):
    hits, t = [], a0
    while t < a1 and len(hits) < 200:
        p = (t, f, z) if axis == 'x' else (f, t, z)
        q = (a1, f, z) if axis == 'x' else (f, a1, z)
        d = tr(p, q)
        if d is None:
            break
        h = t + d
        hp = (h, f, z) if axis == 'x' else (f, h, z)
        if not in_door(hp, doors):
            hits.append(round(h, 1))
        t = h + 5
    return hits


def run():
    if T(S + 'get_current_level', {}) != '/Game/Map/Test/Test_HotelAnnex':
        return {'error': 'Test_HotelAnnex를 열어 주세요'}
    doors = door_boxes()
    done = []
    for name, fl, x0, x1, y0, y1 in REGIONS:
        res = {'floor': fl, 'region': [x0, x1, y0, y1], 'heights': list(HEIGHTS), 'step': STEP, 'doors': doors, 'x': {}, 'y': {}}
        for zh in HEIGHTS:
            z = FLOOR_Z[fl] + zh
            res['x'][str(zh)] = [{'ray': f, 'hits': scan('x', f, x0, x1, z, doors)} for f in range(y0 + 25, y1, STEP)]
            res['y'][str(zh)] = [{'ray': f, 'hits': scan('y', f, y0, y1, z, doors)} for f in range(x0 + 25, x1, STEP)]
        T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + 't3_%s.json' % name, 'content': json.dumps(res)})
        done.append(name)
    return {'done': done, 'doors': len(doors)}
