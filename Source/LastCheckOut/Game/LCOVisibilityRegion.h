#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOVisibilityRegion.generated.h"

class UBoxComponent;
class APawn;

// 렌더링만 제어하는 구역. 이웃 연결은 방향성이 있으므로 양방향이면 양쪽에 지정한다.
UCLASS()
class LASTCHECKOUT_API ALCOVisibilityRegion : public AActor
{
	GENERATED_BODY()

public:
	ALCOVisibilityRegion();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Visibility")
	TObjectPtr<UBoxComponent> RegionBox;

	UPROPERTY(EditInstanceOnly, Category = "LCO|Visibility")
	TArray<TObjectPtr<ALCOVisibilityRegion>> VisibleNeighbors;

	UPROPERTY(EditInstanceOnly, Category = "LCO|Visibility")
	bool bAlwaysVisible = false;

	UPROPERTY(EditInstanceOnly, Category = "LCO|Visibility")
	bool bShowAllWhenInside = false;

	// 월드 cm 기준. 이 여유를 넘겨 박스 밖으로 뻗는 컴포넌트는 모든 구역에서 제외한다.
	UPROPERTY(EditInstanceOnly, Category = "LCO|Visibility", meta = (ClampMin = "0.0", Units = "cm"))
	float BoundsOverflowAllowance = 50.f;

	bool IsLocationInside(const FVector& Location) const;
	bool ContainsComponentBounds(const FBoxSphereBounds& Bounds) const;
	bool OverlapsPlayer(const APawn* Pawn) const;

#if WITH_EDITOR
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void Tick(float DeltaSeconds) override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
