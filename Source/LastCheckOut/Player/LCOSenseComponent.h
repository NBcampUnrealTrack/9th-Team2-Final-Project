#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOSenseComponent.generated.h"

class UPrimitiveComponent;
class ULCOCameraCapturePointComponent;
class USoundBase;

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
	float SenseScanRadius = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense", meta = (ClampMin = "0.1", Units = "s"))
	float SenseScanDuration = 2.f;

	// 감각이 실제로 발동될 때 사운드 (비어 있으면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundBase> SenseActivateSound;

	// 쓸 수 없을 때 사운드 (비어 있으면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sense|Sound")
	TObjectPtr<USoundBase> SenseDeniedSound;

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

	int32 CurrentSenseCharges = 0;

	// 마지막 거부 사운드 재생 시각 (FPlatformTime::Seconds)
	double LastSenseDeniedSoundTime = -1.0e9;
};
