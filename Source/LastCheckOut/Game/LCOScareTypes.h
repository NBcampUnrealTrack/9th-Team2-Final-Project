#pragma once

#include "CoreMinimal.h"
#include "Story/LCOStoryTypes.h"
#include "LCOScareTypes.generated.h"

class AActor;

// 공포 연출 발동 조건 (비워둔 항목은 검사하지 않음 → 전부 비우면 항상 발동)
USTRUCT(BlueprintType)
struct FLCOScareCondition
{
	GENERATED_BODY()

	// 현재 챕터가 이 챕터일 때 (예: Chapter1)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	FName RequiredChapterID;

	// 이 목표들을 모두 완료했을 때
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<FName> RequiredCompletedObjectives;

	// 이 증언 / 키워드 플래그를 모두 획득했을 때
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<ELCOStoryFlag> RequiredFlags;

	// 이 상태 플래그가 모두 켜져 있을 때
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<FName> RequiredStateFlags;

	// 수첩에 이 항목이 모두 있을 때 (증거 E03 등. 객실 조사 완료 판단용)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<FName> RequiredNotebookEntries;

	// Any set flag makes the condition fail.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<FName> ForbiddenStateFlags;

	// Any notebook entry present makes the condition fail.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Scare")
	TArray<FName> ForbiddenNotebookEntries;

	// 조건을 모두 만족하는지
	bool IsMet(const UObject* WorldContextObject) const;
};

namespace LCOScare
{
	// 카메라 좌우 방향과 Direction 사이 각도 (위아래 무시, 0 = 정면 / 180 = 반대). 카메라가 없으면 false
	LASTCHECKOUT_API bool GetCameraYawAngleTo(const UObject* WorldContextObject, const FVector& Direction, float& OutAngle, float& OutHalfFOV);

	// Location이 화면 안에 보이는지 (시야각 절반 - Margin 안쪽이면 보임)
	LASTCHECKOUT_API bool IsLocationInView(const UObject* WorldContextObject, const FVector& Location, float Margin);

	// 액터 보이기 / 숨기기 (충돌 포함)
	LASTCHECKOUT_API void SetActorsVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible);
}
