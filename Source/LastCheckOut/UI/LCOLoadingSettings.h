#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LCOLoadingSettings.generated.h"

/** Project Settings > Game > LCO Loading. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "LCO Loading"))
class LASTCHECKOUT_API ULCOLoadingSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	ULCOLoadingSettings();

	static const ULCOLoadingSettings* Get() { return GetDefault<ULCOLoadingSettings>(); }

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Tips", meta = (ClampMin = "0.3", Units = "s"))
	float TipRotateSeconds = 7.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", Units = "s"))
	float LoadingBGMFadeInSeconds = 0.5f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LoadingBGMVolume = 0.25f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float TravelFadeInSeconds = 0.25f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float MinCoverVisibleSeconds = 1.1f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float ShaderTimeoutSeconds = 20.0f;

	/** Hard limit for all post-load preparation waits, including rendered-frame gates. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float MaxPreparationSeconds = 15.f;

	/** Short map names or long package names that only need a few rendered world frames. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation")
	TArray<FName> MinimalPreparationMaps;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float LevelStreamingTimeoutSeconds = 15.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float ResourceStreamingTimeoutSeconds = 8.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float PSOTimeoutSeconds = 10.0f;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "1"))
	int32 MinRenderedFramesAfterLoad = 45;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0"))
	int32 StreamingWarmupFrames = 10;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "1"))
	int32 StreamingStableFrames = 15;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "1"))
	int32 PostReadySettleFrames = 20;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float PostReadySettleSeconds = 1.5f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation")
	bool bRevealStreamFlush = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float RevealStreamFlushSeconds = 2.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload", meta = (ClampMin = "0.0", Units = "s"))
	float PreloadTimeoutSeconds = 60.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload", meta = (ClampMin = "0.1"))
	float PreloadCollectBudgetMs = 8.0f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload", meta = (ClampMin = "1"))
	int32 PreloadMaxConcurrentRequests = 8;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload", meta = (ClampMin = "0.0", Units = "s"))
	float PreloadEditorCompileWaitSeconds = 3.0f;

	/** Long package names of travel destinations excluded from soft-world traversal. The current target is exempt. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload")
	TArray<FName> PreloadExcludedWorlds;

	/** Expected level-instance package folders. Other soft worlds produce a diagnostic warning only. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Preload")
	TArray<FString> PreloadLevelInstanceFolders;
};
