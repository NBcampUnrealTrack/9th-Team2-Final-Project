#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LCOAchievementSaveGame.generated.h"

// 수집형 도전과제의 이미 센 대상 목록
USTRUCT()
struct FLCOAchievementKeys
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FName> Keys;
};

// 도전과제 저장 파일 (슬롯 LCO_Achievements) → LCOAchievementSubsystem 담당
// - 진행 세이브(LCO_Save)와 별도라 새 게임을 시작해도 유지됨 (스팀 도전과제처럼 계정 단위 누적)
UCLASS()
class LASTCHECKOUT_API ULCOAchievementSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FName> UnlockedIDs;

	// 횟수형 진행도 (ID → 횟수)
	UPROPERTY()
	TMap<FName, int32> Progress;

	// 수집형 진행도 (ID → 센 대상 키 목록)
	UPROPERTY()
	TMap<FName, FLCOAchievementKeys> UniqueKeys;
};
