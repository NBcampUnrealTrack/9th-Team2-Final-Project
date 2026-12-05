#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "LCOSoundClassValidator.generated.h"

/**
 * 사운드 클래스가 없는 SoundWave / SoundCue를 저장(또는 Validate)할 때 경고
 * - 큐는 안의 웨이브와 상관없이 큐 자체의 Sound Class만 봄 (엔진은 재생 시 큐의 클래스만 사용)
 * - 클래스가 없으면 프로젝트 기본(DefaultSoundClassName = SC_SFX)으로 재생됨 → BGM/음성이면 잘못된 슬라이더를 따름
 * - 외부 팩 폴더(/Game/IgnoredAssets, /Game/DynamicFlashlight)는 제외
 */
UCLASS()
class ULCOSoundClassValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
