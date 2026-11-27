import json
# MCP execute_tool_script 본문: 촬영용 사본 맵(L_MapCapture_HotelNew)에서 층 절단 직교 촬영
# __ROW__ (0=위쪽 +X) 한 줄씩 실행. 칸마다 화면 타일 2x2 x (베이스컬러, 깊이)
FLOOR = '__FLOOR__'
CUT_Z = __CUTZ__          # 절단 높이(카메라 위치), 그 위는 근거리 클리핑으로 제거
DEPTH = 400               # 카메라 아래로 이 거리까지만 보임 (아래층 제외)
ROW = __ROW__
TILE = 6200
XC = [6200, 0, -6200]     # 행(위->아래) = +X -> -X
YC = [-7300, -1100, 5100] # 열(왼->오) = -Y -> +Y
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/map_cap/tiles/'
L = '/Game/Data/Items/Dev/L_MapCapture_HotelNew.L_MapCapture_HotelNew:PersistentLevel.'
C = {'refPath': L + 'SceneCapture2D_0.NewSceneCaptureComponent2D'}
MI = 'editor_toolset.toolsets.material_instance.MaterialInstanceTools.'
mi = {'refPath': '/Game/Data/Items/Dev/MI_IconCapture_RTView.MI_IconCapture_RTView'}


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def cap(name):
    xf = {'location': {'x': -100, 'y': 50000, 'z': 0}, 'rotation': {'pitch': 0, 'yaw': 0, 'roll': 0}, 'scale': {'x': 1, 'y': 1, 'z': 1}}
    ann = {'gridSpacing': 0, 'gridExtent': 0, 'gridHeight': 0, 'maxLabelDistance': 0, 'classFilter': None, 'maxLabels': 0}
    for i in range(2):
        r = T('EditorToolset.EditorAppToolset.CaptureViewport', {'captureTransform': xf, 'annotations': ann, 'bShowUI': False})
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + name + '.txt', 'content': r['image']['data']})


def run():
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 0})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'ShowAlpha', 'value': 0})
    for c in range(3):
        T('editor_toolset.toolsets.actor.ActorTools.set_actor_transform', {'actor': {'refPath': L + 'SceneCapture2D_0'}, 'xform': {'location': {'x': XC[ROW], 'y': YC[c], 'z': CUT_Z}, 'rotation': {'pitch': -90, 'yaw': 0, 'roll': 0}}})
        for src, gain, tag in (('SCS_BaseColor', 1.0, 'c'), ('SCS_SceneDepth', 0.002, 'd')):
            T('editor_toolset.toolsets.object.ObjectTools.set_properties', {'instance': C, 'values': json.dumps({'CaptureSource': src, 'bAutoCalculateOrthoPlanes': False, 'bOverride_CustomNearClippingPlane': True, 'customNearClippingPlane': 1, 'maxViewDistanceOverride': DEPTH, 'OrthoWidth': TILE + (0.01 if tag == 'd' else 0)})})
            T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Gain', 'value': gain})
            for ty in (0, 1):
                for tx in (0, 1):
                    T(MI + 'set_vector_parameter', {'instance': mi, 'name': 'UVScaleOffset', 'value': {'r': 0.52, 'g': 0.52, 'b': tx * 0.5 - 0.01, 'a': ty * 0.5 - 0.01}})
                    cap('%s_r%dc%d_%s_t%d%d' % (FLOOR, ROW, c, tag, tx, ty))
    T(MI + 'set_vector_parameter', {'instance': mi, 'name': 'UVScaleOffset', 'value': {'r': 1, 'g': 1, 'b': 0, 'a': 0}})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 1})
    cap('calib')
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 0})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Gain', 'value': 1.0})
    return {'row': ROW}
