#pragma once

#include "CoreMinimal.h"
#include "Tickable.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCOSenseUISubsystem.generated.h"

class ALCOPlayerCharacter;
class APawn;
class APlayerController;
class UCameraComponent;
class UInputAction;
class ULCOSenseWidget;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWorld;

UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOSenseUISubsystem : public ULocalPlayerSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	ULCOSenseUISubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;

	UFUNCTION(BlueprintPure, Category = "LCO|SenseUI")
	ULCOSenseWidget* GetSenseWidget() const { return SenseWidget; }

	// 사진을 찍는 동안(스크린샷 한 프레임) 직감 화면 효과(회색 시야 / 파동)를 끔 → 사진은 평소 시야로 남음
	void SetPhotoCaptureSuppressed(bool bSuppressed);

private:
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	void TryCreateSenseUI(APlayerController* PlayerController);
	void CleanupSenseUI();

	void BindToPlayerController(APlayerController* PlayerController);
	void UnbindFromPlayerController();
	void BindToPawn(APawn* Pawn);
	void UnbindFromCharacter();

	bool BindSenseInput(APlayerController* PlayerController);
	void UnbindSenseInput();
	void ScheduleSenseInputBindRetry();
	void HandleSenseInputBindRetry();
	void HandleSenseInputStarted();
	void HandleSenseInputReleased();
	void RefreshHoldStateNextTick();

	UFUNCTION()
	void HandleSenseUsed(bool bSuccess);
	UFUNCTION()
	void HandleSenseWaveFinished(bool bRevealedTarget);

	void StartSensePostProcessEffect();
	void UpdateSensePostProcessEffect(float DeltaTime);
	void UpdateSenseRevealGrading(float DeltaTime);
	void RestoreSenseRevealGrading();
	void EnsureSensePostProcess(APlayerController* PlayerController);
	void CleanupSensePostProcess();
	UCameraComponent* FindActiveCameraComponent(APlayerController* PlayerController) const;
	void RemoveSensePostProcessBlendable();
	void SetSensePostProcessBlendableWeight(float Weight);
	void SetSensePostProcessStrength(float Strength);
	void SetSensePostProcessZoomStrength(float Strength);

	bool ShouldCreateForWorld(const UWorld* World) const;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI")
	TSoftClassPtr<ULCOSenseWidget> SenseWidgetClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI")
	TSoftObjectPtr<UInputAction> SenseInputAction;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI")
	TArray<FName> ExcludedMapNames;

	// 감지할 대상이 없을 때의 독백 키 (UI.csv).
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|Monologue")
	FName SenseFailMonologueKey = TEXT("MONOLOGUE_SENSE_FAIL");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI")
	int32 ViewportZOrder = 4;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	TSoftObjectPtr<UMaterialInterface> SensePostProcessMaterial;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	TSoftObjectPtr<UMaterialInterface> QuietWavePostProcessMaterial;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	FName EffectStrengthParameterName = TEXT("EffectStrength");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	FName ZoomStrengthParameterName = TEXT("ZoomStrength");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	FName ScanOriginParameterName = TEXT("ScanOrigin");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess")
	FName ScanProgressParameterName = TEXT("ScanProgress");

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.0"))
	float EffectMaxStrength = 1.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.01"))
	float EffectDuration = 4.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.0"))
	float EffectEnterTime = 0.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.0"))
	float EffectWaveTime = 1.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.0"))
	float EffectWaveAmplitudeRatio = 0.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|SenseUI|PostProcess", meta = (ClampMin = "0.01"))
	float ScanDuration = 2.f;

	float ActiveScanDuration = 2.f;

	UPROPERTY(Transient)
	TObjectPtr<ULCOSenseWidget> SenseWidget;

	UPROPERTY(Transient)
	TWeakObjectPtr<UCameraComponent> SensePostProcessCameraComponent;

	TWeakObjectPtr<UCameraComponent> SenseRevealGradingCamera;
	float RevealDesaturation = 0.f;

	// 사진 촬영 프레임 동안 효과 끄기
	bool bPhotoCaptureSuppressed = false;
	double PhotoSuppressUntil = 0.0;
	void ApplyPhotoCaptureSuppression();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SenseRevealGradingMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SensePostProcessMID;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> BoundPlayerController;

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCOPlayerCharacter> BoundCharacter;

	uint32 SenseStartedBindingHandle = 0;
	uint32 SenseCompletedBindingHandle = 0;
	uint32 SenseCanceledBindingHandle = 0;
	FTimerHandle SenseInputBindRetryTimer;

	float EffectElapsedTime = 0.f;
	float EffectStartStrength = 0.f;
	float ZoomStartStrength = 0.f;
	float CurrentEffectStrength = 0.f;
	float CurrentZoomStrength = 0.f;
	bool bSenseEffectActive = false;
	bool bUsingQuietWave = false;
};
