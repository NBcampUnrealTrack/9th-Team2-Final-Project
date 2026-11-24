#include "UI/LCOSenseWidget.h"

#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/World.h"
#include "Player/LCOPlayerCharacter.h"
#include "TimerManager.h"

ULCOSenseWidget::ULCOSenseWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void ULCOSenseWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SetChargesVisible(false);
	SetHoldVisible(false);
	UpdateHoldProgress(0.f);
}

void ULCOSenseWidget::NativeDestruct()
{
	UnbindFromCharacter();
	StopNoChargeFlash();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChargesVisibilityTimer);
	}

	Super::NativeDestruct();
}

void ULCOSenseWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UpdateNoChargeFlash(InDeltaTime);

	if (!bHoldVisible)
	{
		return;
	}

	ALCOPlayerCharacter* Character = BoundCharacter.Get();
	if (!Character || !Character->IsSenseHolding() || !Character->CanUseSense())
	{
		SetHoldVisible(false);
		UpdateHoldProgress(0.f);
		return;
	}

	UpdateHoldProgress(Character->GetSenseHoldProgress());
}

void ULCOSenseWidget::BindToCharacter(ALCOPlayerCharacter* Character)
{
	if (BoundCharacter.Get() == Character)
	{
		SyncChargesFromCharacter();
		RefreshHoldState();
		return;
	}

	UnbindFromCharacter();
	BoundCharacter = Character;

	if (Character && Character->GetSenseComponent())
	{
		Character->GetSenseComponent()->OnSenseChargesChanged.RemoveDynamic(this, &ThisClass::HandleSenseChargesChanged);
		Character->GetSenseComponent()->OnSenseChargesChanged.AddDynamic(this, &ThisClass::HandleSenseChargesChanged);

		Character->GetSenseComponent()->OnSenseUsed.RemoveDynamic(this, &ThisClass::HandleSenseUsed);
		Character->GetSenseComponent()->OnSenseUsed.AddDynamic(this, &ThisClass::HandleSenseUsed);

		Character->GetSenseComponent()->OnSenseDenied.RemoveDynamic(this, &ThisClass::HandleSenseDenied);
		Character->GetSenseComponent()->OnSenseDenied.AddDynamic(this, &ThisClass::HandleSenseDenied);
	}

	SyncChargesFromCharacter();
	RefreshHoldState();
}

void ULCOSenseWidget::UnbindFromCharacter()
{
	if (ALCOPlayerCharacter* Character = BoundCharacter.Get(); Character && Character->GetSenseComponent())
	{
		Character->GetSenseComponent()->OnSenseChargesChanged.RemoveDynamic(this, &ThisClass::HandleSenseChargesChanged);
		Character->GetSenseComponent()->OnSenseUsed.RemoveDynamic(this, &ThisClass::HandleSenseUsed);
		Character->GetSenseComponent()->OnSenseDenied.RemoveDynamic(this, &ThisClass::HandleSenseDenied);
	}

	BoundCharacter.Reset();
	StopNoChargeFlash();
	SetHoldVisible(false);
	UpdateHoldProgress(0.f);
}

void ULCOSenseWidget::NotifySenseInputStarted()
{
	ShowChargesTemporarily();
}

void ULCOSenseWidget::ShowChargesTemporarily()
{
	SyncChargesFromCharacter();
	SetChargesVisible(true);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChargesVisibilityTimer);
		World->GetTimerManager().SetTimer(ChargesVisibilityTimer, this, &ThisClass::HideCharges, ChargesVisibleDuration, false);
	}
}

void ULCOSenseWidget::HandleSenseDenied(bool bNoCharges)
{
	if (bNoCharges)
	{
		// 입력 바인딩 처리 순서와 관계없이 패널이 보이도록 직접 표시
		ShowChargesTemporarily();
		StartNoChargeFlash();
	}

	BP_OnSenseDenied(bNoCharges);
}

void ULCOSenseWidget::StartNoChargeFlash()
{
	// 깜빡이는 중에 다시 누르면 시간만 처음부터 (빨간색이 원래 색으로 저장되지 않도록)
	if (!bNoChargeFlashActive)
	{
		FlashOriginalIconColors.Reset();
		if (ChargeIconContainer)
		{
			const int32 ChildCount = ChargeIconContainer->GetChildrenCount();
			for (int32 Index = 0; Index < ChildCount; ++Index)
			{
				const UImage* Icon = Cast<UImage>(ChargeIconContainer->GetChildAt(Index));
				FlashOriginalIconColors.Add(Icon ? Icon->GetColorAndOpacity() : FLinearColor::White);
			}
		}

		if (Txt_SenseCharges)
		{
			FlashOriginalTextColor = Txt_SenseCharges->GetColorAndOpacity();
		}

		if (SenseChargesPanel)
		{
			FlashOriginalPanelScale = SenseChargesPanel->GetRenderTransform().Scale;
		}
	}

	bNoChargeFlashActive = true;
	NoChargeFlashElapsed = 0.f;
	ApplyNoChargeFlashTint(0.f);
}

void ULCOSenseWidget::StopNoChargeFlash()
{
	if (!bNoChargeFlashActive)
	{
		return;
	}

	bNoChargeFlashActive = false;
	NoChargeFlashElapsed = 0.f;

	// 원래 색 복구
	if (ChargeIconContainer)
	{
		const int32 ChildCount = ChargeIconContainer->GetChildrenCount();
		for (int32 Index = 0; Index < ChildCount; ++Index)
		{
			if (UImage* Icon = Cast<UImage>(ChargeIconContainer->GetChildAt(Index)))
			{
				if (FlashOriginalIconColors.IsValidIndex(Index))
				{
					Icon->SetColorAndOpacity(FlashOriginalIconColors[Index]);
				}
			}
		}
	}

	if (Txt_SenseCharges)
	{
		Txt_SenseCharges->SetColorAndOpacity(FlashOriginalTextColor);
	}

	if (SenseChargesPanel)
	{
		SenseChargesPanel->SetRenderScale(FlashOriginalPanelScale);
	}

	// 아이콘 불투명도를 현재 횟수 기준으로 되돌림
	SyncChargesFromCharacter();
}

void ULCOSenseWidget::UpdateNoChargeFlash(float DeltaTime)
{
	if (!bNoChargeFlashActive)
	{
		return;
	}

	NoChargeFlashElapsed += DeltaTime;
	const float Duration = FMath::Max(NoChargeFlashDuration, KINDA_SMALL_NUMBER);
	if (NoChargeFlashElapsed >= Duration)
	{
		StopNoChargeFlash();
		return;
	}

	// 0 → 1 → 0 을 NoChargeFlashCount번 반복
	const float T = NoChargeFlashElapsed / Duration;
	const float Alpha = 0.5f - 0.5f * FMath::Cos(2.f * PI * FMath::Max(1, NoChargeFlashCount) * T);
	ApplyNoChargeFlashTint(Alpha);
}

void ULCOSenseWidget::ApplyNoChargeFlashTint(float Alpha)
{
	if (ChargeIconContainer)
	{
		const int32 ChildCount = ChargeIconContainer->GetChildrenCount();
		for (int32 Index = 0; Index < ChildCount; ++Index)
		{
			if (UImage* Icon = Cast<UImage>(ChargeIconContainer->GetChildAt(Index)))
			{
				const FLinearColor Original = FlashOriginalIconColors.IsValidIndex(Index) ? FlashOriginalIconColors[Index] : FLinearColor::White;
				Icon->SetColorAndOpacity(FMath::Lerp(Original, NoChargeFlashColor, Alpha));
				// 흐려진(사용한) 아이콘도 빨간색이 보이도록 불투명도를 올림
				Icon->SetRenderOpacity(FMath::Lerp(ChargeInactiveOpacity, NoChargeFlashIconOpacity, Alpha));
			}
		}
	}

	if (SenseChargesPanel)
	{
		SenseChargesPanel->SetRenderScale(FlashOriginalPanelScale * FMath::Lerp(1.f, NoChargePulseScale, Alpha));
	}

	if (Txt_SenseCharges)
	{
		const FLinearColor Original = FlashOriginalTextColor.IsColorSpecified() ? FlashOriginalTextColor.GetSpecifiedColor() : FLinearColor::White;
		Txt_SenseCharges->SetColorAndOpacity(FSlateColor(FMath::Lerp(Original, NoChargeFlashColor, Alpha)));
	}
}

void ULCOSenseWidget::NotifySenseInputReleased()
{
	SetHoldVisible(false);
	UpdateHoldProgress(0.f);
}

void ULCOSenseWidget::RefreshHoldState()
{
	ALCOPlayerCharacter* Character = BoundCharacter.Get();
	const bool bShouldShow = Character && Character->CanUseSense() && Character->IsSenseHolding();

	SetHoldVisible(bShouldShow);
	UpdateHoldProgress(bShouldShow ? Character->GetSenseHoldProgress() : 0.f);
}

void ULCOSenseWidget::HandleSenseChargesChanged(int32 CurrentCharges, int32 MaxCharges)
{
	UpdateCharges(CurrentCharges, MaxCharges);
}

void ULCOSenseWidget::HandleSenseUsed(bool bSuccess)
{
	SetHoldVisible(false);
	UpdateHoldProgress(0.f);
	SyncChargesFromCharacter();
}

void ULCOSenseWidget::SetChargesVisible(bool bVisible)
{
	if (SenseChargesPanel)
	{
		SenseChargesPanel->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (bChargesVisible != bVisible)
	{
		bChargesVisible = bVisible;
		BP_OnChargesVisibilityChanged(bChargesVisible);
	}
}

void ULCOSenseWidget::SetHoldVisible(bool bVisible)
{
	if (SenseHoldPanel)
	{
		SenseHoldPanel->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (bHoldVisible != bVisible)
	{
		bHoldVisible = bVisible;
		BP_OnHoldVisibilityChanged(bHoldVisible);
	}
}

void ULCOSenseWidget::HideCharges()
{
	SetChargesVisible(false);
}

void ULCOSenseWidget::SyncChargesFromCharacter()
{
	if (const ALCOPlayerCharacter* Character = BoundCharacter.Get())
	{
		UpdateCharges(Character->GetCurrentSenseCharges(), Character->GetMaxSenseCharges());
	}
	else
	{
		UpdateCharges(0, 0);
	}
}

void ULCOSenseWidget::UpdateCharges(int32 CurrentCharges, int32 MaxCharges)
{
	CurrentCharges = FMath::Max(0, CurrentCharges);
	MaxCharges = FMath::Max(0, MaxCharges);

	if (Txt_SenseCharges)
	{
		Txt_SenseCharges->SetText(FText::Format(NSLOCTEXT("LCO", "SenseChargesFormat", "{0} / {1}"), CurrentCharges, MaxCharges));
	}

	if (ChargeIconContainer)
	{
		const int32 ChildCount = ChargeIconContainer->GetChildrenCount();
		for (int32 Index = 0; Index < ChildCount; ++Index)
		{
			if (UWidget* Child = ChargeIconContainer->GetChildAt(Index))
			{
				const bool bUsedByMax = Index < MaxCharges;
				Child->SetVisibility(bUsedByMax ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
				Child->SetRenderOpacity(Index < CurrentCharges ? ChargeActiveOpacity : ChargeInactiveOpacity);
			}
		}
	}

	BP_OnChargesChanged(CurrentCharges, MaxCharges);
}

void ULCOSenseWidget::UpdateHoldProgress(float Progress)
{
	const float ClampedProgress = FMath::Clamp(Progress, 0.f, 1.f);

	if (Progress_SenseHold)
	{
		Progress_SenseHold->SetPercent(ClampedProgress);
	}

	BP_OnHoldProgressChanged(ClampedProgress);
}
