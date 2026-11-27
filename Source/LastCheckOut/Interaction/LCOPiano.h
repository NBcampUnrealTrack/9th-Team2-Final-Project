#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "LCOPiano.generated.h"

class ULCOInteractComponent;
class USoundBase;
class USoundAttenuation;
class UAudioComponent;

// 피아노: 상호작용할 때마다 건반을 내려친 굉음 재생 (상태 없음, 저장 안 함)
// - BP에서는 Body의 Static Mesh만 지정하면 됨. 소리 기본값: SFX_Piano_Slam
// - 연타하면 소리가 겹쳐 재생됨 (bStopPreviousSound = true면 이전 소리를 끊고 새로 재생)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPiano : public AActor, public ILCOInteractionReceiver
{
	GENERATED_BODY()

public:
	ALCOPiano();

	// ILCOInteractionReceiver
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 굉음 재생 (상호작용 외에 연출에서 직접 호출 가능)
	UFUNCTION(BlueprintCallable, Category = "Piano")
	void Slam();

protected:
	// 소리를 낼 때 (BP 연출: 카메라 흔들림, 놀람 반응 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "Piano")
	void OnSlammed(AActor* Interactor);

	// ---------- 컴포넌트 ----------

	// 상호작용 + 외곽선. Static Mesh를 BP에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Piano")
	TObjectPtr<ULCOInteractComponent> Body;

	// ---------- 설정값 ----------

	// 재생할 소리. 기본: SFX_Piano_Slam
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Sound")
	TObjectPtr<USoundBase> SlamSound;

	// 거리 감쇠. 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Sound", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	// 칠 때마다 음높이를 조금씩 다르게 (0이면 항상 같음. 0.05 = ±5%)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Sound", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float PitchVariation = 0.05f;

	// 새로 칠 때 이전 소리를 끊을지 (false: 겹쳐 재생)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Sound")
	bool bStopPreviousSound = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piano|Prompt")
	FText SlamPrompt;

private:
	void SlamInternal(AActor* Interactor);

	// bStopPreviousSound용 마지막 재생 소리
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LastAudio;
};
