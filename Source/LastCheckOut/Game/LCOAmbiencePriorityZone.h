#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOAmbiencePriorityZone.generated.h"

class AAmbientSound;
class UBoxComponent;
class UPrimitiveComponent;

UCLASS()
class LASTCHECKOUT_API ALCOAmbiencePriorityZone : public AActor
{
	GENERATED_BODY()

public:
	ALCOAmbiencePriorityZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Ambience")
	TObjectPtr<UBoxComponent> ZoneBox;

	UPROPERTY(EditInstanceOnly, Category = "LCO|Ambience")
	TArray<TObjectPtr<AAmbientSound>> SuppressedSounds;

	UPROPERTY(EditAnywhere, Category = "LCO|Ambience", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SuppressedVolume = 0.f;

	UPROPERTY(EditAnywhere, Category = "LCO|Ambience", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutSeconds = 2.0f;

	UPROPERTY(EditAnywhere, Category = "LCO|Ambience", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInSeconds = 2.5f;

	// Only breaks ties between equally quiet zones; the lowest volume always wins.
	UPROPERTY(EditAnywhere, Category = "LCO|Ambience")
	int32 Priority = 1;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void RefreshPlayerOverlap(bool bImmediate = false);

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	bool bReady = false;
	bool bPlayerInside = false;
};
