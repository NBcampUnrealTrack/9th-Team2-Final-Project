#include "UI/LCOUIWidgetLookup.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"

namespace LCOUIWidgetLookup
{
	bool IsWidgetAsset(const UUserWidget* Widget, FName AssetName)
	{
		if (!Widget || AssetName.IsNone())
		{
			return false;
		}

		FString ClassName = Widget->GetClass()->GetName();
		ClassName.RemoveFromEnd(TEXT("_C"));
		return ClassName.Equals(AssetName.ToString(), ESearchCase::IgnoreCase);
	}

	UWidget* FindChildInPlayerWidgets(APlayerController* PlayerController, FName PreferredHudAssetName, FName ChildName)
	{
		if (!PlayerController || ChildName.IsNone())
		{
			return nullptr;
		}

		TArray<UUserWidget*> ExistingWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PlayerController, ExistingWidgets, UUserWidget::StaticClass(), false);

		// 1) 지정한 HUD 안에서
		if (!PreferredHudAssetName.IsNone())
		{
			for (UUserWidget* ExistingWidget : ExistingWidgets)
			{
				if (!IsValid(ExistingWidget) || ExistingWidget->GetOwningPlayer() != PlayerController
					|| !IsWidgetAsset(ExistingWidget, PreferredHudAssetName))
				{
					continue;
				}

				if (UWidget* Found = ExistingWidget->GetWidgetFromName(ChildName))
				{
					return Found;
				}
			}
		}

		// 2) 플레이어가 가진 모든 위젯에서
		for (UUserWidget* ExistingWidget : ExistingWidgets)
		{
			if (!IsValid(ExistingWidget) || ExistingWidget->GetOwningPlayer() != PlayerController)
			{
				continue;
			}

			if (UWidget* Found = ExistingWidget->GetWidgetFromName(ChildName))
			{
				return Found;
			}
		}

		return nullptr;
	}

	UUserWidget* FindFirstPlayerWidgetOfClass(APlayerController* PlayerController, TSubclassOf<UUserWidget> WidgetClass)
	{
		if (!PlayerController || !WidgetClass)
		{
			return nullptr;
		}

		// TopLevelOnly = false: HUD 안에 자식으로 들어 있는 위젯도 포함
		TArray<UUserWidget*> FoundWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PlayerController, FoundWidgets, WidgetClass, false);
		for (UUserWidget* FoundWidget : FoundWidgets)
		{
			if (IsValid(FoundWidget) && FoundWidget->GetOwningPlayer() == PlayerController)
			{
				return FoundWidget;
			}
		}

		return nullptr;
	}
}
