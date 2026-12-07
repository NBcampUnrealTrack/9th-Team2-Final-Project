#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/LCOScareTypes.h"
#include "LCONarrationBlocker.generated.h"

class UBoxComponent;
class ALCOPlayerCharacter;
class ALCOOpenableBase;
class ULCOInteractComponent;

// 언제 길을 막을지
UENUM(BlueprintType)
enum class ELCOBlockerMode : uint8
{
	// Condition을 만족하기 전까지 막고, 만족하면 열림 (예: 산책로 목표가 뜨면 열림, K05 조합하면 별관 열림)
	BlockUntilMet	UMETA(DisplayName = "조건 만족 전까지 막기"),

	// Condition을 만족하는 동안 막음 (예: Required Chapter ID = Chapter2 동안 야외로 못 나감)
	BlockWhileMet	UMETA(DisplayName = "조건 만족하는 동안 막기"),
};

// 대사 막이: 투명 벽으로 길을 막고, 플레이어가 닿으면 독백(하단 자막)을 띄움
// - BlockBox: 플레이어(Pawn)만 막는 투명 벽. TriggerBox: 벽 앞쪽까지 조금 더 넓은 감지 영역
// - 닿으면 LineKeys를 하나씩 순서대로 표시. 표시 후 LineCooldown 동안은 다음 대사 안 나옴
//   계속 벽 쪽으로 밀고 있으면 쿨타임마다 다음 대사, 마지막 다음은 처음으로 (bLoopLines 끄면 마지막 반복)
// - 조건은 주기적으로 다시 검사하므로 스토리가 진행되면 바로 벽이 사라짐 (스토리 상태로 판정하므로 따로 저장 안 함)
// - 크기는 액터 Scale 대신 BlockBox의 Box Extent로 맞추는 것을 권장 (TriggerPadding이 같이 늘어나지 않게)
UCLASS()
class LASTCHECKOUT_API ALCONarrationBlocker : public AActor
{
	GENERATED_BODY()

public:
	ALCONarrationBlocker();

	// 지금 막고 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|Blocker")
	bool IsBlocking() const { return bIsBlocking; }

	// 조건을 다시 검사해 벽을 켜고 끔 (평소엔 타이머가 자동 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|Blocker")
	void RefreshBlockState();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 막는 방식
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker")
	ELCOBlockerMode Mode = ELCOBlockerMode::BlockUntilMet;

	// 판정 조건. 산책로: Required Notebook Entries = OBJECTIVE_C1_INVESTIGATE_TRAIL / 별관: Required Flags = K05
	// 전부 비우면 "항상 만족" → BlockUntilMet은 안 막음, BlockWhileMet은 항상 막음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker")
	FLCOScareCondition Condition;

	// 닿았을 때 띄울 독백 (Dialogue_*.csv 키, 없으면 UI.csv 키). 순서대로 표시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker|Line")
	TArray<FName> LineKeys;

	// 첫 바퀴에서만 띄울 대사 (LineKeys에 있는 키). 한 바퀴 돈 뒤에는 건너뜀
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker|Line")
	TArray<FName> FirstCycleOnlyLineKeys;

	// 대사 하나를 띄운 뒤 다음 대사가 나올 수 있을 때까지의 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker|Line", meta = (ClampMin = "0.5", Units = "s"))
	float LineCooldown = 3.f;

	// 마지막 대사 다음에 처음으로 돌아갈지 (끄면 마지막 대사 반복)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker|Line")
	bool bLoopLines = true;

	// 같은 대사를 다시 띄우려면 벽 쪽으로 움직이고 있어야 하는 최소 속도 (가만히 서 있으면 반복 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker|Line", meta = (ClampMin = "0.0"))
	float MinMoveSpeedForRepeat = 10.f;

	// 감지 영역이 벽보다 앞뒤 / 좌우로 더 넓은 정도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker", meta = (ClampMin = "0.0"))
	float TriggerPadding = 60.f;

	// 조건 재검사 / 대사 반복 확인 주기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker", meta = (ClampMin = "0.05", Units = "s"))
	float CheckInterval = 0.25f;

	// 투명 벽을 쓸지. 끄면 벽 / 감지 없이 LockedDoors 잠금만 사용 (예: 별관 문)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Blocker")
	bool bUseWall = true;

	// 막는 동안 잠가 둘 문. 막는 동안 잠김, 열리면 잠금 해제
	// 잠긴 문과 상호작용하면 문의 잠김 연출(소리) + LineKeys 대사 표시
	// 이 목록의 문은 잠금 상태를 이 액터가 계속 맞추므로 다른 곳에서 잠그는 문은 넣지 말 것
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Blocker")
	TArray<TObjectPtr<ALCOOpenableBase>> LockedDoors;

	// 투명 벽 (Pawn만 막음, 카메라 / 시야 / 물체는 통과)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Blocker")
	TObjectPtr<UBoxComponent> BlockBox;

	// 플레이어 감지 영역
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Blocker")
	TObjectPtr<UBoxComponent> TriggerBox;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 잠긴 문과 상호작용했을 때 대사
	UFUNCTION()
	void HandleDoorInteracted(ULCOInteractComponent* Component, AActor* Interactor);

	// 주기 검사: 조건 갱신 + 벽에 붙어 있으면 쿨타임마다 다음 대사
	void HandleCheckTimer();

	// 조건상 지금 막아야 하는지
	bool ShouldBlock() const;

	void SetBlocking(bool bBlock);

	// LockedDoors 잠금 상태를 지금 막는 상태에 맞춤 (세이브 복원으로 바뀌어도 다시 맞춤)
	void SyncLockedDoors();

	// 쿨타임이 지났으면 다음 대사 표시. bRequireMovement면 움직이고 있을 때만
	void TryShowNextLine(bool bRequireMovement);

	FText ResolveLineText(FName Key) const;

	bool bIsBlocking = true;

	int32 NextLineIndex = 0;
	bool bCompletedFirstCycle = false;

	// 마지막 대사 시각 (월드 시간)
	double LastLineTime = -1000.0;

	TWeakObjectPtr<ALCOPlayerCharacter> OverlappingPlayer;

	FTimerHandle CheckTimer;
};
