#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LCOPhotoQuestSettings.generated.h"

// 1막 서브퀘스트 "보고서용 현장 사진" 조절값
// 에디터: 프로젝트 세팅 → Game → LCO Photo Quest (저장: Config/DefaultGame.ini)
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "LCO Photo Quest"))
class LASTCHECKOUT_API ULCOPhotoQuestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	ULCOPhotoQuestSettings();

	static const ULCOPhotoQuestSettings* Get() { return GetDefault<ULCOPhotoQuestSettings>(); }

	// 보고 완료 보상: 영구 이동속도 증가율 (0.05 = 5%)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reward", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpeedBonus = 0.05f;

	// 보고 통화가 끝나고 보상 대사가 뜨기까지 시간(초). 이 동안 F 상호작용 금지
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reward", meta = (ClampMin = "0.0", Units = "s"))
	float RewardDelay = 2.f;

	// 진행도 자막(본관 사진: 1/6 등) 표시 시간(초). 청년 연출은 이 자막이 끝난 뒤 시작
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Progress", meta = (ClampMin = "0.5", Units = "s"))
	float ProgressDuration = 1.2f;
};
