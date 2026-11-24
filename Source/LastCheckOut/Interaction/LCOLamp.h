#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOSwitch.h"
#include "LCOLamp.generated.h"

class ULCOInteractComponent;
class UPointLightComponent;
class UMaterialInterface;

// 램프: F로 불 켜기 / 끄기 (LCOSwitch 상속 → 켜짐 상태 저장, 문구, 딸깍 소리, 퍼즐 / 문 연결 그대로 사용)
// - BP에서는 Body의 Static Mesh와 Light 위치 / 밝기 / 색만 지정하면 됨
// - 이 액터의 모든 Light 컴포넌트를 같이 켜고 끔 (스포트라이트 등을 BP에서 추가해도 됨)
// - 전구 발광: LightOnMaterial / LightOffMaterial을 지정하면 Body의 BulbMaterialIndex 슬롯을 바꿈 (비우면 안 바꿈)
// - 시작 상태: Is On (켜진 채로 시작하려면 체크)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOLamp : public ALCOSwitch
{
	GENERATED_BODY()

public:
	ALCOLamp();

	// ILCOSaveableActor
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 컴포넌트 ----------

	// 상호작용 + 외곽선. Static Mesh를 BP에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<ULCOInteractComponent> Body;

	// 기본 조명 (전구 위치로 옮겨서 사용)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UPointLightComponent> Light;

	// ---------- 설정값 ----------

	// 켜졌을 때 전구 머티리얼 (발광). 비우면 머티리얼을 바꾸지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lamp|Bulb")
	TObjectPtr<UMaterialInterface> LightOnMaterial;

	// 꺼졌을 때 전구 머티리얼. 비우면 머티리얼을 바꾸지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lamp|Bulb")
	TObjectPtr<UMaterialInterface> LightOffMaterial;

	// Body에서 전구에 해당하는 머티리얼 슬롯 번호
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lamp|Bulb", meta = (ClampMin = "0"))
	int32 BulbMaterialIndex = 0;

private:
	UFUNCTION()
	void HandleSwitchChanged(ALCOSwitch* Switch, bool bNewIsOn);

	// 켜짐 상태에 맞춰 조명 / 전구 머티리얼 적용
	void ApplyLightState();
};
