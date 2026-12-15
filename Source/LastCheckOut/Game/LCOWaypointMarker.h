#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOWaypointMarker.generated.h"

class UBillboardComponent;

// 이정표 목표가 끝나는 조건
UENUM(BlueprintType)
enum class ELCOObjectiveTrack : uint8
{
	Main,
	Photo,
	Bartender,
	Past
};

UENUM(BlueprintType)
enum class ELCOWaypointCompleteCondition : uint8
{
	// 조건 없음: 맵 이동 트리거로 맵을 떠날 때 달성 (bCompleteOnLeaveMap이 켜져 있을 때). 예: 호텔로 들어가자
	None						UMETA(DisplayName = "None (맵을 떠날 때)"),

	// 플레이어 인벤토리에 CompleteValue 아이템이 있음. 예: E01
	HasItem						UMETA(DisplayName = "Has Item"),

	// 수첩에 CompleteValue 항목이 있음 (사진 / 증언 / 추리 등). 예: E02 사진
	NotebookEntry				UMETA(DisplayName = "Notebook Entry"),

	// CompleteValue NPC(대화 ID)의 첫 대화를 끝까지 봄. 예: WorkSenior (선배 첫 통화)
	FirstConversationCompleted	UMETA(DisplayName = "First Conversation Completed"),

	// 스토리 상태 플래그 CompleteValue가 켜짐
	StateFlag					UMETA(DisplayName = "State Flag"),

	// 대화 이벤트 CompleteValue를 받은 적이 있음 (수첩의 EVENT: 판정과 같은 기록)
	DialogueEvent				UMETA(DisplayName = "Dialogue Event"),

	// CompleteValue is a photo quest SpotID already registered in the notebook.
	PhotoSpotCaptured			UMETA(DisplayName = "Photo Spot Captured"),
};

// 이정표 지점 (목표 위치 표시용)
// - 레벨에 배치하면 LCOObjectiveGuideSubsystem이 찾아서, 표시 조건이 맞으면
//   좌측 상단 목표 문구(ObjectiveTextKey)와 화면 마커(지점 위 아이콘 / 화면 밖이면 가장자리 화살표)를 표시
// - 한 맵에 여러 개를 둘 수 있음: 표시 조건을 만족하고 아직 달성하지 않은 마커 중 Order가 가장 작은 것을 표시
//   하나를 달성하면 달성 연출이 끝난 뒤 같은 맵의 다음 마커로 이어짐
// - 달성 여부는 목표 문구 키 기준으로 기록(세이브 포함)되므로, 같은 키의 마커를 여러 맵에 두면 맵을 넘어 이어짐
UCLASS()
class LASTCHECKOUT_API ALCOWaypointMarker : public AActor
{
	GENERATED_BODY()

public:
	ALCOWaypointMarker();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	ELCOObjectiveTrack Track = ELCOObjectiveTrack::Main;

	virtual void PostLoad() override;

	// 목표 지점 (TargetActor가 있으면 그 위치, 없으면 이 액터 위치). 남은 거리 계산 기준
	FVector GetMarkerBaseLocation() const;

	// 마커 아이콘이 표시될 월드 위치 (목표 지점 + MarkerOffset)
	FVector GetMarkerWorldLocation() const { return GetMarkerBaseLocation() + MarkerOffset; }

	FName GetObjectiveTextKey() const { return ObjectiveTextKey; }
	int32 GetOrder() const { return Order; }
	FName GetRequiredStateFlag() const { return RequiredStateFlag; }
	FName GetRequiredCompletedObjective() const { return RequiredCompletedObjective; }
	ELCOWaypointCompleteCondition GetCompleteCondition() const { return CompleteCondition; }
	FName GetCompleteValue() const { return CompleteValue; }
	bool ShouldCompleteOnLeaveMap() const { return CompleteCondition == ELCOWaypointCompleteCondition::None && bCompleteOnLeaveMap; }
	bool ShouldShowControlHints() const { return bShowControlHints; }
	bool IsMarkerEnabled() const { return bMarkerEnabled; }
	bool ShouldFadeWhenNear() const { return bFadeWhenNear; }

	UFUNCTION(BlueprintCallable, Category = "LCO|Waypoint")
	void SetMarkerEnabled(bool bEnabled) { bMarkerEnabled = bEnabled; }

	void SetTemporaryTarget(AActor* Actor, FVector Offset)
	{
		TargetActor = Actor;
		MarkerOffset = Offset;
		bShowControlHints = false;
		bFadeWhenNear = false;
	}

protected:
	// 좌측 상단에 표시할 목표 문구 (UI.csv 키). 달성 기록 / 수첩 목표 항목 ID로도 쓰임
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FName ObjectiveTextKey = TEXT("OBJECTIVE_C1_ENTER_HOTEL");

	// 단계 번호. 한 맵에 마커가 여러 개면 조건을 만족하는 것 중 작은 번호부터 표시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	int32 Order = 0;

	// ---------- 표시 조건 (둘 다 만족해야 표시) ----------

	// 이 상태 플래그가 켜져 있으면 표시 (켜지는 순간부터 표시). 비우면 조건 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint|Show")
	FName RequiredStateFlag = TEXT("C1_TaxiArrivalPlayed");

	// 이 목표(목표 문구 키)를 이미 달성했어야 표시. 비우면 조건 없음. 예: 3단계 = OBJECTIVE_C1_MEET_MANAGER
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint|Show")
	FName RequiredCompletedObjective;

	// ---------- 달성 조건 ----------

	// 달성 조건 종류. 처음 표시하려는 순간 이미 만족하면 연출 없이 달성 기록만 남기고 다음 마커로 넘어감
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint|Complete")
	ELCOWaypointCompleteCondition CompleteCondition = ELCOWaypointCompleteCondition::None;

	// 조건 값 (아이템 ID / 수첩 항목 ID / NPC 대화 ID / 상태 플래그 / 대화 이벤트)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint|Complete", meta = (EditCondition = "CompleteCondition != ELCOWaypointCompleteCondition::None"))
	FName CompleteValue;

	// 조건 없음(None)일 때 맵 이동 트리거로 맵을 떠나면 달성으로 기록할지
	// 다른 맵으로 길을 안내하는 마커(예: 호텔 출구 → 산책로)는 끄기. 조건이 있는 마커는 이 값과 상관없이 맵을 떠나도 달성 아님
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint|Complete", meta = (EditCondition = "CompleteCondition == ELCOWaypointCompleteCondition::None"))
	bool bCompleteOnLeaveMap = true;

	// (이전 버전) 이 아이템을 가지면 달성. 불러올 때 CompleteCondition = HasItem / CompleteValue로 옮김
	UPROPERTY()
	FName CompleteWhenHasItem;

	// ---------- 표시 ----------

	// 마커가 따라갈 대상 (움직이는 NPC 등). 비우면 이 액터 위치 사용
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Waypoint")
	TObjectPtr<AActor> TargetActor;

	// 우측 중단 조작키 안내를 같이 표시할지 (도착 직후 튜토리얼 단계에서만 켬)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	bool bShowControlHints = true;

	// 목표 지점 기준 아이콘 높이 (문 앞 바닥에 놓고 위로 띄우는 용도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FVector MarkerOffset = FVector(0.f, 0.f, 150.f);

	// 꺼 두면 화면 마커만 숨김 (목표 문구는 유지)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Waypoint")
	bool bMarkerEnabled = true;

	bool bFadeWhenNear = true;

#if WITH_EDITORONLY_DATA
	// 에디터에서 위치를 알아보기 위한 아이콘 (게임에서는 안 보임)
	UPROPERTY()
	TObjectPtr<UBillboardComponent> EditorSprite;
#endif
};
