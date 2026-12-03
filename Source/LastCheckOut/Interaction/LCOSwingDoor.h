#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOOpenableBase.h"
#include "LCOSwingDoor.generated.h"

class ULCOInteractComponent;
class USoundBase;
class USoundAttenuation;

// 창고 UI 없이 여닫기만 하는 가구 문 (옷장 / 캐비닛 문짝)
// - 상호작용 → 문이 경첩(Hinge) 기준으로 열리고, 다시 상호작용하면 닫힘
// - 안에 든 물건은 레벨에 필드 아이템(ALCOFieldItem)을 직접 놓아서 표현 → 문을 열면 플레이어가 바로 조준해서 주울 수 있음
//   (닫힌 문이 Visibility 트레이스를 막으므로 닫혀 있을 땐 안쪽 아이템이 잡히지 않음. 본체 메시는 Visibility를 Ignore로 둘 것)
// - 열림 / 잠금 상태는 부모(ALCOOpenableBase)가 저장·복원. 필드 아이템은 각자 저장됨
// - 창고 UI로 아이템을 꺼내는 문은 ALCOSwingDoorContainer 사용
// [BP 설정]
// - Hinge: 문이 도는 축 위치 (문 바깥면의 경첩 쪽 모서리)
// - Door: 문 메시. Hinge 기준 위치로 배치 (Hinge의 Yaw만 회전)
// - 여러 짝짜리 가구는 본체 BP(LCOCompartmentFurniture)에 이 BP를 Child Actor로 여러 개 붙임
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOSwingDoor : public ALCOOpenableBase
{
	GENERATED_BODY()

public:
	ALCOSwingDoor();

	virtual void Tick(float DeltaSeconds) override;

	// 저장된 열림 상태로 문 각도를 애니메이션 없이 맞춤
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// ---------- 컴포넌트 ----------

	// 문이 도는 축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SwingDoor")
	TObjectPtr<USceneComponent> Hinge;

	// 문 (상호작용 + 외곽선). Static Mesh를 BP에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SwingDoor")
	TObjectPtr<ULCOInteractComponent> Door;

	// ---------- 설정값 ----------

	// 열렸을 때 Hinge의 Yaw (도). 부호로 여는 방향을 정함
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SwingDoor")
	float OpenYaw = -100.f;

	// 문이 끝까지 열리는 / 닫히는 시간(초). 시작과 끝이 완만한 곡선(EaseInOut)으로 움직임
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SwingDoor", meta = (ClampMin = "0.01", Units = "s"))
	float SwingDuration = 0.6f;

	// 열 때 소리. 기본: SFX_Door_Open
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SwingDoor|Sound")
	TObjectPtr<USoundBase> DoorOpenSound;

	// 닫을 때 소리. 기본: SFX_Door_Close
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SwingDoor|Sound")
	TObjectPtr<USoundBase> DoorCloseSound;

	// 거리 감쇠. 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SwingDoor|Sound")
	TObjectPtr<USoundAttenuation> DoorSoundAttenuation;

private:
	// 문 각도를 현재 열림 상태에 바로 맞춤 (애니메이션 / 소리 없음)
	void SnapDoorToState();

	void ApplyDoorAlpha();

	// 0 = 닫힘, 1 = 열림
	float DoorAlpha = 0.f;

	// 마지막으로 반영한 열림 상태 (바뀌면 소리 재생)
	bool bDoorShownOpen = false;
};
