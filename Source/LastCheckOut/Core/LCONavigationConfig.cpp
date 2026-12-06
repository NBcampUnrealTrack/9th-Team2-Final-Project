#include "Core/LCONavigationConfig.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

FKey FLCONavigationConfig::InteractAcceptKey = EKeys::F;

void FLCONavigationConfig::SetInteractAcceptKey(const FKey& Key)
{
	// Mouse buttons continue through pointer events; retain F as the navigation fallback.
	InteractAcceptKey = Key.IsValid() && !Key.IsMouseButton() ? Key : EKeys::F;
}

EUINavigationAction FLCONavigationConfig::GetNavigationActionFromKey(const FKeyEvent& InKeyEvent) const
{
	if (InKeyEvent.GetKey() == InteractAcceptKey)
	{
		if (InKeyEvent.IsRepeat()) return EUINavigationAction::Invalid;
		if (!InKeyEvent.IsControlDown() && !InKeyEvent.IsAltDown() && !InKeyEvent.IsCommandDown()
			&& !IsTextInputFocused(InKeyEvent.GetUserIndex()))
		{
			return EUINavigationAction::Accept;
		}
	}
	return FNavigationConfig::GetNavigationActionFromKey(InKeyEvent);
}

FLCONavigationConfig::FLCONavigationConfig()
{
	// 엔진 기본 표(방향키, 게임패드)는 그대로 두고 WASD만 추가
	KeyEventRules.Emplace(EKeys::W, EUINavigation::Up);
	KeyEventRules.Emplace(EKeys::S, EUINavigation::Down);
	KeyEventRules.Emplace(EKeys::A, EUINavigation::Left);
	KeyEventRules.Emplace(EKeys::D, EUINavigation::Right);
}

EUINavigation FLCONavigationConfig::GetNavigationDirectionFromKey(const FKeyEvent& InKeyEvent) const
{
	if (IsWASDKey(InKeyEvent.GetKey()))
	{
		// Ctrl+A(전체 선택) 등 조합키는 이동으로 쓰지 않음
		if (InKeyEvent.IsControlDown() || InKeyEvent.IsAltDown() || InKeyEvent.IsCommandDown())
		{
			return EUINavigation::Invalid;
		}

		// 글자 입력 칸에서는 글자로 입력되게
		if (IsTextInputFocused(InKeyEvent.GetUserIndex()))
		{
			return EUINavigation::Invalid;
		}
	}

	return FNavigationConfig::GetNavigationDirectionFromKey(InKeyEvent);
}

bool FLCONavigationConfig::IsWASDKey(const FKey& Key)
{
	return Key == EKeys::W || Key == EKeys::A || Key == EKeys::S || Key == EKeys::D;
}

bool FLCONavigationConfig::IsTextInputFocused(uint32 UserIndex)
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}

	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(UserIndex);
	if (!Focused.IsValid())
	{
		return false;
	}

	static const FName EditableTextType(TEXT("SEditableText"));
	static const FName MultiLineEditableTextType(TEXT("SMultiLineEditableText"));
	const FName Type = Focused->GetType();
	return Type == EditableTextType || Type == MultiLineEditableTextType;
}
