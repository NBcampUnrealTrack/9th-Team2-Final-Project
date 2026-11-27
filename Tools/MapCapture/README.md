# 아이콘·수첩 지도 촬영 도구

언리얼 에디터 MCP(unreal-mcp)와 로컬 Python으로 아이템 아이콘과 수첩 지도(청사진)를 만드는 도구입니다.

- 결과물과 중간 파일은 `Saved/UIMock/` 아래에 생깁니다(git 제외).
- 스크립트는 이 폴더(`Tools/MapCapture/`)에 있습니다.

## 준비
- 로컬 Python 3 + `pillow numpy scipy`
  - 예: `python -m venv .venv && .venv/Scripts/pip install pillow numpy scipy`
- 에디터에서 MCP가 연결돼 있어야 합니다(Claude Code `/mcp`).
- `ue_*.py`는 MCP `ProgrammaticToolset.execute_tool_script`에 **본문 그대로** 넘기는 스크립트입니다. 에디터 Python 콘솔용이 아닙니다.

## 공통 원리: 화면 평면 우회 촬영
MCP에는 렌더 타깃을 PNG로 내보내는 도구가 없습니다. 그래서 아래 방식으로 우회합니다.

1. SceneCapture2D(직교)가 `RT_IconCapture`(1024, RGBA16f)에 그립니다.
2. 멀리 둔 평면(`MI_IconCapture_RTView`)에 RT를 띄우고 **뷰포트 캡처**(1606×703 PNG, base64)를 합니다.
3. `AssetTools.write_file`로 base64를 `.txt`로 저장한 뒤 로컬에서 디코딩합니다.

세부 사항
- **해상도**: 화면 타일 2×2를 씁니다(`UVScaleOffset` = 0.52, 양옆 0.01 겹침). RT 1024를 약 1280px로 복원합니다.
- **화면 평면 영역**은 고정입니다(뷰포트 1606×703 기준 `(481, 30, 1125, 673)`).
  - 평면에 비친 RT는 반시계로 90° 돌아가 있어 시계 방향으로 되돌립니다.
- **재캡처**: 캡처 컴포넌트 속성(예: `OrthoWidth`)을 바꾸면 다시 찍힙니다. 액터 이동만으로는 갱신되지 않습니다.
- **TSR 잔상**: 첫 프레임을 버리고 두 번째 캡처를 씁니다.
- **밝기 보정(Calib)**: 평면에 U 그라데이션을 띄워 톤매핑 곡선(LUT)을 재고, 알파 패스를 선형으로 되돌립니다.

## 아이콘 (`icon/`)
- 촬영 맵 `/Game/Data/Items/Dev/L_IconCapture`
  - 키 라이트와 림 라이트(방향광 2개, 키 라이트 ForwardShadingPriority 1), 큐브맵 스카이라이트
  - PPV: 수동 노출, 블룸·비네트·로컬 노출 끔
- 피사체 `StaticMeshActor_3`은 피벗 `TargetPoint_0`에 붙어 있습니다(Movable).
  - 메시 회전 = 기본 회전, 피벗 roll = 화면 안 회전(+45 = 머리 왼쪽 위 대각선)
- `ue_capture.py`: `__JOBS__`에 `(이름, 메시, (pitch, yaw, roll), 화면각, UV렌즈 발광 여부)`를 넣어 실행합니다. 3차 최종값은 파일 위 주석에 있습니다.
  - UV 손전등 렌즈 발광은 촬영 전용 원판 `StaticMeshActor_0`(`MI_IconCapture_UVLens`, Additive)입니다.
- `compose.py <이름> <출력.png> [mirror] [clipwire] [margin=0.02]`
  - 타일 합성, 알파 분리(SceneColorHDR A = 1 - 불투명도)
  - 1024×1024에 여백 8%로 배치, 인벤토리 슬롯 위 합성본(`_onslot.png`)
- 카드키 메시와 엠블럼: `make_keycard_obj.py` → `SM_KeyCard.obj`, `make_keycard_emblem.py` → `T_KeyCard_EmblemMask.png`
- 아이콘 규칙
  - 손잡이·머리는 왼쪽 위, 끝은 오른쪽 아래, 45°. 카드키는 수평에서 12°.
  - 조명은 메시를 돌려 맞추고, 좌우 반전은 꼭 필요할 때만 합니다.
- 같은 이름 `T_Icon_*` 교체 절차
  1. 임시 이름으로 임포트
  2. DT를 임시 에셋에 연결하고 저장
  3. 기존 에셋 삭제(참조 0 확인)
  4. 임시 에셋을 원래 이름으로 이동

## 수첩 지도 (`map/`)
작업 폴더는 `Saved/UIMock/map_cap/`입니다. 스크립트는 상대 경로로 이 폴더의 파일을 읽고 씁니다.

1. **촬영 맵**: `/Game/Data/Items/Dev/L_MapCapture_HotelNew` = `Inst_Hotel_New`의 복제본입니다. 원본 맵은 읽기만 합니다.
   - 사본의 전역 PPV·안개·SkyAtmosphere는 지웠습니다.
   - SceneCapture2D_0(직교), 화면 평면, PPV(우선순위 1000)를 두었습니다.
   - 원본이 바뀌면 다시 복제하고 위 장비를 다시 놓습니다.
2. **절단 촬영** `ue_floorcap.py`(`__FLOOR__`, `__CUTZ__`, `__ROW__` 치환, 줄마다 한 번씩 실행)
   - 카메라를 층 바닥 + 180cm에 두고 아래를 봅니다(B1 -420, 1F 180, 2F 765).
   - 위층은 `bAutoCalculateOrthoPlanes=false`, `customNearClippingPlane=1`로 잘라냅니다.
   - 아래층은 `maxViewDistanceOverride=400`으로 제외합니다.
   - 3×3 카메라 칸(칸당 62m) × 2×2 화면 타일 × (베이스 컬러, 깊이)입니다.
3. `stitch_floor.py <층>` → `<층>_color_full.png`, `<층>_depth_full.png`(3840², 약 4.84cm/px, 위 = +X, 오른쪽 = +Y)
4. `extract_plan.py <층>` → 선 마스크, 중정 빗금 마스크, 선 범위
   - 깊이 분류: 바닥 약 146, 빈 곳 219 이상(400cm 너머), 130 미만은 절단면을 지나는 물체
   - 벽은 속이 빈 상자라 양쪽 면이 가는 선 2줄로 보입니다. 가구 덩어리는 열림 연산으로 제거합니다.
   - 벽 끊김: 1m 미만은 무조건 잇고, 2m 이하는 출입구(끊긴 자리와 양쪽이 바닥)가 아니면 잇습니다.
   - 잡음: 4m 미만 조각, 6m 미만이면서 1.5m 이상 떨어진 외톨이 선을 지웁니다.
   - 정문 쪽(Y > 140)은 건물만 남기고 **정문 앞 광장(Outside_Fake_Floor, |X| ≤ 6061, Y 616 ~ 3857)만 뺍니다**(v2, 2026-11-27). 남기는 곳(여유 0.6m):
     - 가로 통로(Main_Corridor02, 전체 폭, Y ≤ 691), 양쪽 날개(Main_Hotel_4L, |X| 6615 ~ 8333, Y ≤ 3405)
     - 가운데 현관·양옆 계단실(|X| ≤ 3489, Y ≤ 1354), B1만 지하 연회장(|X| ≤ 2100, Y ≤ 2677)
   - 가로 통로 가장자리는 열주(기둥 약 3.5m 간격)라 촬영 높이에선 벽 대신 바닥 사이 틈으로만 보입니다. 띠 안(Y 60 ~ 150, 560 ~ 650)의 가로로 긴 틈을 기둥 사이(약 1.8m)까지 메워 위·아래 경계선으로 그립니다.
   - 1층은 현관 벽을 그려 닫습니다(정문 개구부 |X| < 580).
5. `build_plans.py` → 세 층 공통 범위(`common_bounds.json`)로 자르고, 층별 `_plan.json`을 만듭니다.
   - 계단: `SM_Main_Stairs_R_03` 바운드
   - 엘리베이터: 그 층에 승강장이 있는 `BP_Elevator*` 칸
   - 메시 바운드 데이터는 `hotel_new_actors.json`(액터 이름, 메시, 최소·최대 바운드)입니다.
     - 레벨이 바뀌면 MCP로 다시 뽑습니다. 액터가 많으면 높이 구간별로 나눠 읽습니다(한 번에 읽으면 15분 이상).
6. `render_blueprint.py <층>_plan.json <출력.png> [deco] [transparent]`
   - **게임 텍스처는 `transparent`로 렌더합니다**(종이·모눈 없이 선·기호·빗금만 투명 배경). 모눈은 위젯 종이(`Img_BlueprintGrid`, `make_grid_tile.py` → `T_NB_BlueprintGrid`, 52.6px 반복 = 20m)가 한 번만 깔고, 지도(`SizeBox_Map`)와 종이를 같은 -1.2°로 기울입니다.
   - 모눈(4m/20m), 남색 선, 미세한 흔들림, 잉크 농도 얼룩, 벽 최소 7px, 중정 빗금
   - 이미지 방향은 오른쪽 = +X, 아래 = +Y(`orient: swap`)입니다.
   - 수첩 크기 사본 `_ingame.png`(MaxMapSize 500×340)도 함께 만듭니다.
7. `make_stamp.py` → `T_NB_Stamp_Copy1993.png`, `mock_map_page.py <지도 png> <출력> <층> [탭 목록] [ANNEX]` → 지도 페이지 합성 미리보기 (작업 폴더 `Saved/UIMock/map_cap/`)
   - 디자이너에서는 지도 페이지가 숨겨져 있어 직접 찍을 수 없습니다.
8. `analyze_levels.py`: `hotel_new_actors.json`으로 층 높이와 바운드를 요약합니다.

### 다시 찍을 때
- 지하 중앙 복도 벽(X ±200, Y -5745 ~ -2938)이 지금 지도에 빠져 있음 — 다음 지하 촬영 때 포함

### DA 좌표 (현재 적용값)
- 본관 3개 층 공통 XY는 `WorldMin (-9308, -10509)`, `WorldMax (9308, 3701)`입니다(v2, 텍스처 2122×1620). 선 범위(X -9009 ~ 9009, Y -10211 ~ 3410)에 여백 34px ÷ 11.4px/m = 2.98m를 더한 값입니다.
- 검증: `verify_map.py` → `Saved/UIMock/map_verify_<층>.png`, `map_verify.json` (DA 공식으로 찍은 위치와 그려진 계단·엘리베이터 기호의 어긋남, 층 판정)
- Z 판정 범위: B1 -800 ~ -250, 1F -250 ~ 350, 2F 350 ~ 1300
- `bSwapAxes = true`, `MarkerYawOffset = 90`
- **전제: `Inst_Hotel_New`가 게임 맵에 원점·무회전·크기 1로 배치됩니다.**
  - 위치만 다르면 XY·Z에 위치를 더합니다.
  - 90° 단위로 돌아가 있으면 아래 표대로 바꾸고, 바운드는 회전한 네 모서리의 min/max로 다시 구합니다.

  | 레벨 yaw | bSwapAxes | bFlipU | bFlipV | MarkerYawOffset |
  |---|---|---|---|---|
  | 0 | true | false | false | 90 |
  | 90 | false | false | false | 0 |
  | 180 | true | true | true | -90 |
  | -90 | false | true | true | 180 |

  - 그 밖의 각도나 크기면 다시 찍어야 합니다.

### 위젯 구성 (WBP_Notebook 지도 페이지)
- `Ov_Blueprint` 안의 겹침 순서
  1. `Img_Blueprint`(종이)
  2. `Img_BlueprintGrid`(모눈 반복)
  3. `SizeBox_Map` > `Ov_MapContent` > (`Img_Map`, `Canvas_MapMarker` > `Img_PlayerMarker`)
  4. 테이프 2장
  5. `Txt_MapPlanTitle`(왼쪽 위)
  6. `Img_MapStamp`(오른쪽 아래, 8°)
- 종이·모눈·지도(SizeBox)는 모두 -1.2°입니다.
- 종이 높이는 지도에 맞춰 자동이고, 지도 여백은 위 56, 좌우 24, 아래 52(도장 자리)입니다. `MaxMapSize`는 490×340입니다.
- 마커(`T_NB_MapMarker`, 18px, 위쪽을 가리키는 화살표)
  - 위치 = UV × `Canvas_MapMarker` 로컬 크기, 각도 = Yaw + `MarkerYawOffset`
  - 캔버스가 회전된 SizeBox 안에 있어서 지도와 같이 기울고, 위치 계산은 그대로 맞습니다.

## 별관 촬영 시 할 일 (별관 완성 후)
1. **레벨 인스턴스 확인**
   - 별관으로 쓸 레벨 인스턴스 이름을 확인합니다(지금 후보 `Inst_Hotel_Annex`).
   - 게임 맵에서 어떤 위치·회전으로 놓였는지 확인합니다(`AssetTools.get_referencers`로 배치된 맵 찾기).
2. **범위·층 높이 분석**
   - 레벨을 열어 액터 바운드를 높이 구간별로 읽습니다(`hotel_new_actors.json`과 같은 형식으로 저장).
   - `analyze_levels.py`로 층 바닥 높이와 전체 범위를 구합니다. 엘리베이터 승강장 높이가 가장 확실합니다.
3. **촬영 사본·촬영**
   - 별관 레벨을 `/Game/Data/Items/Dev/L_MapCapture_Annex`로 복제하고, 캡처 장비를 놓습니다(본관 사본과 같은 구성).
   - `ue_floorcap.py`의 칸 중심(`XC`, `YC`), 칸 크기(`TILE`), 절단 높이(층 바닥 + 180)를 별관 범위에 맞춥니다.
   - `stitch_floor.py`, `extract_plan.py`의 `X_TOP`, `Y_LEFT`, `SPAN` 값도 함께 바꿉니다.
   - `extract_plan.py`의 현관·정원 규칙(`ENTRANCE`, `Y_CLIP`, `GARDENS`)은 본관 전용이라 별관에 맞게 바꾸거나 끕니다.
4. **렌더·임포트**
   - `build_plans.py` → `render_blueprint.py ... transparent`
   - `/Game/UI/Maps/T_Map_Annex_*`로 임포트합니다. 옛 `T_MiniMap_Annex_*`는 참조를 확인한 뒤 정리합니다.
5. **DA 별관 좌표 갱신**
   - `WorldMin/Max`는 `common_bounds.json` ± 여백 2.98m(+ 배치 위치)입니다.
   - 층별 Z 범위, `bSwapAxes`, `MarkerYawOffset`은 위 표대로 넣습니다.
   - Standalone에서 마커를 확인합니다.
