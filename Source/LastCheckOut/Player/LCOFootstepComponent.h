#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Chaos/ChaosEngineInterface.h"
#include "LCOFootstepComponent.generated.h"

class USoundBase;
class ALCOPlayerCharacter;
class ALCOFootstepSurfaceVolume;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOFootstep, FVector, Location, float, Loudness);

// 플레이어 발소리
// 기본: 애니메이션에서 발(foot_l / foot_r 뼈)이 땅에 닿는 순간마다 발소리 재생 + AI 청각 소음 발생
// 발 뼈를 못 찾으면 이동 거리를 누적해서 일정 거리마다 재생 (걷기 / 달리기 / 웅크리기별 간격과 크기 다름)
// 애님 노티파이에서 PlayFootstep()을 직접 불러도 됨
UCLASS(ClassGroup = (Player), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOFootstepComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 발소리 1회 재생 + AI 소음 발생 (애님 노티파이 등에서 직접 호출 가능)
	UFUNCTION(BlueprintCallable, Category = "LCO|Footstep")
	void PlayFootstep();

	// 지정한 위치(발 위치)에서 발소리 1회 재생 + AI 소음 발생
	void PlayFootstepAt(const FVector& FootLocation);

	// 발소리가 날 때마다 (발자국 이펙트, 사운드 추가 연출 등)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Footstep")
	FOnLCOFootstep OnFootstep;

protected:
	virtual void BeginPlay() override;

	// ---------- 사운드 ----------

	// 재생할 발소리 (비워두면 소리 없이 AI 소음만 발생)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound")
	TObjectPtr<USoundBase> FootstepSound;
	
	// 바닥 종류(Physical Surface)별 발소리. 등록 안 된 바닥은 FootstepSound 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound")
	TMap<TEnumAsByte<EPhysicalSurface>, TObjectPtr<USoundBase>> SurfaceSounds;

	// 발밑 바닥을 찾는 트레이스 길이 (cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound", meta = (ClampMin = "1"))
	float SurfaceTraceDistance = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound", meta = (ClampMin = "0"))
	float WalkVolume = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound", meta = (ClampMin = "0"))
	float SprintVolume = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Sound", meta = (ClampMin = "0"))
	float CrouchVolume = 0.25f;

	// ---------- 발걸음 간격 (cm) ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Step", meta = (ClampMin = "1"))
	float WalkStepDistance = 140.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Step", meta = (ClampMin = "1"))
	float SprintStepDistance = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Step", meta = (ClampMin = "1"))
	float CrouchStepDistance = 90.f;

	// 이 속도 이상일 때만 발걸음 누적 (미세한 미끄러짐 무시)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Step", meta = (ClampMin = "0"))
	float MinStepSpeed = 10.f;

	// ---------- 발이 땅에 닿을 때 (애니메이션 맞춤) ----------

	// 켜면 발 뼈가 땅에 닿는 순간마다 발소리 (끄거나 뼈를 못 찾으면 위의 거리 간격 방식)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot")
	bool bSyncToFootBones = true;

	// 왼발 / 오른발 뼈 이름 (몸 메시 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot")
	FName LeftFootBone = TEXT("foot_l");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot")
	FName RightFootBone = TEXT("foot_r");

	// 발이 이 높이(cm, 지금까지 가장 낮았던 높이 기준)보다 더 올라갔다가
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot", meta = (ClampMin = "0.5"))
	float FootLiftHeight = 6.f;

	// 이 높이(cm) 안으로 내려오면 땅에 닿은 걸로 봄
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot", meta = (ClampMin = "0"))
	float FootPlantHeight = 2.5f;

	// 발소리 사이 최소 간격 (초). 한 발이 두 번 울리는 것 방지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot", meta = (ClampMin = "0"))
	float MinFootstepInterval = 0.20f;

	// 같은 발이 이 시간(초) 안에 또 착지로 잡히면 무시 (달리다 걷기로 바뀔 때 애니메이션이 섞이면서 방금 디딘 발이 살짝 떴다 내려와 두 번 울리는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Foot", meta = (ClampMin = "0"))
	float SameFootMinInterval = 0.45f;

	// ---------- AI 소음 ----------

	// 소음 크기 0 ~ 1
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0", ClampMax = "1"))
	float WalkLoudness = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0", ClampMax = "1"))
	float SprintLoudness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0", ClampMax = "1"))
	float CrouchLoudness = 0.1f;

	// 소음이 들리는 최대 거리 (cm, 0이면 AI 청각 설정 거리 사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0"))
	float WalkNoiseRange = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0"))
	float SprintNoiseRange = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise", meta = (ClampMin = "0"))
	float CrouchNoiseRange = 200.f;

	// AI가 소음 종류를 구분할 때 쓰는 태그
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Noise")
	FName NoiseTag = TEXT("Footstep");

	// 소음 범위를 화면에 표시 (테스트용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Debug")
	bool bDrawDebugNoise = false;

private:
	// 현재 상태(걷기 / 달리기 / 웅크리기)에 맞는 설정값
	void GetCurrentSettings(float& OutStepDistance, float& OutVolume, float& OutLoudness, float& OutRange) const;
	// 발밑 바닥 종류에 맞는 발소리 (없으면 FootstepSound)
	USoundBase* FindSurfaceSound(const FVector& FootLocation) const;
	// 캐릭터가 들어가 있는 발소리 볼륨 중 우선순위가 가장 높은 것 (없으면 nullptr)
	const ALCOFootstepSurfaceVolume* FindSurfaceVolume() const;
	UPROPERTY(Transient)
	TObjectPtr<ALCOPlayerCharacter> Character;

	float DistanceSinceLastStep = 0.f;

	// 발 하나의 상태 (땅에 닿음 감지용)
	struct FFootState
	{
		float LowestHeight = TNumericLimits<float>::Max();
		float PrevHeight = 0.f;
		bool bLifted = false;
		bool bDescending = false;
		bool bInitialized = false;
	};
	FFootState FootStates[2];
	float TimeSinceLastFootstep = 100.f;
	// 마지막으로 발소리를 낸 발 (0 왼발, 1 오른발, INDEX_NONE 없음)
	int32 LastPlantedFootIndex = INDEX_NONE;

	// 발 뼈 높이로 땅에 닿는 순간을 찾아 발소리 재생. 발 뼈가 없으면 false (거리 방식으로 대체)
	bool UpdateFootPlants(float DeltaTime);
};