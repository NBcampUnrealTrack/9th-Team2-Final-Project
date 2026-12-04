#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOLevelTransitionTrigger.generated.h"

class UBoxComponent;

// 맵 이동 트리거: 플레이어가 볼륨에 닿으면 LCOGameMode::TravelToLevel로 다음 맵으로 이동
// - bTravelOnOverlap을 끄면 볼륨으로는 이동하지 않고, 문(ALCODoor의 TransitionOnOpen)을 열 때만 이동
// - 맵에 배치 후 디테일 패널에서 TargetLevel(목적지 맵), TargetPlayerStartTag(도착 위치) 지정
// - bTriggerEnabled를 끄면 닿아도 이동하지 않음 (스토리 진행 전 잠금 등)
// - bBlockTravel을 켜면 BlockCondition을 만족하는 동안 이동 대신 독백 (예: 1막 동안 별관 입구)
//   BlockedDialogueID를 넣으면 독백 대신 대화창 대사 (DialogueFlow_<ID>.csv)
UCLASS()
class LASTCHECKOUT_API ALCOLevelTransitionTrigger : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOLevelTransitionTrigger();

	// 트리거 켜기·끄기 (스토리 진행에 따라 출구를 여는 용도)
	UFUNCTION(BlueprintCallable, Category = "LCO|Travel")
	void SetTriggerEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "LCO|Travel")
	bool IsTriggerEnabled() const { return bTriggerEnabled; }

	// 지금 이동이 막혀 있는지 (bBlockTravel + BlockCondition 만족)
	UFUNCTION(BlueprintPure, Category = "LCO|Travel")
	bool IsTravelBlocked() const;

	// 막혔을 때 독백 표시 (문에서 열기 전에 막혔을 때 사용)
	void ShowBlockedMonologue() const;

	// 맵 이동 시도 (볼륨 겹침 / 문 열기 공용)
	// Traveler: 이동하는 플레이어. 이동(또는 챕터 클리어)을 시작했으면 true, 꺼짐 / 막힘 / 목적지 없음이면 false
	UFUNCTION(BlueprintCallable, Category = "LCO|Travel")
	bool TryTravel(AActor* Traveler);

	// 문 연결용 트리거인지 (bTravelOnOverlap 꺼짐)
	bool IsDoorTravelTrigger() const { return !bTravelOnOverlap; }

	// 위치가 트리거 박스 안에 있는지 (문 자동 연결용)
	bool IsLocationInside(const FVector& WorldLocation) const;

	// ILCOSaveableActor: 켜짐/꺼짐 상태 저장·복원 (맵 이동 / 세이브)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// 이동할 맵
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	TSoftObjectPtr<UWorld> TargetLevel;

	// 도착할 PlayerStart의 태그 (목적지 맵 PlayerStart의 Player Start Tag와 같게). 비우면 기본 PlayerStart
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	FName TargetPlayerStartTag;

	// 이동할 때 완료할 목표 (현재 목표와 같을 때만 완료됨). 비우면 무시
	// 예: 별관 이동 트리거에 C2_FollowCaretaker → 관리인 따라가기 끝
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	FName ObjectiveToComplete;

	// 챕터 클리어 조건이 되면 이동 대신 챕터 클리어 (현재는 2막: K11). 조건이 안 되면 평소처럼 이동
	// 예: 별관 출구 트리거
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	bool bCompleteChapterIfReady = false;

	// 켜져 있으면 이 트리거로 맵을 떠날 때, 화면에 표시 중인 이정표 마커가
	// 달성 조건 None + bCompleteOnLeaveMap 켜짐이면 그 목표를 달성으로 기록 (예: 호텔로 들어가자)
	// 목표와 상관없는 출구(다른 건물 등)라면 끄기. 예: Test_OutdoorSetting의 별관 출구
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	bool bCompletesWaypointObjective = true;

	// 꺼져 있으면 닿아도 이동하지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Travel")
	bool bTriggerEnabled = true;

	// 켜져 있으면 볼륨에 닿을 때 이동. 문을 열어서 이동하게 하려면 끄기
	// 끄면 박스 안에 피벗이 들어온 문(ALCODoor)이 자동으로 이 트리거에 연결됨 (레벨 인스턴스 안의 문도 가능)
	// 같은 레벨의 문이면 문의 TransitionOnOpen에 직접 지정해도 됨
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel")
	bool bTravelOnOverlap = true;

	// 켜면 BlockCondition을 만족하는 동안 이동하지 않고 독백만 표시 (나갔다 다시 들어오면 다시 표시)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel|Block")
	bool bBlockTravel = false;

	// 이동을 막는 조건 (예: Required Chapter ID = 1막). 비워 두면 항상 막음
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel|Block", meta = (EditCondition = "bBlockTravel"))
	FLCOScareCondition BlockCondition;

	// 막혔을 때 독백 (UI.csv 키). BlockedDialogueID가 있으면 사용 안 함
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel|Block", meta = (EditCondition = "bBlockTravel"))
	FName BlockedMonologueKey = TEXT("TRAVEL_BLOCKED_NOTHING_TO_DO");

	// 막혔을 때 대화창 대사 (예: Travel). 비우면 독백
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel|Block", meta = (EditCondition = "bBlockTravel"))
	FName BlockedDialogueID;

	// 대화 시작 노드 (예: ANNEX_BLOCKED_01)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Travel|Block", meta = (EditCondition = "bBlockTravel"))
	FName BlockedDialogueNode;

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Travel")
	TObjectPtr<UBoxComponent> TriggerBox;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	// 이동 중복 방지 (OpenLevel 전에 겹침 이벤트가 여러 번 와도 1번만 이동)
	bool bHasTriggered = false;
};
