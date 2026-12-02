#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "LCOAchievementTypes.generated.h"

// 도전과제 달성 방식
UENUM(BlueprintType)
enum class ELCOAchievementType : uint8
{
	Once    UMETA(DisplayName = "단발 (한 번에 달성)"),
	Count   UMETA(DisplayName = "횟수 (TargetCount번)"),
	Unique  UMETA(DisplayName = "수집 (서로 다른 대상 TargetCount개)")
};

// DT_Achievements 한 줄 (Row Name = 도전과제 ID, 예: ACH_PIANO_10)
// - 표시 이름 / 설명 / 아이콘은 Steamworks에 등록 (여기에는 없음)
USTRUCT(BlueprintType)
struct FLCOAchievementRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Achievement")
	ELCOAchievementType Type = ELCOAchievementType::Once;

	// Count / Unique의 목표 수. 0이면 아직 정하지 않은 것으로 보고 달성하지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Achievement", meta = (ClampMin = "0"))
	int32 TargetCount = 0;

	// 이 태그가 붙은 액터와 상호작용하면 진행 (예: Ach.Piano). 비우면 코드에서 직접 호출
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Achievement")
	FName ActorTag;

	// 이 클래스(자식 포함) 액터와 상호작용하면 진행 (예: LCOInspectSpot). 태그를 하나하나 달기 어려운 대상용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Achievement")
	TSubclassOf<AActor> ActorClass;

	// Steamworks API Name. 비우면 Row Name 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Achievement")
	FName SteamAPIName;
};
