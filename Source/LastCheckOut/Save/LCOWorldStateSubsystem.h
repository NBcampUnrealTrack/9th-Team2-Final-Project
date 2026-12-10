#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Save/LCOWorldStateTypes.h"
#include "LCOWorldStateSubsystem.generated.h"

// 맵별 액터 상태(문 / 서랍장 / 트리거 등) 보관
// 맵 이동 시 LCOGameMode가 기록·복원, 세이브 시 LCOSaveManager가 파일에 저장·불러오기
UCLASS()
class LASTCHECKOUT_API ULCOWorldStateSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// 현재 맵의 저장 대상 액터(ILCOSaveableActor) 상태를 기록 (맵 떠날 때 / 세이브할 때)
	void CaptureWorldState(UWorld* World);

	// 현재 맵에 기록된 상태를 액터에 적용 (맵 시작 후, 모든 BeginPlay 이후)
	void ApplyWorldState(UWorld* World);

	// 새 게임: 모든 맵 기록 삭제
	void ClearAll();

	// 세이브 파일 저장 / 불러오기용
	const TMap<FName, FLCOMapSaveState>& GetAllMapStates() const { return MapStates; }
	void RestoreAllMapStates(const TMap<FName, FLCOMapSaveState>& InMapStates);

private:
	// 맵 구분 키 (예: /Game/Maps/Test_Main, 에디터 Play 접두어 제거)
	static FName GetMapKey(const UWorld* World);

	// 맵 시작 뒤 늦게 로드되는 레벨(레벨 인스턴스 / 스트리밍 레벨)도 기록된 상태 적용
	// (ApplyWorldState는 맵 시작 시점에 한 번만 돌아서, 그 뒤에 로드된 액터는 놓침)
	void HandleLevelAddedToWorld(ULevel* Level, UWorld* World);

	// 플레이 중 내려가는 레벨은 내려가기 전에 상태 기록 (맵 이동 때 Capture에서 빠지지 않도록)
	void HandleLevelRemovedFromWorld(ULevel* Level, UWorld* World);

	// 레벨 하나의 저장 대상 액터 상태 기록 / 적용. 반환값 = 처리한 액터 수
	int32 CaptureLevelState(ULevel* Level, FLCOMapSaveState& MapState) const;
	int32 ApplyLevelState(ULevel* Level, const FLCOMapSaveState& MapState) const;

	// 게임 월드이고 플레이 중인지 (에디터 월드 / 맵 시작 전 / 맵 정리 중은 제외)
	static bool IsPlayingGameWorld(const UWorld* World);

	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;

	// 맵 경로 → 그 맵의 액터별 상태
	UPROPERTY()
	TMap<FName, FLCOMapSaveState> MapStates;
};
