#include "Validation/LCOSoundClassValidator.h"

#include "Misc/DataValidation.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundWave.h"

#define LOCTEXT_NAMESPACE "LCOSoundClassValidator"

namespace
{
	// 검사에서 뺄 외부 팩 폴더
	const TCHAR* const ExcludedPathPrefixes[] =
	{
		TEXT("/Game/IgnoredAssets/"),
		TEXT("/Game/DynamicFlashlight/"),
	};

	bool IsProjectSoundPath(const FAssetData& AssetData)
	{
		const FString PackagePath = AssetData.PackageName.ToString();
		if (!PackagePath.StartsWith(TEXT("/Game/")))
		{
			return false;
		}
		for (const TCHAR* Prefix : ExcludedPathPrefixes)
		{
			if (PackagePath.StartsWith(Prefix))
			{
				return false;
			}
		}
		return true;
	}
}

bool ULCOSoundClassValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	// SoundWave / SoundCue만 (MetaSound 등 다른 사운드는 대상 아님)
	return InObject
		&& (InObject->IsA<USoundWave>() || InObject->IsA<USoundCue>())
		&& IsProjectSoundPath(InAssetData);
}

EDataValidationResult ULCOSoundClassValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const USoundBase* Sound = Cast<USoundBase>(InAsset);
	if (!Sound)
	{
		return EDataValidationResult::NotValidated;
	}

	// GetSoundClass()는 비어 있으면 프로젝트 기본 클래스를 돌려주므로 에셋에 직접 지정된 값만 확인
	if (!Sound->SoundClassObject)
	{
		const FText Message = InAsset->IsA<USoundCue>()
			? LOCTEXT("MissingCueClass", "사운드 큐에 Sound Class가 없습니다. 재생 시 큐의 클래스만 쓰이므로(안의 웨이브 클래스는 무시) 기본 클래스 SC_SFX로 재생됩니다. SC_SFX / SC_BGM / SC_Voice 중 하나를 지정하세요")
			: LOCTEXT("MissingWaveClass", "사운드 웨이브에 Sound Class가 없습니다. 기본 클래스 SC_SFX로 재생됩니다. SC_SFX / SC_BGM / SC_Voice 중 하나를 지정하세요");
		AssetWarning(InAsset, Message);
	}
	else
	{
		AssetPasses(InAsset);
	}

	// 경고만 하고 저장은 막지 않음
	return EDataValidationResult::Valid;
}

#undef LOCTEXT_NAMESPACE
