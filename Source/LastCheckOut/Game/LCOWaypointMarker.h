#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOWaypointMarker.generated.h"

class UBillboardComponent;

// 이정표 지점 (목표 위치 표시용)
// - 레벨에 배치하면 LCOObjectiveGuideSubsystem이 찾아서, RequiredStateFlag가 켜졌을 때
//   좌측 상단 목표 문구(ObjectiveTextKey)와 화면 마커(지점 위 아이콘 / 화면 밖이면 가장자리 화살표)를 표시
// - 맵이 바뀌면 같이 사라짐 (별도 저장 없음)
UCLASS()
class LASTCHECKOUT_API ALCOWaypointMarker : public AActor
{
	GENERATED_BODY()

public:
	ALCOWaypointMarker();

	// 목표 지점 (TargetActor가 있으면 그 위치, 없으면 이 액터 위치). 남은 거리 계산 기준
	FVector GetMarkerBaseLocation() const;

	// 마커 아이콘이 표시될 월드 위치 (목표 지점 + MarkerOffset)
	FVector GetMarkerWorldLocation() const { return GetMarkerBaseLocation() + MarkerOffset; }

	FName GetObjectiveTextKey() const { return ObjectiveTextKey; }
	FName GetRequiredStateFlag() const { return RequiredStateFlag; }
	FName GetCompleteWhenHasItem() const { return CompleteWhenHasItem; }
	bool ShouldShowControlHints() const { return bShowControlHints; }
	bool IsMarkerEnabled() const { return bMarkerEnabled; }

	UFUNCTION(BlueprintCallable, Category = "LCO|Waypoint")
	void SetMarkerEnabled(bool bEnabled) { bMarkerEnabled = bEnabled; }

protected:
	// 좌측 상단에 표시할 목표 문구 (UI.csv 키)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FName ObjectiveTextKey = TEXT("OBJECTIVE_C1_ENTER_HOTEL");

	// 이 상태 플래그가 켜져 있으면 표시 (켜지는 순간부터 표시). 비우면 맵에 들어오자마자 표시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FName RequiredStateFlag = TEXT("C1_TaxiArrivalPlayed");

	// 플레이어가 이 아이템을 가지면 목표 달성 (취소선 연출 후 사라짐). 맵에 들어올 때 이미 가지고 있으면 처음부터 표시 안 함
	// 비우면 맵이 바뀔 때까지 계속 표시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FName CompleteWhenHasItem;

	// 마커가 따라갈 대상 (움직이는 NPC 등). 비우면 이 액터 위치 사용
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Waypoint")
	TObjectPtr<AActor> TargetActor;

	// 우측 하단 조작키 안내를 같이 표시할지 (도착 직후 튜토리얼 단계에서만 켬)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	bool bShowControlHints = true;

	// 목표 지점 기준 아이콘 높이 (문 앞 바닥에 놓고 위로 띄우는 용도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Waypoint")
	FVector MarkerOffset = FVector(0.f, 0.f, 150.f);

	// 꺼 두면 화면 마커만 숨김 (목표 문구는 유지)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LCO|Waypoint")
	bool bMarkerEnabled = true;

#if WITH_EDITORONLY_DATA
	// 에디터에서 위치를 알아보기 위한 아이콘 (게임에서는 안 보임)
	UPROPERTY()
	TObjectPtr<UBillboardComponent> EditorSprite;
#endif
};
