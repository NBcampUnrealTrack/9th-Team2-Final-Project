#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOSenseComponent.generated.h"

class UPrimitiveComponent;
class ULCOCameraCapturePointComponent;
class USoundBase;
class USoundAttenuation;
class UMaterialInstanceDynamic;

enum class ELCOSenseOutlineKind : uint8
{
	None,
	Consumable,
	SpecialItem,
	InspectSpot,
	Evidence
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOSenseChargesChanged, int32, CurrentCharges, int32, MaxCharges);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOSenseUsed, bool, bSuccess);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOSenseWaveFinished, bool, bRevealedTarget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOSenseDenied, bool, bNoCharges);

/**
 * 직감(감각) 능력 컴포넌트 (ALCOPlayerCharacter에서 분리)
 * - 사용 횟수, 홀드(Tab) 타이머, 사용 조건, 발동, 거부 처리, 효과음, 이벤트
 * - 입력 연결과 FOV 줌 연출은 캐릭터가 담당하고, 캐릭터는 BeginSenseHold / CancelSenseHold만 호출
 * - 플레이어 발밑에서 퍼지는 파동으로 소모품과 증거를 강조한다.
 * - 스태미나 조건: 소유 액터의 ULCOStaminaComponent가 "기본 최대치" 이상일 때 사용 가능, 사용 시 기본 최대치만큼 소모
 */
UCLASS(ClassGroup = (LCO), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOSenseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOSenseComponent();

	// ---------- 사용 횟수 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	int32 GetCurrentSenseCharges() const { return CurrentSenseCharges; }

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	int32 GetMaxSenseCharges() const { return MaxSenseCharges; }

	// 사용 횟수 회복 (최대 횟수 초과 불가). 세이브 시 전체 회복은 GetMaxSenseCharges()를 넘기면 됨
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void RestoreSenseCharges(int32 Amount);

	// 사용 횟수를 정확한 값으로 설정 (0 ~ 최대 횟수로 보정). 맵 이동 / 이어하기 복원용
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void SetSenseCharges(int32 NewCharges);
	float GetRechargeTimeRemaining() const;
	void RestoreRechargeTime(float RemainingTime);

	FVector GetScanOrigin() const { return ScanOrigin; }
	float GetScanRadius() const { return SenseScanRadius; }
	float GetScanDuration() const { return SenseScanDuration; }
	float GetSenseHoldTime() const { return SenseHoldTime; }
	float GetSenseRevealDuration() const { return SenseRevealDuration; }
	float GetSenseRechargeInterval() const { return SenseRechargeInterval; }
	bool HasRevealedTargets() const { return !RevealedPrimitives.IsEmpty() || !RevealedPhotoPoints.IsEmpty(); }
	bool HasRevealedTargetsInHold() const;
	void SetPracticeTarget(AActor* Target) { PracticeTarget = Target; }
	float GetRevealFadeDuration() const { return FMath::Max(SenseRevealFadeDuration, 0.1f); }
	float GetRevealOpacity(double HoldUntil) const;

	const TMap<TWeakObjectPtr<ULCOCameraCapturePointComponent>, double>& GetRevealedPhotoPoints() const
	{
		return RevealedPhotoPoints;
	}

	// 감각 파동이 대상에 닿은 순간의 파문 (UI가 화면에 그림)
	struct FSenseDetectPing
	{
		FVector Location = FVector::ZeroVector;
		ELCOSenseOutlineKind Kind = ELCOSenseOutlineKind::None;
		double StartTime = 0.0;
	};
	const TArray<FSenseDetectPing>& GetDetectPings() const { return DetectPings; }
	float GetDetectPingDuration() const { return FMath::Max(SenseDetectPingDuration, 0.05f); }
	bool HasActiveDetectPings() const;

	// 외곽선 색 (M_PP_Outline의 Custom 노드 tint와 같은 값으로 유지)
	static FLinearColor GetSenseKindColor(ELCOSenseOutlineKind Kind);

	// ---------- 사용 ----------

	// 지금 사용할 수 있는지 (남은 횟수 1 이상 + 스태미나가 기본 최대치 이상). UI 아이콘 활성화 등
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool CanUseSense() const;

	// Tab 홀드 중인지
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool IsSenseHolding() const;

	// 홀드 진행도 0 ~ 1 (게이지 UI / FOV 줌용, 홀드 중이 아니면 0)
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	float GetSenseHoldProgress() const;

	// 홀드 시작 (캐릭터 입력에서 호출). 사용할 수 없으면 거부 처리. 메뉴 / 숨기 등 행동 막힘 판단은 호출하는 쪽에서
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void BeginSenseHold();

	// 홀드 취소 (키를 뗐을 때 / 숨을 때). 홀드 중이 아니면 아무것도 안 함
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void CancelSenseHold();

	// ---------- 이벤트 ----------

	// 사용 횟수가 바뀔 때 (UI 갱신용)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Sense")
	FOnLCOSenseChargesChanged OnSenseChargesChanged;

	// 감각을 사용했을 때 (true: 강조할 대상이 있음, false: 대상 없음). 의심도 등 후속 처리는 구독해서 처리
	UPROPERTY(BlueprintAssignable, Category = "LCO|Sense")
	FOnLCOSenseUsed OnSenseUsed;

	FOnLCOSenseWaveFinished OnSenseWaveFinished;

	// Tab을 눌렀지만 쓸 수 없을 때 (true: 횟수 0, false: 스태미나 부족). 메뉴 / 숨기 등으로 막힌 경우는 호출 안 됨
	UPROPERTY(BlueprintAssignable, Category = "LCO|Sense")
	FOnLCOSenseDenied OnSenseDenied;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 설정 ----------

	// 최대 사용 횟수
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0"))
	int32 MaxSenseCharges = 3;

	// 이 시간(초) 동안 누르고 있어야 발동
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1"))
	float SenseHoldTime = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "1.0", Units = "s"))
	float SenseRechargeInterval = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1", Units = "s"))
	float SenseRevealDuration = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1", Units = "s"))
	float SenseRevealFadeDuration = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "1.0", Units = "cm"))
	float SenseScanRadius = 1440.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1", Units = "s"))
	float SenseScanDuration = 2.4f;

	// 감각이 실제로 발동될 때 사운드 (비어 있으면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundBase> SenseActivateSound;

	// 쓸 수 없을 때 사운드 (비어 있으면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundBase> SenseDeniedSound;

	// 파동이 대상에 닿을 때마다 그 위치에서 재생 (3D, 거리 감쇠, 여러 개면 겹쳐서 섞임)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundBase> SenseDetectSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundAttenuation> SenseDetectAttenuation;

	// 감지음 볼륨 배율
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound", meta = (ClampMin = "0.0"))
	float SenseDetectVolume = 0.28f;

	// 외곽선 맥동 (드러난 대상의 외곽선 밝기가 이 주기로 숨쉬듯 변함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1", Units = "s"))
	float SenseOutlinePulsePeriod = 1.2f;

	// 맥동 때 가장 어두울 때의 밝기 비율 (1이면 맥동 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SenseOutlinePulseMin = 0.3f;

	// 맥동 때 외곽선 굵기 최대 배율 (M_PP_Outline의 OutlineWidth에 곱함, 1이면 굵기 맥동 없음)
	// 굵기 값은 일반 상호작용 외곽선과 공유하므로 감각 외곽선이 보이는 동안만 맥동하고 끝나면 원래대로 돌아옴
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "1.0"))
	float SenseOutlineWidthPulseMax = 1.75f;

	// 감지음 피치 랜덤 범위 (겹칠 때 덜 단조롭게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound", meta = (ClampMin = "0.1"))
	float SenseDetectPitchMin = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound", meta = (ClampMin = "0.1"))
	float SenseDetectPitchMax = 1.08f;

	// 감지 파문이 퍼지는 시간(초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.05", Units = "s"))
	float SenseDetectPingDuration = 1.5f;

	// 거부 사운드 최소 재생 간격(초). 연타 시 겹침 방지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound", meta = (ClampMin = "0.0"))
	float SenseDeniedSoundInterval = 0.5f;

	// 스태미나가 다 안 찼을 때 독백 키 (UI.csv). 횟수 0일 때는 독백 없이 HUD 강조만
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Monologue")
	FName SenseNotReadyMonologueKey = TEXT("MONOLOGUE_SENSE_NOT_READY");

private:
	// 홀드 완료 시 호출. 조건 재확인 후 자원 소모 + 성공 판정
	void ActivateSense();
	void UpdateRechargeTimer();
	void RechargeOneSenseCharge();
	bool StartSenseWave();
	void UpdateSenseWave();
	bool AddSenseOutline(AActor& Actor, double HoldUntil, ELCOSenseOutlineKind Kind, UPrimitiveComponent* RequiredVolume = nullptr);
	void ClearSenseHighlights();

	// 포스트 프로세스 볼륨의 외곽선 머티리얼(MI_PP_Outline)을 런타임 MID로 바꿔 두고 굵기를 맥동시킴
	void UpdateOutlineWidthPulse(float WidthScale);
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> OutlineMIDs;
	TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, float> OutlineBaseWidths;
	TWeakObjectPtr<UWorld> OutlineMIDWorld;

	// 대상이 감지된 순간: 그 위치에서 감지음 + 화면 파문
	void NotifySenseDetected(const AActor& Actor, ELCOSenseOutlineKind Kind, const USceneComponent* AtComponent = nullptr);

	// 쓸 수 없을 때 거부 사운드 + 독백 + OnSenseDenied 브로드캐스트
	void NotifySenseDenied();

	// 현재 스태미나 / 감각 기준 스태미나 (최대 스태미나 버프를 뺀 기본 최대치)
	int32 GetCurrentStamina() const;
	int32 GetRequiredStamina() const;

	FTimerHandle SenseHoldTimer;
	FTimerHandle SenseRechargeTimer;
	FTimerHandle SenseRevealTimer;
	struct FSenseWaveTarget
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<ULCOCameraCapturePointComponent> PhotoPoint;
		double RevealTime = 0.0;
		bool bIsPhoto = false;
		TWeakObjectPtr<UPrimitiveComponent> RequiredVolume;
	};

	FVector ScanOrigin = FVector::ZeroVector;
	TWeakObjectPtr<AActor> PracticeTarget;
	TArray<FSenseWaveTarget> PendingSenseTargets;
	bool bSenseWaveAwaitingResult = false;
	bool bSenseWaveRevealedTarget = false;
	struct FRevealedPrimitive
	{
		double HoldUntil = 0.0;
		ELCOSenseOutlineKind Kind = ELCOSenseOutlineKind::None;
		TWeakObjectPtr<UPrimitiveComponent> RequiredVolume;
	};
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FRevealedPrimitive> RevealedPrimitives;
	TMap<TWeakObjectPtr<ULCOCameraCapturePointComponent>, double> RevealedPhotoPoints;
	TArray<FSenseDetectPing> DetectPings;

	int32 CurrentSenseCharges = 0;

	// 마지막 거부 사운드 재생 시각 (FPlatformTime::Seconds)
	double LastSenseDeniedSoundTime = -1.0e9;
};
