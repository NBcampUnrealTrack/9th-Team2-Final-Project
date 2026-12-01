#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCODrawerContainer.h"
#include "LCOKeyholeDrawerContainer.generated.h"

class UStaticMeshComponent;

// 열쇠 구멍이 있는 서랍: 잠긴 서랍을 열쇠로 열면 열쇠 구멍에 꽂힌 열쇠 메시가 보임
// - 서랍 기능(열기 / 닫기 / 창고 UI / 저장)은 ALCODrawerContainer 그대로
// - 열쇠 메시는 서랍 메시(DrawerMeshComponentName)에 붙어 서랍과 같이 움직임
// - 저장 복원: 열쇠로 잠겨 있도록 설정된 서랍이 풀린 상태로 복원되면 열쇠도 보임
// - 잠기지 않은 서랍이면 열쇠는 계속 숨김 (일반 서랍과 같음)
// [BP 설정]
// - KeyMesh: 닫힌 서랍 기준 열쇠 구멍 위치 / 회전으로 배치 (게임에서는 숨김으로 시작)
// - 잠금: bIsLocked = true, RequiredItemID = 열쇠 아이템 ID
//   (여러 칸 가구의 칸이면 레벨에 놓은 가구의 CompartmentItems에서 칸별로 잠금 / 열쇠 지정)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOKeyholeDrawerContainer : public ALCODrawerContainer
{
	GENERATED_BODY()

public:
	ALCOKeyholeDrawerContainer();

	// 열쇠로 잠금이 풀렸으면 열쇠 메시 표시
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;

	// 저장된 잠금 상태에 맞춰 열쇠 메시 표시 / 숨김
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// 열쇠를 꽂았을 때 (소리, 연출 등). 저장 복원 때는 호출되지 않음
	UFUNCTION(BlueprintImplementableEvent, Category = "Container|Drawer|Key")
	void OnKeyInserted(AActor* Interactor);

	// 열쇠 구멍에 꽂힌 열쇠 (충돌 없음)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container|Drawer|Key")
	TObjectPtr<UStaticMeshComponent> KeyMesh;

private:
	void UpdateKeyVisibility();

	// 열쇠로 잠금을 풀었는지 (열쇠 메시 표시 여부)
	bool bKeyInserted = false;
};
