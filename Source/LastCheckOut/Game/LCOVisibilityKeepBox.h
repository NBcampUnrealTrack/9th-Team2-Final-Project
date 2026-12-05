#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOVisibilityKeepBox.generated.h"

class UBoxComponent;

// 바운드 중심이 이 박스 안에 있는 메시와 라이트는 구역 숨김에서 제외한다.
UCLASS()
class LASTCHECKOUT_API ALCOVisibilityKeepBox : public AActor
{
	GENERATED_BODY()

public:
	ALCOVisibilityKeepBox();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Visibility")
	TObjectPtr<UBoxComponent> KeepBox;

	bool IsLocationInside(const FVector& Location) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
