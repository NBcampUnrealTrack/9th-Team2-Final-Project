#pragma once

#include "Core/LCOGameSettingsSubsystem.h"

namespace LCOControlHints
{
	inline FText GetConfirmKeyDisplayText(const UObject* WorldContextObject)
	{
		const FKey InteractKey = ULCOGameSettingsSubsystem::GetBoundKeyForWorld(WorldContextObject, TEXT("Interact"), EKeys::F);
		const FText EnterLabel = FText::AsCultureInvariant(TEXT("Enter"));
		if (!InteractKey.IsValid() || InteractKey == EKeys::Enter)
		{
			return EnterLabel;
		}
		return FText::Join(FText::AsCultureInvariant(TEXT(" / ")),
			ULCOGameSettingsSubsystem::GetKeyDisplayTextForWorld(WorldContextObject, InteractKey), EnterLabel);
	}
}
