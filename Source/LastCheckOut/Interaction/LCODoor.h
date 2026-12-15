#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOOpenableBase.h"
#include "LCODoor.generated.h"

class UTimelineComponent;

class ALCOLevelTransitionTrigger;

// NPC가 잠긴 문을 만났을 때 할 일
UENUM(BlueprintType)
enum class ELCODoorLockedAction : uint8
{
	Ignore,	// 열지 않는다. 막히면 이동이 실패하고 루틴이 다음 지점으로 넘어간다.
	Kick,	// 발로 차서 연다. (차는 연출이 있는 NPC만 가능. 관리인)
};

// 지나간 뒤 문을 닫을지. UseNPCDefault면 NPC의 bAutoCloseDoorsBehind를 따른다.
UENUM(BlueprintType)
enum class ELCODoorCloseBehind : uint8
{
	UseNPCDefault,
	Close,
	LeaveOpen,
};

// 문이 NPC에게 알려 주는 사용법. 문 하나에 NPC 종류별로 여러 개 적을 수 있다.
USTRUCT(BlueprintType)
struct FLCODoorUsage
{
	GENERATED_BODY()

	// 이 사용법을 쓰는 NPC의 NPCId(예: Caretaker, Cleaner). 비워 두면 따로 적지 않은 모든 NPC에게 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage")
	FName NPCId;

	// 끄면 이 NPC는 이 문을 자동으로 열지 않는다. (예: 창고 문은 청소부만 열기)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage")
	bool bCanOpen = true;

	// 켜면 아래 LockedAction을 쓴다. 끄면 NPC의 기본값(일반 NPC는 Ignore, 관리인은 Kick)을 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage")
	bool bOverrideLockedAction = false;

	// 문이 잠겨 있을 때 할 일
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage", meta = (EditCondition = "bOverrideLockedAction"))
	ELCODoorLockedAction LockedAction = ELCODoorLockedAction::Ignore;

	// 문을 열기 전에 멈추는 시간(초). 0보다 작으면 NPC의 기본값(PlainDoorOpenPause)을 쓴다. (무거운 문은 길게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage", meta = (Units = "s"))
	float OpenPause = -1.f;

	// 지나간 뒤 이 문을 닫을지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Usage")
	ELCODoorCloseBehind CloseBehind = ELCODoorCloseBehind::UseNPCDefault;
};

// 상호작용으로 열고 닫는 문
// 열기 / 잠금 / 열쇠 로직은 ALCOOpenableBase에서 처리하고, 메시와 열림 연출은 BP 자식에서 구현한다
// TransitionOnOpen에 맵 이동 트리거를 지정하면 문을 열 때 그 트리거로 맵 이동 (예: 야외맵 → 호텔 정문)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCODoor : public ALCOOpenableBase
{
	GENERATED_BODY()

public:
	// 이동 대기 중에는 상호작용 막기 (열자마자 다시 닫는 것 방지)
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 맵 이동용 문은 열림 상태를 저장하지 않음 (돌아왔을 때 닫힌 문으로 시작)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	// NPC가 이 문을 지나갈 때의 사용법. NPCId가 같은 항목을 먼저, 없으면 NPCId를 비워 둔 항목을, 그것도 없으면 nullptr(NPC의 기본값을 쓴다)을 돌려준다.
	const FLCODoorUsage* FindNPCUsage(FName NPCId) const;

protected:
	// NPC가 이 문을 자동으로 지나갈 때의 사용법. NPC 종류(NPCId)별로 적고, 비워 두면 모든 NPC가 자기 기본값으로 지나간다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|NPC")
	TArray<FLCODoorUsage> NPCUsages;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 맵 이동 트리거가 지정돼 있으면 열기 + 이동, 아니면 기본 열기 / 닫기
	virtual void HandleUnlockedInteraction(AActor* Interactor) override;

	// 문을 열면 이동할 맵 이동 트리거 (레벨에 배치된 ALCOLevelTransitionTrigger 지정)
	// 비워 두면 bTravelOnOverlap이 꺼진 트리거 중 박스 안에 이 문의 피벗이 들어 있는 것을 자동으로 찾음
	// (레벨 인스턴스 안의 문처럼 직접 지정할 수 없을 때 사용)
	// 트리거의 bTravelOnOverlap을 끄면 볼륨으로는 이동하지 않고 이 문으로만 이동
	// 트리거가 꺼져 있으면(bTriggerEnabled = false) 평범한 문처럼 열고 닫힘
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Openable|Travel")
	TObjectPtr<ALCOLevelTransitionTrigger> TransitionOnOpen;

	// 같이 열릴 반대쪽 문 (양문: Main_L에 지정하면 Main_R도 같이 열림). 반대쪽 문에도 서로 지정해두면 어느 쪽을 열어도 같이 열림
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Openable|Travel")
	TObjectPtr<ALCODoor> PairedDoor;

	// 문이 열리기 시작하고 맵 이동까지 기다리는 시간 (열림 애니메이션이 살짝 보이도록)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Openable|Travel", meta = (ClampMin = "0.0", Units = "s"))
	float TravelDelay = 0.5f;

	// 문이 열리는 동안(TravelDelay) 화면을 검게 페이드아웃 + 이동 입력 잠금 (문 너머 빈 공간이 보이지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Openable|Travel")
	bool bFadeOutOnTravel = true;

private:
	bool IsManagerOfficeUnlocked() const;

	UFUNCTION()
	void QueueManagerOfficeRefresh();
	// 스토리 플래그가 (불러오기 등으로) 바뀌어도 다시 확인
	UFUNCTION()
	void HandleManagerOfficeFlagChanged(FName FlagName, bool bIsSet);
	void RefreshManagerOfficeDoor();
	void SetManagerOfficeAjar(bool bPlayOpening);
	UTimelineComponent* FindManagerOfficeTimeline() const;

	FTimerHandle ManagerOfficeRefreshTimer;

	// 불러오기(사망 후 재시작 포함) 때 살짝 열린 상태였는데, 그 시점에 아직 잠금 해제 조건(수첩 / 플래그)이
	// 복원되지 않아 바로 못 연 경우 → 다음 새로고침에서 살짝 열기
	bool bPendingManagerOfficeAjar = false;

	// TravelDelay 후 실제 맵 이동
	void StartTravel();

	// 연결된 맵 이동 트리거 (직접 지정 > 자동 검색 결과)
	ALCOLevelTransitionTrigger* GetTravelTrigger() const;

	// 같은 트리거에 연결된 다른 문도 같이 열기 (양문)
	void OpenLinkedDoors(ALCOLevelTransitionTrigger* Trigger);

	// 자동 검색으로 찾은 트리거 (저장 안 함)
	mutable TWeakObjectPtr<ALCOLevelTransitionTrigger> AutoTravelTrigger;
	mutable bool bAutoTravelTriggerSearched = false;

	// 페이드아웃 + 이동 입력 잠금 / 이동 실패 시 되돌리기
	void BeginTravelFade(AActor* Traveler);
	void CancelTravelFade();

	FTimerHandle TravelTimerHandle;

	TWeakObjectPtr<AActor> PendingTraveler;

	// 열기 후 이동 대기 중
	bool bTravelPending = false;
};
