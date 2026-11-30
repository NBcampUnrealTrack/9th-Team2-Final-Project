#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCODoor.h"
#include "LCODoubleDoor.generated.h"

class ULCOInteractComponent;
class USoundBase;
class USoundAttenuation;

// 양여닫이 문: 왼쪽 / 오른쪽 문짝이 각자 경첩을 기준으로 한 번에 열리고 닫힘
// - 열림 / 잠금 / 열쇠 / 저장은 ALCOOpenableBase 그대로 (AI 문 차기, 공포 이벤트, 스위치 등도 Open() / Close()로 동작)
// - 문 애니메이션과 소리는 C++에서 처리하므로 BP 그래프 작업이 필요 없음
// [BP 설정]
// - LeftHinge / RightHinge: 각 문짝이 도는 축 위치 (바깥쪽 모서리)
// - LeftDoor / RightDoor: 문짝 메시. 각 Hinge 기준 위치로 배치 (Hinge의 Yaw만 회전)
// - 여는 방향을 반대로 하려면 LeftOpenYaw / RightOpenYaw의 부호를 둘 다 바꿈
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCODoubleDoor : public ALCODoor
{
	GENERATED_BODY()

public:
	ALCODoubleDoor();

	virtual void Tick(float DeltaSeconds) override;

	// 열림 복원 → 문짝도 애니메이션 없이 그 모습으로
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// ---------- 컴포넌트 ----------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Double")
	TObjectPtr<USceneComponent> LeftHinge;

	// 왼쪽 문짝 (상호작용 + 외곽선)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Double")
	TObjectPtr<ULCOInteractComponent> LeftDoor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Double")
	TObjectPtr<USceneComponent> RightHinge;

	// 오른쪽 문짝 (상호작용 + 외곽선)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Double")
	TObjectPtr<ULCOInteractComponent> RightDoor;

	// ---------- 설정값 ----------

	// 열렸을 때 왼쪽 Hinge의 Yaw (도)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double")
	float LeftOpenYaw = -90.f;

	// 열렸을 때 오른쪽 Hinge의 Yaw (도). 같은 쪽으로 열리려면 왼쪽과 부호가 반대
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double")
	float RightOpenYaw = 90.f;

	// 문이 끝까지 열리는 / 닫히는 시간(초). InteractionCooldown과 맞추면 연타 방지가 자연스러움
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double", meta = (ClampMin = "0.01", Units = "s"))
	float SwingDuration = 1.f;

	// 열 때 소리. 기본: SFX_Door_Open
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double|Sound")
	TObjectPtr<USoundBase> DoorOpenSound;

	// 닫을 때 소리. 기본: SFX_Door_Close
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double|Sound")
	TObjectPtr<USoundBase> DoorCloseSound;

	// 거리 감쇠. 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Double|Sound")
	TObjectPtr<USoundAttenuation> DoorSoundAttenuation;

private:
	// 문짝 각도를 현재 열림 상태에 바로 맞춤 (애니메이션 / 소리 없음)
	void SnapDoorsToState();

	void ApplyDoorAlpha();

	// 0 = 닫힘, 1 = 열림
	float DoorAlpha = 0.f;

	// 마지막으로 반영한 열림 상태 (바뀌면 소리 재생)
	bool bDoorShownOpen = false;
};
