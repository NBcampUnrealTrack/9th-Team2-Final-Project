#include "UI/LCOInterfaceVisibilitySubsystem.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "UI/LCOMainMenuWidget.h"
#include "UI/LCOPauseMenuWidget.h"
#include "UI/LCOSaveSlotsWidget.h"
#include "UI/LCOTeamIntroWidget.h"
#include "UI/Settings/LCOSettingsWidget.h"
#include "Widgets/SViewport.h"

namespace
{
	bool IsRecoveryMenu(const UWidget& Widget)
	{
		return Widget.IsA<ULCOMainMenuWidget>() || Widget.IsA<ULCOTeamIntroWidget>()
			|| Widget.IsA<ULCOPauseMenuWidget>() || Widget.IsA<ULCOSettingsWidget>()
			|| Widget.IsA<ULCOSaveSlotsWidget>();
	}

	class FLCOInterfaceToggleInput final : public IInputProcessor
	{
	public:
		explicit FLCOInterfaceToggleInput(UGameInstance* InGameInstance) : GameInstance(InGameInstance) {}

		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
		{
			if (Event.GetKey() != EKeys::F10 || Event.IsAltDown() || Event.IsControlDown() || Event.IsCommandDown()) return false;

			const UGameInstance* GI = GameInstance.Get();
			const UGameViewportClient* Client = GI ? GI->GetGameViewportClient() : nullptr;
			const TSharedPtr<SViewport> Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
			const TSharedPtr<SWidget> Focused = App.GetUserFocusedWidget(Event.GetUserIndex());
			FWidgetPath FocusPath;
			if (!Viewport || !Focused || !App.GeneratePathToWidgetUnchecked(Focused.ToSharedRef(), FocusPath)
				|| !FocusPath.ContainsWidget(Viewport.Get()))
			{
				return false;
			}
			if (!Event.IsRepeat())
			{
				if (ULCOGameSettingsSubsystem* Settings = GI->GetSubsystem<ULCOGameSettingsSubsystem>())
				{
					Settings->SetGameplayUIHidden(!Settings->IsGameplayUIHidden());
				}
			}
			return true;
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("LCOInterfaceToggle"); }

	private:
		TWeakObjectPtr<UGameInstance> GameInstance;
	};
}

void ULCOInterfaceVisibilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ULCOGameSettingsSubsystem* Settings = Collection.InitializeDependency<ULCOGameSettingsSubsystem>();
	if (Settings)
	{
		Settings->OnSettingsChanged.AddUniqueDynamic(this, &ThisClass::RefreshVisibility);
		RefreshVisibility();
	}
	if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
	{
		Viewport->OnWidgetAdded.AddUObject(this, &ThisClass::HandleWidgetAdded);
		Viewport->OnWidgetRemoved.AddUObject(this, &ThisClass::HandleWidgetRemoved);
	}
	if (FSlateApplication::IsInitialized())
	{
		ToggleInputProcessor = MakeShared<FLCOInterfaceToggleInput>(GetGameInstance());
		FSlateApplication::Get().RegisterInputPreProcessor(ToggleInputProcessor);
	}
}

void ULCOInterfaceVisibilitySubsystem::Deinitialize()
{
	if (FSlateApplication::IsInitialized() && ToggleInputProcessor)
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(ToggleInputProcessor);
	}
	ToggleInputProcessor.Reset();

	if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
	{
		Viewport->OnWidgetAdded.RemoveAll(this);
		Viewport->OnWidgetRemoved.RemoveAll(this);
	}
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnSettingsChanged.RemoveDynamic(this, &ThisClass::RefreshVisibility);
	}
	for (const auto& Pair : GameplayLayers)
	{
		if (const TSharedPtr<SWidget> Host = Pair.Value.Host.Pin())
		{
			Host->SetRenderOpacity(Pair.Value.OriginalOpacity);
		}
	}
	GameplayLayers.Reset();
	RecoveryMenus.Reset();
	Super::Deinitialize();
}

void ULCOInterfaceVisibilitySubsystem::HandleWidgetAdded(UWidget* Widget, ULocalPlayer* Player)
{
	const UWorld* World = Widget ? Widget->GetWorld() : nullptr;
	if (!World || World->GetGameInstance() != GetGameInstance()) return;

	if (IsRecoveryMenu(*Widget))
	{
		RecoveryMenus.Add(Widget);
		return;
	}

	const TSharedPtr<SWidget> SlateWidget = Widget->GetCachedWidget();
	const TSharedPtr<SWidget> Host = SlateWidget ? SlateWidget->GetParentWidget() : nullptr;
	if (!Host) return;

	// The viewport host is independent of the widget's animations and visibility bindings.
	GameplayLayers.Add(Widget, FTrackedLayer{ Host, Host->GetRenderOpacity() });
	if (bHidden) Host->SetRenderOpacity(0.f);
}

void ULCOInterfaceVisibilitySubsystem::HandleWidgetRemoved(UWidget* Widget)
{
	RecoveryMenus.Remove(Widget);
	FTrackedLayer Layer;
	if (GameplayLayers.RemoveAndCopyValue(Widget, Layer))
	{
		if (const TSharedPtr<SWidget> Host = Layer.Host.Pin())
		{
			Host->SetRenderOpacity(Layer.OriginalOpacity);
		}
	}
}

void ULCOInterfaceVisibilitySubsystem::RefreshVisibility()
{
	const ULCOGameSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>();
	const bool bHide = Settings && Settings->IsGameplayUIHidden();
	if (bHidden == bHide) return;
	bHidden = bHide;

	for (auto It = GameplayLayers.CreateIterator(); It; ++It)
	{
		if (const TSharedPtr<SWidget> Host = It.Value().Host.Pin(); It.Key().IsValid() && Host)
		{
			Host->SetRenderOpacity(bHidden ? 0.f : It.Value().OriginalOpacity);
		}
		else It.RemoveCurrent();
	}
}

bool ULCOInterfaceVisibilitySubsystem::ShouldHideGameplayCursor() const
{
	if (!bHidden) return false;
	for (const TWeakObjectPtr<UWidget>& Menu : RecoveryMenus)
	{
		if (const UUserWidget* Widget = Cast<UUserWidget>(Menu.Get()); Widget && Widget->IsInViewport() && Widget->IsVisible())
		{
			return false;
		}
	}
	return true;
}
