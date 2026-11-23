#include "UI/LCONotificationPopupWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName LCOItemAcquiredFormatKey(TEXT("NOTIFICATION_ITEM_ACQUIRED_FORMAT"));
}

ULCONotificationPopupWidget::ULCONotificationPopupWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ItemAcquiredSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Audio/SFX/Switch/SFX_Switch_Click.SFX_Switch_Click")));
}

void ULCONotificationPopupWidget::SetNotificationId(FName InNotificationId)
{
	SetNotebookNotification(InNotificationId, 1, FText::GetEmpty());
}

void ULCONotificationPopupWidget::SetNotebookNotification(FName InNotificationId, int32 InCount, const FText& InKeyHint)
{
	NotificationId = InNotificationId;
	NotificationCount = FMath::Max(1, InCount);
	KeyHint = InKeyHint;
	ItemID = NAME_None;
	bIsItemAcquiredNotification = false;
	SetIcon(nullptr);
	RefreshText();
}

void ULCONotificationPopupWidget::SetItemAcquiredNotification(FName InItemID, UTexture2D* InIcon)
{
	NotificationId = NAME_None;
	NotificationCount = 1;
	KeyHint = FText::GetEmpty();
	ItemID = InItemID;
	bIsItemAcquiredNotification = true;
	SetIcon(InIcon);
	RefreshText();
}

void ULCONotificationPopupWidget::SetIcon(UTexture2D* InIcon)
{
	const ESlateVisibility IconVisibility = InIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;

	if (Img_ItemIcon)
	{
		if (InIcon)
		{
			Img_ItemIcon->SetBrushFromTexture(InIcon, false);
		}
		Img_ItemIcon->SetVisibility(IconVisibility);
	}

	// 테두리가 있으면 테두리째 접어서 빈 칸이 남지 않게
	if (IconFrame)
	{
		IconFrame->SetVisibility(IconVisibility);
	}
}

void ULCONotificationPopupWidget::RefreshText()
{
	if (!TextBlock_Notification)
	{
		return;
	}

	const ULCOLocalizationSubsystem* LocalizationSubsystem = GetLocalizationSubsystem();
	if (bIsItemAcquiredNotification)
	{
		ApplyKeyHint(false);
		TextBlock_Notification->SetText(BuildItemAcquiredText(LocalizationSubsystem));
		return;
	}

	FText Text = BuildNotificationText(LocalizationSubsystem);

	// 키 안내: Txt_KeyHint가 있으면 따로 표시(디자인용), 없으면 문구 뒤에 [키]로 붙임
	const bool bHasKeyHint = !KeyHint.IsEmpty();
	if (bHasKeyHint && Txt_KeyHint)
	{
		ApplyKeyHint(true);
	}
	else
	{
		ApplyKeyHint(false);
		if (bHasKeyHint && !Text.IsEmpty())
		{
			Text = FText::Format(INVTEXT("{0}  [{1}]"), Text, KeyHint);
		}
	}

	TextBlock_Notification->SetText(Text);
}

FText ULCONotificationPopupWidget::BuildNotificationText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const
{
	if (NotificationId.IsNone())
	{
		return FText::GetEmpty();
	}

	if (!LocalizationSubsystem)
	{
		return FText::FromName(NotificationId);
	}

	// 2건 이상: "<키>_MULTI" 형식 ({0} = 개수). 없으면 1건 문구 그대로
	if (NotificationCount > 1)
	{
		const FName MultiKey(*(NotificationId.ToString() + TEXT("_MULTI")));
		const FText MultiFormat = LocalizationSubsystem->GetUIText(MultiKey);
		if (!MultiFormat.IsEmpty() && MultiFormat.ToString() != MultiKey.ToString())
		{
			return FText::Format(MultiFormat, FText::AsNumber(NotificationCount));
		}
	}

	return LocalizationSubsystem->GetUIText(NotificationId);
}

void ULCONotificationPopupWidget::ApplyKeyHint(bool bShow)
{
	const ESlateVisibility KeyVisibility = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;

	if (Txt_KeyHint)
	{
		if (bShow)
		{
			Txt_KeyHint->SetText(KeyHint);
		}
		Txt_KeyHint->SetVisibility(KeyVisibility);
	}

	if (KeyHintFrame)
	{
		KeyHintFrame->SetVisibility(KeyVisibility);
	}
}

void ULCONotificationPopupWidget::StartLifetime(float HoldTime)
{
	HoldDuration = FMath::Max(0.0f, HoldTime);
	PhaseTime = 0.0f;
	Phase = EnterDuration > 0.0f ? EPhase::Enter : EPhase::Hold;

	// 첫 Tick 전에 한 프레임 보이는 것 방지
	ApplyAnimation(Phase == EPhase::Enter ? 0.0f : 1.0f, Phase == EPhase::Enter ? 0.0f : 1.0f);
}

void ULCONotificationPopupWidget::SetStackOpacity(float InStackOpacity)
{
	StackOpacity = FMath::Clamp(InStackOpacity, 0.0f, 1.0f);

	// 애니메이션 중이 아니면 바로 반영 (애니메이션 중이면 다음 Tick에서 반영)
	if (Phase == EPhase::Hold || Phase == EPhase::Idle)
	{
		ApplyAnimation(1.0f, 1.0f);
	}
}

void ULCONotificationPopupWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (Phase == EPhase::Idle || Phase == EPhase::Done)
	{
		return;
	}

	PhaseTime += InDeltaTime;

	switch (Phase)
	{
	case EPhase::Enter:
	{
		const float Alpha = FMath::Clamp(PhaseTime / EnterDuration, 0.0f, 1.0f);
		// 끝으로 갈수록 느려지는 이동 (ease-out)
		ApplyAnimation(Alpha, 1.0f - FMath::Square(1.0f - Alpha));
		if (Alpha >= 1.0f)
		{
			Phase = EPhase::Hold;
			PhaseTime = 0.0f;
		}
		break;
	}
	case EPhase::Hold:
		if (PhaseTime >= HoldDuration)
		{
			Phase = ExitDuration > 0.0f ? EPhase::Exit : EPhase::Done;
			PhaseTime = 0.0f;
		}
		break;
	case EPhase::Exit:
	{
		const float Alpha = FMath::Clamp(PhaseTime / ExitDuration, 0.0f, 1.0f);
		ApplyAnimation(1.0f - Alpha, 1.0f);
		if (Alpha >= 1.0f)
		{
			Phase = EPhase::Done;
		}
		break;
	}
	default:
		break;
	}

	if (Phase == EPhase::Done)
	{
		ApplyAnimation(0.0f, 1.0f);
		OnFinished.ExecuteIfBound(this);
	}
}

void ULCONotificationPopupWidget::ApplyAnimation(float AnimAlpha, float SlideAlpha)
{
	SetRenderOpacity(StackOpacity * FMath::Clamp(AnimAlpha, 0.0f, 1.0f));
	SetRenderTranslation(EnterOffset * (1.0f - FMath::Clamp(SlideAlpha, 0.0f, 1.0f)));
}

ULCOLocalizationSubsystem* ULCONotificationPopupWidget::GetLocalizationSubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance
		? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>()
		: nullptr;
}

FText ULCONotificationPopupWidget::BuildItemAcquiredText(const ULCOLocalizationSubsystem* LocalizationSubsystem) const
{
	if (ItemID.IsNone())
	{
		return FText::GetEmpty();
	}

	const FText ItemName = LocalizationSubsystem
		? LocalizationSubsystem->GetItemText(ItemID)
		: FText::FromName(ItemID);

	if (!LocalizationSubsystem)
	{
		return ItemName;
	}

	const FText FormatText = LocalizationSubsystem->GetUIText(LCOItemAcquiredFormatKey);
	if (FormatText.IsEmpty() || FormatText.ToString() == LCOItemAcquiredFormatKey.ToString())
	{
		return ItemName;
	}

	return FText::Format(FormatText, ItemName);
}
