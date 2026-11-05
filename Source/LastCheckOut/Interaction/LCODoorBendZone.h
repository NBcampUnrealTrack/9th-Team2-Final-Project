#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCODoorBendZone.generated.h"

class UBoxComponent;
class ALCOOpenableBase;

// 문 앞 구간. 관리인이 이 영역에 들어왔을 때 닫혀 있는 문이 있으면 멈춰서 발로 차 연다. (이미 열려 있으면 그냥 지나간다)
// 문 앞에 놓고 박스 크기를 관리인이 문에 닿을 만큼의 거리에 맞춘다. 너무 크면 문에서 멀리 서서 허공을 찬다.
// (예전에는 이 구간에서 허리를 숙이고 지나갔다)
UCLASS()
class LASTCHECKOUT_API ALCODoorBendZone : public AActor
{
	GENERATED_BODY()

public:
	ALCODoorBendZone();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnZoneBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DoorBend")
	TObjectPtr<UBoxComponent> Zone;

	// 이 구간에서 차서 여는 문. 비워 두면 구간 중심에서 가장 가까운 문(DoorSearchRadius 안)을 쓴다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DoorBend")
	TObjectPtr<ALCOOpenableBase> LinkedDoor;

	// LinkedDoor가 비어 있을 때 문을 찾는 반경(cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DoorBend", meta = (ClampMin = "0.0", Units = "cm"))
	float DoorSearchRadius = 300.f;
};
