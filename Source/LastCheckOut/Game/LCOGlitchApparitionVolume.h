#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/LCOSaveableActor.h"
#include "Game/LCOScareTypes.h"
#include "LCOGlitchApparitionVolume.generated.h"

class UBoxComponent;
class UPostProcessComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USoundBase;
class ULCOViewFocusComponent;

// 공포 연출: 복도 끝에 서 있던 인물이 화면 글리치와 함께 사라짐
// 1) 플레이어가 볼륨에 들어오면 화면이 AppearEffectDuration 동안 흔들리며(Tab 능력과 같은 효과) ApparitionActors가 나타남 (시작할 때 자동으로 숨김)
// 2) 플레이어가 인물을 본 순간부터 VisibleTime 후 글리치 + 노이즈(GlitchMaterial) + 인물 깜빡임 + 잡음 소리
// 3) GlitchDuration 후 인물이 사라지고 글리치 끝
// - GlitchMaterial 파라미터: GlitchAmount(글리치 켜기), NoiseAmount(노이즈), WobbleAmount(사용 안 함, 항상 0)
// - AppearEffectMaterial 파라미터: EffectStrength, ZoomStrength, ScanProgress (M_PP_Sense와 같은 이름)
// - GlitchMaterial: Material Domain = Post Process 인 머티리얼
// - bGlitchOnlyApparition: 형체 메시에 Custom Stencil(GlitchStencilValue)을 켜서 형체 부분에만 글리치
//   (프로젝트 설정 r.CustomDepth = 3 필요, 머티리얼 파라미터 GlitchStencil / GlitchOnlyMask 사용)
// - 한 번만 발생. 발생 여부는 맵 이동 / 세이브 시 유지
// - bFreezeOnSeen: 인물을 본 순간부터 사라질 때까지 이동 / 시점 잠금 + 살짝 줌인 (설정은 ViewFocus 컴포넌트)
// - MonologueKeys: 하단 자막 독백 (UI.csv 키). bMonologueAfterVanish로 본 순간 / 사라진 뒤 선택
// - PlayerStart를 볼륨 안에 두지 말 것 (시작하자마자 발생함)
UCLASS()
class LASTCHECKOUT_API ALCOGlitchApparitionVolume : public AActor, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOGlitchApparitionVolume();

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "LCO|Scare")
	bool HasTriggered() const { return bHasTriggered; }

	// ILCOSaveableActor: 발생 여부 저장·복원 (bIsEnabled = 아직 발생 안 함)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

protected:
	virtual void BeginPlay() override;

	// BP 연출 이벤트

	// 인물이 나타났을 때
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnApparitionShown();

	// 플레이어가 인물을 처음 봤을 때
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnApparitionSeen();

	// 글리치 시작 (GlitchSound 외 추가 연출용)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnGlitchStarted();

	// 글리치 끝, 인물 사라짐
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Scare")
	void OnGlitchFinished();

	// 발동 조건 (비우면 항상)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	FLCOScareCondition Condition;

	// 복도 끝에 나타날 인물 (메시 액터 추천)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Scare")
	TArray<TObjectPtr<AActor>> ApparitionActors;

	// 체크하면 플레이어가 인물을 본 순간부터 시간을 셈. 끄면 나타난 순간부터
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	bool bWaitUntilSeen = true;

	// 화면 가장자리는 본 것으로 치지 않는 여유 각도 (클수록 화면 가운데 쪽에 있어야 본 것으로 판단)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", ClampMax = "40.0", EditCondition = "bWaitUntilSeen"))
	float SeenMargin = 10.f;

	// 본 뒤(또는 나타난 뒤) 글리치까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float VisibleTime = 2.5f;

	// 화면 글리치 포스트 프로세스 머티리얼 (비우면 인물 깜빡임 + 소리만)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UMaterialInterface> GlitchMaterial;

	// 나타날 때 화면 흔들림 머티리얼 (Tab 능력과 같은 M_PP_Sense 추천, 비우면 흔들림 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UMaterialInterface> AppearEffectMaterial;

	// 나타날 때 흔들림 전체 시간 (켜짐 20% → 흔들림 40% → 꺼짐 40%)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.1", Units = "s"))
	float AppearEffectDuration = 1.5f;

	// 나타날 때 흔들림 세기 (머티리얼 EffectStrength 최대값)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0"))
	float AppearEffectStrength = 1.f;

	// 사라질 때 노이즈 세기 (머티리얼 NoiseAmount)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0"))
	float VanishNoiseStrength = 1.f;

	// 체크하면 형체 부분에만 글리치 (끄면 화면 전체)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	bool bGlitchOnlyApparition = true;

	// 형체 메시에 붙일 Custom Stencil 번호 (1~255, 외곽선 등 다른 기능과 겹치지 않는 번호)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "1", ClampMax = "255", EditCondition = "bGlitchOnlyApparition"))
	int32 GlitchStencilValue = 200;

	// 글리치 길이
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.05", Units = "s"))
	float GlitchDuration = 0.6f;

	// 글리치가 켜지고 꺼지는 데 걸리는 시간 (갑자기 켜지면 0)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float GlitchFadeTime = 0.08f;

	// 글리치 중 인물이 깜빡이는 간격 (0 = 깜빡이지 않음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare", meta = (ClampMin = "0.0", Units = "s"))
	float FlickerInterval = 0.05f;

	// 잡음 소리 (2D)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<USoundBase> GlitchSound;

	// 인물을 본 순간부터 사라질 때까지 이동 / 시점 잠금 + 살짝 줌인
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus")
	bool bFreezeOnSeen = true;

	// 띄울 독백 (UI.csv 키, 하단 자막). 비우면 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Monologue")
	TArray<FName> MonologueKeys;

	// 체크하면 인물이 사라진 뒤, 끄면 인물을 본 순간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Monologue")
	bool bMonologueAfterVanish = false;

	// 독백이 뜨기까지 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Monologue", meta = (ClampMin = "0.0", Units = "s"))
	float MonologueDelay = 0.5f;

	// 플레이어 감지 볼륨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 시점 연출 (줌 정도 등은 여기서 조절)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare|Focus")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

	// 화면 전체 글리치 (글리치 중에만 켜짐)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UPostProcessComponent> GlitchPostProcess;

	// 나타날 때 화면 흔들림 (흔들리는 동안만 켜짐)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Scare")
	TObjectPtr<UPostProcessComponent> AppearPostProcess;

private:
	enum class EGlitchPhase : uint8
	{
		Idle,
		Shown,
		Glitching,
		Done
	};

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void ShowApparition();
	void StartGlitch();
	void FinishGlitch();

	// 인물을 본 순간 (잠금 / 독백 시작)
	void HandleSeen();

	void ScheduleMonologue();
	void ShowMonologue();

	FTimerHandle MonologueTimer;

	// 인물 중 하나라도 화면 안에 보이는지
	bool IsAnyApparitionInView() const;

	// 0 = 글리치 없음, 1 = 최대
	void SetGlitchWeight(float Weight);

	// 머티리얼 파라미터 전달 (일렁임 / 글리치 / 노이즈)
	void SetEffectParams(float Wobble, float Glitch, float Noise);

	// 나타날 때 흔들림 시작 / 갱신(끝나면 false) / 정지
	void StartAppearEffect();
	bool UpdateAppearEffect(float DeltaSeconds);
	void StopAppearEffect();

	// 형체 메시의 Custom Depth / Stencil 켜기 (끄면 원래 값으로 복구)
	void SetApparitionStencil(bool bEnable);

	// 글리치 머티리얼 인스턴스 (Stencil 번호 / 형체만 여부 전달)
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlitchMID;

	// 흔들림 머티리얼 인스턴스
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AppearMID;

	// Stencil을 켠 메시와 원래 값 (복구용)
	struct FStencilBackup
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		bool bRenderCustomDepth = false;
		int32 StencilValue = 0;
	};
	TArray<FStencilBackup> StencilBackups;

	EGlitchPhase Phase = EGlitchPhase::Idle;

	bool bHasTriggered = false;
	bool bSeen = false;

	float PhaseElapsed = 0.f;
	float FlickerElapsed = 0.f;
	float AppearElapsed = 0.f;
	bool bAppearEffectActive = false;
	bool bFlickerVisible = true;
};
