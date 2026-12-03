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

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", Units = "s"))
	float LoadingBGMFadeInSeconds = 1.5f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LoadingBGMVolume = 0.25f;
};
