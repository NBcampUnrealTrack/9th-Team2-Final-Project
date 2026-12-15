#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "LCOGameSettingsSaveGame.generated.h"

// 게임 설정 저장 파일 (슬롯 LCO_Settings) → LCOGameSettingsSubsystem 담당
// - 진행 세이브(LCO_Save_0)와 별도라 새 게임을 시작해도 유지됨
// - 해상도 / 화면 모드 / 그래픽 품질은 엔진이 GameUserSettings.ini에 따로 저장하므로 여기 없음
// - 사운드는 LCOAudioSettingsSubsystem이 따로 저장
UCLASS()
class LASTCHECKOUT_API ULCOGameSettingsSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	// 마우스 감도 (1.0 = 기본)
	UPROPERTY()
	float LookSensitivity = 1.f;

	// 마우스 Y축 반전
	UPROPERTY()
	bool bInvertLookY = false;

	// 카메라 흔들림 사용 (PlayerCameraManager의 카메라 흔들림 처리기를 켜고 끔. 예전 저장 파일에 없으면 기본값 true)
	UPROPERTY()
	bool bCameraShakeEnabled = true;

	UPROPERTY()
	bool bHideGameplayUI = false;

	UPROPERTY()
	bool bUseGamepadControlHints = false;

	// 밝기 = 엔진 감마 값 (2.2 = 엔진 기본)
	UPROPERTY()
	float Brightness = 2.2f;

	// 모션 블러 사용
	UPROPERTY()
	bool bMotionBlur = true;

	// 동적 해상도 (DRS). 프리셋의 최소 / 최대 해상도 사이에서 GPU 부하에 맞춰 자동 조절
	UPROPERTY()
	bool bDynamicResolution = true;

	// 누락된 구버전 필드는 0으로 읽어 인덱스를 한 번만 마이그레이션한다.
	UPROPERTY()
	int32 GraphicsPresetVersion = 0;

	// 그래픽 품질 프리셋 0 슈퍼 최저 ~ 5 최고 (-1 = 아직 저장 안 됨)
	UPROPERTY()
	int32 GraphicsPreset = -1;

	UPROPERTY()
	TMap<FName, FKey> GamepadBindings;

	// 패드 버튼 표시 방식 (0 Xbox, 1 PlayStation, 2 Nintendo)
	UPROPERTY()
	uint8 GamepadStyle = 0;
};
