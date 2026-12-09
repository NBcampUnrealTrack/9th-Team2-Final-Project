# 이상 그림자 동상 퍼즐 설계 (2026-12-09)

원 기획서: Notion "01. 이상 그림자 동상 찾기 기획서" (개발 기술서 v2 / 퍼즐)

## 의도
지나가다 나란히 놓인 동상 3개가 눈에 걸려 손전등을 비췄을 때, 하나의 그림자만 실제 모습과 다른 걸 마주치는 순간의 섬뜩함이 핵심.

## 목표 / 비목표
- 목표: 손전등을 비추는 순간 3개의 그림자가 벽에 나란히 맺히고, 하나만 다르다.
- 목표: 이상 동상을 F로 고르면 해결(UnlockTargets / StoryResult), 틀리면 오답 연출 + FailPuzzle.
- 비목표: 플레이어 손전등 자체의 그림자 사용 (카메라와 거의 같은 위치라 그림자가 동상 뒤에 가려짐).
- 실패 조건: 손전등 없이도 이상 동상이 맨눈으로 구별됨, 그림자가 흐리거나 겹쳐서 비교가 안 됨.

## 접근 방식
- A (채택): 숨은 그림자 조명. 퍼즐 액터 안의 SpotLight가 손전등이 동상 쪽에 닿는 동안(ULCORevealLightSubsystem) 켜져 3개의 진짜 그림자를 벽에 드리움. 이상 동상은 CastShadow=false, 숨긴 변형 메시가 bCastHiddenShadow로 그림자만 그림.
- B (보류): 벽 데칼로 가짜 그림자 3장. A가 렌더링 문제로 안 되면 전환.
- 손전등 그림자 그대로: 각도상 성립 안 해서 제외.

## 선행 검증 (2026-12-09 완료)
Puzzle_First 샌드박스에서 SpotLight + 숨긴 SM_Ballerina(bVisible=false, bCastHiddenShadow=true) + SM_Horse(CastShadow=false)로 확인: 말 동상이 발레리나 그림자를 벽에 드리움. PIE에서 한 번 더 확인 필요.

## 구현 (ALCOPuzzle_ShadowStatue : ALCOPuzzleBase)
- 동상 3개 = ULCOInteractComponent (InputID Statue_01~03), 동상은 서로 달라도 됨.
- AnomalyInputID: 정답 동상. BeginPlay에서 그 동상 CastShadow=false.
- AnomalyShadowTag("AnomalyShadow") 메시: HiddenInGame, bCastHiddenShadow, NoCollision.
- ShadowLightTag("ShadowLight") SpotLight: 시작 시 밝기 0. Tick에서 동상들 중심의 손전등 Reveal 세기 → 목표 밝기, 보간(FInterpTo).
- 첫 감지(세기 >= RevealThreshold) 시 OnShadowFirstRevealed BP 이벤트 1회.
- 정답: 이상 그림자 메시 그림자 끄고 동상 CastShadow 복구 → OnAnomalyShadowCleared(false) → SolvePuzzle.
- 오답: FailCooldown(1.5s) 잠금, OnWrongStatueSelected(InputID, FailCount+1), FailPuzzle.
- bRequireReveal(기본 false): 한 번 이상 비춘 뒤에만 정답 인정.
- 해결 후 조명은 손전등에 계속 반응(정상 그림자 3개). HandleRestoredAsSolved에서 연출 없이 정상화.
- 기존 파일 수정 없음.
