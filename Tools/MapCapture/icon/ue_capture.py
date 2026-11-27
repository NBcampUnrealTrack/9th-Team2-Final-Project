import json
# MCP ProgrammaticToolset.execute_tool_script 본문. JOBS만 바꿔서 사용.
# JOBS: (이름, 메시 경로, 기본 회전(pitch,yaw,roll), 화면 내 회전각(피벗 roll, +45 = 수평 머리왼쪽 -> 머리 왼쪽 위), UV렌즈 발광 여부)
# 3차 최종값:
#  Flashlight SM_Flashlight(SurvivalHorror) (0,0,-90) 45 / UVLight DynamicFlashlight (0,-120,0) 45 True
#  Key_ManagementOffice SM_Keys (0,150,0) -45 / Key_RecordsRoom SM_Key03 (90,0,0) 45 / Key_Annex407 Wardrobe_Key (0,180,0) 45
#  Key_CleaningStorage SM_Key02 (90,0,0) 45 / RoomKey SM_Key01 (0,90,0) -45 / KeyCard_Main205 SM_KeyCard (90,0,0) 78
JOBS = __JOBS__
PAD = 1.12
OUT = 'C:/GitHub/9th-Team2-Final-Project/Saved/UIMock/icon_cap/'
L = '/Game/Data/Items/Dev/L_IconCapture.L_IconCapture:PersistentLevel.'
A = 'editor_toolset.toolsets.actor.ActorTools.'
O = 'editor_toolset.toolsets.object.ObjectTools.'
MI = 'editor_toolset.toolsets.material_instance.MaterialInstanceTools.'
mi = {'refPath': '/Game/Data/Items/Dev/MI_IconCapture_RTView.MI_IconCapture_RTView'}
subj = {'refPath': L + 'StaticMeshActor_3'}
disc = {'refPath': L + 'StaticMeshActor_0'}  # UV 렌즈 발광 원판 (피사체에 붙어 있음)
discc = {'refPath': L + 'StaticMeshActor_0.StaticMeshComponent0'}
piv = {'refPath': L + 'TargetPoint_0'}
capc = {'refPath': L + 'SceneCapture2D_0.NewSceneCaptureComponent2D'}


def T(n, a):
    return execute_tool(n, json.dumps(a))['returnValue']


def rot(r):
    return {'pitch': r[0], 'yaw': r[1], 'roll': r[2]}


def cap(name):
    xf = {'location': {'x': -100, 'y': 50000, 'z': 0}, 'rotation': rot((0, 0, 0)), 'scale': {'x': 1, 'y': 1, 'z': 1}}
    ann = {'gridSpacing': 0, 'gridExtent': 0, 'gridHeight': 0, 'maxLabelDistance': 0, 'classFilter': None, 'maxLabels': 0}
    for i in range(2):  # 첫 프레임은 TSR 잔상 정리용
        r = T('EditorToolset.EditorAppToolset.CaptureViewport', {'captureTransform': xf, 'annotations': ann, 'bShowUI': False})
    T('editor_toolset.toolsets.asset.AssetTools.write_file', {'file_path': OUT + name + '.txt', 'content': r['image']['data']})


def place(MESH, BASE, ANG, GLOW=False):
    T(O + 'set_properties', {'instance': discc, 'values': json.dumps({'bVisible': GLOW})})
    T(O + 'set_properties', {'instance': {'refPath': L + 'StaticMeshActor_3.StaticMeshComponent0'}, 'values': json.dumps({'StaticMesh': {'refPath': MESH}})})
    T(A + 'set_actor_transform', {'actor': piv, 'xform': {'location': {'x': 0, 'y': 0, 'z': 0}, 'rotation': rot((0, 0, ANG)), 'scale': {'x': 1, 'y': 1, 'z': 1}}})
    T(A + 'set_actor_transform', {'actor': subj, 'xform': {'location': {'x': 0, 'y': 0, 'z': 0}, 'rotation': rot(BASE), 'scale': {'x': 1, 'y': 1, 'z': 1}}, 'worldspace': False})
    T(A + 'set_actor_transform', {'actor': disc, 'xform': {'location': {'x': 11.45, 'y': 0, 'z': -1.58}, 'rotation': rot((90, 0, 0)), 'scale': {'x': 0.054, 'y': 0.054, 'z': 0.002}}, 'worldspace': False})
    b = T(A + 'get_actor_bounds', {'actor': subj})
    cy = (b['min']['y'] + b['max']['y']) / 2
    cz = (b['min']['z'] + b['max']['z']) / 2
    w = max(b['max']['y'] - b['min']['y'], b['max']['z'] - b['min']['z']) * PAD
    T(A + 'set_actor_transform', {'actor': {'refPath': L + 'SceneCapture2D_0'}, 'xform': {'location': {'x': b['min']['x'] - 100, 'y': cy, 'z': cz}, 'rotation': rot((0, 0, 0))}})
    T(O + 'set_properties', {'instance': capc, 'values': json.dumps({'OrthoWidth': w})})  # 속성 변경 = 재캡처


def run():
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 0})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Gain', 'value': 1.4})
    for NAME, MESH, BASE, ANG, GLOW in JOBS:
        place(MESH, BASE, ANG, GLOW)
        for ty in (0, 1):
            for tx in (0, 1):
                T(MI + 'set_vector_parameter', {'instance': mi, 'name': 'UVScaleOffset', 'value': {'r': 0.52, 'g': 0.52, 'b': tx * 0.5 - 0.01, 'a': ty * 0.5 - 0.01}})
                for mode in (0, 1):
                    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'ShowAlpha', 'value': mode})
                    cap('%s_t%d%d_%s' % (NAME, tx, ty, 'a' if mode else 'c'))
    T(O + 'set_properties', {'instance': discc, 'values': json.dumps({'bVisible': False})})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'ShowAlpha', 'value': 0})
    T(MI + 'set_vector_parameter', {'instance': mi, 'name': 'UVScaleOffset', 'value': {'r': 1, 'g': 1, 'b': 0, 'a': 0}})
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 1})
    cap('calib')
    T(MI + 'set_scalar_parameter', {'instance': mi, 'name': 'Calib', 'value': 0})
    return {'done': [j[0] for j in JOBS]}
