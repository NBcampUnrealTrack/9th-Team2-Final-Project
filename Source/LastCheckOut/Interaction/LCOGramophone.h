#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOSwitch.h"
#include "LCOGramophone.generated.h"

class UAudioComponent;
class ULCOInteractComponent;
class USoundBase;

// 축음기: F로 음악 재생 / 정지 (LCOSwitch 상속 → 켜짐 상태 저장, 문구, 퍼즐 / 문 연결 그대로 사용)
// - BP에서는 Body의 Static Mesh와 Music만 지정하면 됨
// - 켜짐 = 음악 재생 (Fade In), 꺼짐 = 정지 (Fade Out)
// - 저장 복원 / 시작 시 켜져 있으면 음악을 처음부터 재생 (재생 위치는 저장하지 않음)
// - Music은 Looping을 켠 Sound Wave 사용 권장
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOGramophone : public ALCOSwitch
{
	GENERATED_BODY()

public:
	ALCOGramophone();

	// ILCOSaveableActor
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	UFUNCTION(BlueprintPure, Category = "Gramophone")
	bool IsMusicPlaying() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 컴포넌트 ----------

	// 상호작용 + 외곽선. Static Mesh를 BP에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gramophone")
	TObjectPtr<ULCOInteractComponent> Body;

	// 음악 재생 위치 (나팔 쪽으로 옮겨서 사용). Attenuation 기본값: ATT_SFX_Default
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gramophone")
	TObjectPtr<UAudioComponent> MusicAudio;

	// ---------- 설정값 ----------

	// 재생할 음악
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gramophone")
	TObjectPtr<USoundBase> Music;

	// 켤 때 음악이 커지는 시간 (0이면 바로 재생)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gramophone", meta = (ClampMin = "0.0"))
	float FadeInDuration = 1.0f;

	// 끌 때 음악이 작아지는 시간 (0이면 바로 정지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gramophone", meta = (ClampMin = "0.0"))
	float FadeOutDuration = 0.5f;

private:
	UFUNCTION()
	void HandleSwitchChanged(ALCOSwitch* Switch, bool bNewIsOn);

	// 켜짐 상태에 맞춰 음악 재생 / 정지. bFade: 연출(페이드) 사용 여부
	void ApplyMusicState(bool bFade);
};
