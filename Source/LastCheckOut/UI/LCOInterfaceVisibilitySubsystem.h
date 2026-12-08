#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCOInterfaceVisibilitySubsystem.generated.h"

class IInputProcessor;
class SWidget;
class ULocalPlayer;
class UWidget;

UCLASS()
class LASTCHECKOUT_API ULCOInterfaceVisibilitySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	bool ShouldHideGameplayCursor() const;

private:
	struct FTrackedLayer
	{
		TWeakPtr<SWidget> Host;
		float OriginalOpacity = 1.f;
	};

	void HandleWidgetAdded(UWidget* Widget, ULocalPlayer* Player);
	void HandleWidgetRemoved(UWidget* Widget);

	UFUNCTION()
	void RefreshVisibility();

	TMap<TWeakObjectPtr<UWidget>, FTrackedLayer> GameplayLayers;
	TSet<TWeakObjectPtr<UWidget>> RecoveryMenus;
	TSharedPtr<IInputProcessor> ToggleInputProcessor;
	bool bHidden = false;
};
