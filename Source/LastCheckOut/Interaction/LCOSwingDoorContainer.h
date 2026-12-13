#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOContainer.h"
#include "LCOSwingDoorContainer.generated.h"

class ULCOInteractComponent;
class ULCOContainerWidget;
class USoundBase;
class USoundAttenuation;

// 여닫이 문 하나가 달린 창고 (사물함 한 칸, 작은 장 등)
// - 상호작용 → 문이 경첩(Hinge) 기준으로 열리면서 창고 UI(ContainerWidgetClass)가 열림. UI를 닫으면 문이 닫힘
// - 문 애니메이션 / 소리 / UI 열기를 C++에서 처리하므로 BP 그래프 작업이 필요 없음
//   (ContainerWidgetClass를 비우면 UI는 열지 않음 → 기존 창고 BP처럼 OnContainerOpened에서 직접 띄우면 됨. 둘 다 하면 UI가 두 번 열림)
// [BP 설정]
// - Hinge: 문이 도는 축 위치 (문 바깥면의 경첩 쪽 모서리)
// - Door: 문 메시. Hinge 기준 위치로 배치 (Hinge의 Yaw만 회전)
// - 여러 칸짜리 가구는 본체 BP에 이 BP를 Child Actor로 여러 개 붙이면 칸마다 아이템 / 저장이 따로 됨
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOSwingDoorContainer : public ALCOContainer
{
	GENERATED_BODY()

public:
	ALCOSwingDoorContainer();

	virtual void Tick(float DeltaSeconds) override;

	// 창고는 항상 닫힌 상태로 복원 → 문도 애니메이션 없이 닫힌 모습으로
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void NotifyOpenStateChanged() override;

	// 부모 처리(열기 + OnContainerOpened) 후 창고 UI 열기
	virtual void HandleUnlockedInteraction(AActor* Interactor) override;

	// ---------- 컴포넌트 ----------

	// 문이 도는 축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor")
	TObjectPtr<USceneComponent> Hinge;

	// 문 (상호작용 + 외곽선). Static Mesh를 BP에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor")
	TObjectPtr<ULCOInteractComponent> Door;

	// ---------- 설정값 ----------

	// 열렸을 때 Hinge의 Yaw (도). 부호로 여는 방향을 정함
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor")
	float OpenYaw = -100.f;

	// 문이 끝까지 열리는 / 닫히는 시간(초). 끝으로 갈수록 느려지는 곡선(EaseOut)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor", meta = (ClampMin = "0.01", Units = "s"))
	float SwingDuration = 0.6f;

	// 열 때 소리. 기본: SFX_Metal_Door_Open
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor|Sound")
	TObjectPtr<USoundBase> DoorOpenSound;

	// 닫을 때 소리. 기본: SFX_Metal_Door_Close
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor|Sound")
	TObjectPtr<USoundBase> DoorCloseSound;

	// 거리 감쇠. 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor|Sound")
	TObjectPtr<USoundAttenuation> DoorSoundAttenuation;

	// 열릴 때 띄울 창고 UI. 기본: WBP_Container. 비우면 UI를 열지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|SwingDoor")
	TSubclassOf<ULCOContainerWidget> ContainerWidgetClass;

private:
	// 문 각도를 현재 열림 상태에 바로 맞춤 (애니메이션 / 소리 없음)
	void SnapDoorToState();

	void ApplyDoorAlpha();

	// 0 = 닫힘, 1 = 열림
	float DoorAlpha = 0.f;

	// 마지막으로 반영한 열림 상태 (바뀌면 소리 재생)
	bool bDoorShownOpen = false;

	UPROPERTY(Transient)
	TObjectPtr<ULCOContainerWidget> ContainerWidget;
};
