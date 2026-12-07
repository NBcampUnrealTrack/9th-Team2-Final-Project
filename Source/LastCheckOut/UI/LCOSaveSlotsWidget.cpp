#include "UI/LCOSaveSlotsWidget.h"
#include "UI/LCOModalStyle.h"

#include "Engine/Font.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateUser.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/Internationalization.h"
#include "Framework/Application/SlateApplication.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Save/LCOSaveManager.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LCOSaveSlots"

void ULCOSaveSlotsWidget::Open(bool bForSaving, int32 ZOrder)
{
	bSaveMode = bForSaving;
	SetIsFocusable(true);
	RefreshSlots();
	AddToViewport(ZOrder);
	FocusSlots();
	QueueFocusRefresh();
}

void ULCOSaveSlotsWidget::OpenForDeletion(int32 ZOrder)
{
	bDeleteMode = true;
	Open(false, ZOrder);
}

void ULCOSaveSlotsWidget::QueueFocusRefresh()
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		if (bShowingConfirmation) FocusSafeChoice();
		else FocusSlots();
		return false;
	}));
}

void ULCOSaveSlotsWidget::FocusSlots()
{
	if (!IsInViewport() || bShowingConfirmation) return;
	if (Buttons.IsValidIndex(LastSelectedSlot) && Buttons[LastSelectedSlot] && IsSlotEnabled(LastSelectedSlot))
	{
		FocusButton(Buttons[LastSelectedSlot]);
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < Buttons.Num(); ++SlotIndex)
	{
		if (Buttons[SlotIndex] && IsSlotEnabled(SlotIndex))
		{
			FocusButton(Buttons[SlotIndex]);
			return;
		}
	}
	FocusButton(BackButton);
}

void ULCOSaveSlotsWidget::FocusButton(const TSharedPtr<SButton>& Button) const
{
	if (!Button) return;
	ULocalPlayer* Player = GetOwningLocalPlayer();
	if (const TSharedPtr<FSlateUser> User = Player ? Player->GetSlateUser() : nullptr)
	{
		FSlateApplication::Get().SetUserFocus(User->GetUserIndex(), Button);
		return;
	}
	FSlateApplication::Get().SetKeyboardFocus(Button);
}

TSharedPtr<SButton> ULCOSaveSlotsWidget::FindNavigationTarget(EUINavigation Direction, int32 UserIndex) const
{
	const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetUserFocusedWidget(UserIndex);
	if (bShowingConfirmation)
	{
		if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
		{
			return Focus == ConfirmButton ? ConfirmButton : KeepChoosingButton;
		}
		if (Direction == EUINavigation::Left && DeleteConfirmationStep == 2 && FPlatformTime::Seconds() < DeleteConfirmAfter)
		{
			return KeepChoosingButton;
		}
		return Direction == EUINavigation::Left ? ConfirmButton : KeepChoosingButton;
	}

	const auto IsFocusableSlot = [this](int32 Index)
	{
		return Buttons.IsValidIndex(Index) && Buttons[Index] && IsSlotEnabled(Index);
	};
	if (Focus == BackButton && Direction == EUINavigation::Up)
	{
		for (int32 Index = Buttons.Num() - 1; Index >= 0; --Index)
		{
			if (IsFocusableSlot(Index)) return Buttons[Index];
		}
		return BackButton;
	}
	const int32 Current = Buttons.IndexOfByPredicate([&Focus](const TSharedPtr<SButton>& Button) { return Button && Focus == Button; });
	if (Current == INDEX_NONE)
	{
		if (Focus == BackButton) return BackButton;
		for (int32 Index = 0; Index < Buttons.Num(); ++Index)
		{
			if (IsFocusableSlot(Index)) return Buttons[Index];
		}
		return BackButton;
	}
	if (Direction == EUINavigation::Left || Direction == EUINavigation::Right)
	{
		const int32 Other = Direction == EUINavigation::Left ? Current - 1 : Current + 1;
		return Other >= 0 && Other / 2 == Current / 2 && IsFocusableSlot(Other) ? Buttons[Other] : Buttons[Current];
	}
	const int32 Step = Direction == EUINavigation::Down ? 2 : -2;
	for (int32 Index = Current + Step; Buttons.IsValidIndex(Index); Index += Step)
	{
		if (IsFocusableSlot(Index)) return Buttons[Index];
		const int32 Other = Index ^ 1;
		if (IsFocusableSlot(Other)) return Buttons[Other];
	}
	return Direction == EUINavigation::Down ? BackButton : Buttons[Current];
}

TSharedRef<SWidget> ULCOSaveSlotsWidget::RebuildWidget()
{
	SlotFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"));
	const FSlateFontInfo BodyFont = SlotFont ? FSlateFontInfo(SlotFont.Get(), 18) : FCoreStyle::GetDefaultFontStyle("Regular", 18);
	FSlateFontInfo HeadingFont = BodyFont;
	HeadingFont.Size = 30;
	FSlateFontInfo DetailFont = BodyFont;
	DetailFont.Size = 14;
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f, 4.f));
	Buttons.SetNum(ULCOSaveManager::ManualSlotCount + 1);
	for (int32 SlotIndex = 0; SlotIndex <= ULCOSaveManager::AutoSlot; ++SlotIndex)
	{
		Grid->AddSlot(SlotIndex % 2, SlotIndex / 2)
		[
			SNew(SBox).MinDesiredHeight(61.f)
			[
				SAssignNew(Buttons[SlotIndex], SLCOModalButton)
				.HAlign(HAlign_Left).VAlign(VAlign_Center).ContentPadding(FMargin(14.f, 6.f))
				.IsEnabled_Lambda([this, SlotIndex] { return IsSlotEnabled(SlotIndex); })
				.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::ChooseSlot, SlotIndex))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[SNew(STextBlock).Font(BodyFont).ColorAndOpacity(LCOModalStyle::Text)
						.Text_Lambda([this, SlotIndex] { return Slots[SlotIndex].Heading; })]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
					[SNew(STextBlock).Font(DetailFont).ColorAndOpacity(LCOModalStyle::MutedText)
						.Text_Lambda([this, SlotIndex] { return Slots[SlotIndex].Details; })]
				]
			]
		];
	}

	TSharedRef<SWidget> SlotPicker = SNew(SBorder)
		.IsEnabled_Lambda([this] { return !bShowingConfirmation; })
		.BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Scrim).Padding(24.f)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(720.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f, 4.f, 12.f)
					[
						SNew(STextBlock)
						.Font(HeadingFont).ColorAndOpacity(LCOModalStyle::Text)
						.Text(bDeleteMode ? Text(TEXT("SAVE_SLOTS_DELETE"), LOCTEXT("Delete", "세이브 삭제"))
							: bSaveMode ? Text(TEXT("SAVE_SLOTS_SAVE"), LOCTEXT("Save", "저장하기"))
							: Text(TEXT("SAVE_SLOTS_CONTINUE"), LOCTEXT("Continue", "이어하기")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(5.f, 0.f, 5.f, 10.f)
					[
						SNew(SBox).HeightOverride(1.f)
						[SNew(SBorder).Padding(0.f).BorderImage(LCOModalStyle::Solid()).BorderBackgroundColor(LCOModalStyle::Line)]
					]
					+ SVerticalBox::Slot().AutoHeight()[Grid]
					+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f)
					[
						SNew(SBox).MinDesiredHeight(20.f)
						[SNew(STextBlock).Font(DetailFont).ColorAndOpacity(LCOModalStyle::Text).Text_Lambda([this] { return Status; }).AutoWrapText(true)]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
						[
							SAssignNew(BackButton, SLCOModalButton).ContentPadding(FMargin(14.f, 7.f))
							.OnClicked_Lambda([this] { RequestBack(); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(BodyFont).ColorAndOpacity(LCOModalStyle::Text)
								.Text(Text(TEXT("SAVE_SLOTS_BACK"), LOCTEXT("Back", "뒤로")))
							]
						]
					]
				]
			]
		];
	return SNew(SOverlay)
		+ SOverlay::Slot()[SlotPicker]
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.Visibility_Lambda([this] { return bShowingConfirmation ? EVisibility::Visible : EVisibility::Collapsed; })
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.63f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(470.f)
				[
					SNew(SBorder).Padding(26.f)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(bDeleteMode ? FLinearColor(0.018f, 0.015f, 0.012f, 0.89f) : FLinearColor(0.f, 0.f, 0.f, 0.89f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
						[
							SNew(STextBlock).AutoWrapText(true)
							.Font(BodyFont).ColorAndOpacity(LCOModalStyle::Text)
							.Text_UObject(this, &ThisClass::GetModalQuestion)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
							[
								SAssignNew(ConfirmButton, SLCOModalButton).ContentPadding(FMargin(20.f, 8.f))
								.IsEnabled_Lambda([this] { return DeleteConfirmationStep != 2 || FPlatformTime::Seconds() >= DeleteConfirmAfter; })
								.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::ConfirmModalAction))
								[
									SNew(STextBlock).Font(BodyFont).ColorAndOpacity(LCOModalStyle::Text)
									.Text_UObject(this, &ThisClass::GetModalActionLabel)
								]
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SAssignNew(KeepChoosingButton, SLCOModalButton).ContentPadding(FMargin(20.f, 8.f))
								.OnClicked(FOnClicked::CreateUObject(this, &ThisClass::KeepChoosingSlot))
								[
									SNew(STextBlock).Font(BodyFont).ColorAndOpacity(LCOModalStyle::Text)
									.Text(Text(TEXT("SAVE_SLOTS_CANCEL_NO"), LOCTEXT("CancelNo", "아니오")))
								]
							]
						]
					]
				]
			]
		];
}

void ULCOSaveSlotsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Buttons.Reset();
	BackButton.Reset();
	KeepChoosingButton.Reset();
	ConfirmButton.Reset();
}

FReply ULCOSaveSlotsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Event.GetKey()))
	{
		if (!Event.IsRepeat()) RequestBack();
		return FReply::Handled();
	}
	const FKey Key = Event.GetKey();
	EUINavigation Direction = EUINavigation::Invalid;
	if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) Direction = EUINavigation::Left;
	else if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) Direction = EUINavigation::Right;
	else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) Direction = EUINavigation::Up;
	else if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) Direction = EUINavigation::Down;
	if (Direction != EUINavigation::Invalid)
	{
		if (const TSharedPtr<SButton> Target = FindNavigationTarget(Direction, Event.GetUserIndex()))
		{
			return FReply::Handled().SetUserFocus(Target.ToSharedRef(), EFocusCause::Navigation);
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (Event.IsRepeat()) return FReply::Handled();
		const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetUserFocusedWidget(Event.GetUserIndex());
		if (bShowingConfirmation)
		{
			if (Focus == ConfirmButton) return ConfirmModalAction();
			if (Focus == KeepChoosingButton) return KeepChoosingSlot();
			return FReply::Handled();
		}
		if (Focus == BackButton) RequestBack();
		else
		{
			const int32 Index = Buttons.IndexOfByPredicate([&Focus](const TSharedPtr<SButton>& Button) { return Button && Focus == Button; });
			if (Index != INDEX_NONE) return ChooseSlot(Index);
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FNavigationReply ULCOSaveSlotsWidget::NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& DefaultReply)
{
	const EUINavigation Direction = Event.GetNavigationType();
	if (Direction == EUINavigation::Up || Direction == EUINavigation::Down || Direction == EUINavigation::Left || Direction == EUINavigation::Right)
	{
		if (const TSharedPtr<SButton> Target = FindNavigationTarget(Direction, Event.GetUserIndex()))
		{
			return FNavigationReply::Explicit(Target);
		}
	}
	return FNavigationReply::Stop();
}

FReply ULCOSaveSlotsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FKey Key = Event.GetEffectingButton();
	if (Key == EKeys::RightMouseButton || ULCOGameSettingsSubsystem::IsCancelKeyForWorld(this, Key))
	{
		RequestBack();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

void ULCOSaveSlotsWidget::RequestBack()
{
	if (bShowingConfirmation) KeepChoosingSlot();
	else if (!bSaveMode) Close();
	else ShowConfirmation();
}

void ULCOSaveSlotsWidget::ShowConfirmation()
{
	bShowingConfirmation = true;
	Status = FText::GetEmpty();
	FocusSafeChoice();
	QueueFocusRefresh();
}

void ULCOSaveSlotsWidget::FocusSafeChoice()
{
	if (IsInViewport() && bShowingConfirmation && KeepChoosingButton)
	{
		FocusButton(KeepChoosingButton);
	}
}

FReply ULCOSaveSlotsWidget::KeepChoosingSlot()
{
	bShowingConfirmation = false;
	PendingOverwrite = INDEX_NONE;
	DeleteSlot = INDEX_NONE;
	DeleteConfirmationStep = 0;
	FocusSlots();
	QueueFocusRefresh();
	return FReply::Handled();
}

FText ULCOSaveSlotsWidget::GetModalQuestion() const
{
	if (PendingOverwrite != INDEX_NONE)
	{
		return FText::Format(Text(TEXT("SAVE_SLOTS_CONFIRM"), LOCTEXT("Confirm", "슬롯 {0}의 기존 저장을 덮어쓸까요?")), FText::AsNumber(PendingOverwrite + 1));
	}
	if (!bDeleteMode) return Text(TEXT("SAVE_SLOTS_CANCEL_PROMPT"), LOCTEXT("CancelPrompt", "저장을 취소하시겠습니까?"));
	const FText Prompt = DeleteConfirmationStep == 2
		? Text(TEXT("SAVE_SLOTS_DELETE_FINAL"), LOCTEXT("DeleteFinal", "슬롯 {0}의 세이브를 영구 삭제할까요? 삭제하면 복구할 수 없습니다."))
		: Text(TEXT("SAVE_SLOTS_DELETE_FIRST"), LOCTEXT("DeleteFirst", "슬롯 {0}의 세이브를 삭제할까요?"));
	return FText::Format(Prompt, FText::AsNumber(DeleteSlot + 1));
}

FText ULCOSaveSlotsWidget::GetModalActionLabel() const
{
	if (PendingOverwrite != INDEX_NONE) return Text(TEXT("SAVE_SLOTS_OVERWRITE"), LOCTEXT("Overwrite", "덮어쓰기"));
	if (DeleteConfirmationStep == 2) return Text(TEXT("SAVE_SLOTS_DELETE"), LOCTEXT("Delete", "세이브 삭제"));
	return Text(TEXT("SAVE_SLOTS_CANCEL_YES"), LOCTEXT("CancelYes", "예"));
}

FReply ULCOSaveSlotsWidget::ConfirmModalAction()
{
	if (PendingOverwrite != INDEX_NONE)
	{
		const int32 SlotToWrite = PendingOverwrite;
		KeepChoosingSlot();
		return WriteSlot(SlotToWrite);
	}
	if (!bDeleteMode)
	{
		Close();
		return FReply::Handled();
	}
	if (!Slots.IsValidIndex(DeleteSlot)) return FReply::Handled();
	if (DeleteConfirmationStep == 1)
	{
		DeleteConfirmationStep = 2;
		DeleteConfirmAfter = FPlatformTime::Seconds() + 0.35;
		FocusSafeChoice();
		QueueFocusRefresh();
		return FReply::Handled();
	}
	if (DeleteConfirmationStep != 2 || FPlatformTime::Seconds() < DeleteConfirmAfter) return FReply::Handled();
	ULCOSaveManager* Manager = GetSaveManager();
	const bool bDeleted = Manager && Manager->DeleteSaveSlot(DeleteSlot);
	RefreshSlots();
	Status = bDeleted ? Text(TEXT("SAVE_SLOTS_DELETE_DONE"), LOCTEXT("DeleteDone", "세이브를 삭제했습니다."))
		: Text(TEXT("SAVE_SLOTS_ERROR"), LOCTEXT("Error", "작업을 완료하지 못했습니다."));
	return KeepChoosingSlot();
}

void ULCOSaveSlotsWidget::Close()
{
	RemoveFromParent();
	OnClosed.ExecuteIfBound();
}

ULCOSaveManager* ULCOSaveSlotsWidget::GetSaveManager() const
{
	UGameInstance* Instance = GetGameInstance();
	return Instance ? Instance->GetSubsystem<ULCOSaveManager>() : nullptr;
}

FText ULCOSaveSlotsWidget::Text(FName Key, const FText& Fallback) const
{
	if (const UGameInstance* Instance = GetGameInstance())
	{
		if (const ULCOLocalizationSubsystem* Localization = Instance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			const FText Localized = Localization->GetUIText(Key);
			if (!Localized.IsEmpty() && Localized.ToString() != Key.ToString()) return Localized;
		}
	}
	return Fallback;
}

void ULCOSaveSlotsWidget::RefreshSlots()
{
	const ULCOSaveManager* Manager = GetSaveManager();
	const UGameInstance* Instance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = Instance ? Instance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	const FCulturePtr Culture = Localization ? FInternationalization::Get().GetCulture(Localization->GetLanguage().ToString()) : nullptr;
	Slots.SetNum(ULCOSaveManager::ManualSlotCount + 1);
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		FSlot& SlotData = Slots[Index];
		FName Chapter;
		FDateTime Time;
		SlotData.bOccupied = Manager && Manager->SlotExists(Index);
		SlotData.bReadable = Manager && Manager->GetSlotSummary(Index, Chapter, Time);
		const FText SlotNumber = FText::Format(Text(TEXT("SAVE_SLOTS_NUMBER"), LOCTEXT("Slot", "슬롯 {0}")), FText::AsNumber(Index + 1));
		const FText Heading = Index == ULCOSaveManager::AutoSlot
			? FText::Format(FText::FromString(TEXT("{0}  ·  {1}")), SlotNumber, Text(TEXT("SAVE_SLOTS_AUTO"), LOCTEXT("Auto", "자동 저장")))
			: SlotNumber;
		FText Details = SlotData.bOccupied ? Text(TEXT("SAVE_SLOTS_UNREADABLE"), LOCTEXT("Invalid", "읽을 수 없음"))
			: Text(TEXT("SAVE_SLOTS_EMPTY"), LOCTEXT("Empty", "비어 있음"));
		if (SlotData.bReadable)
		{
			const FText Date = FText::AsDateTime(Time, EDateTimeStyle::Short, EDateTimeStyle::Short, FText::GetInvariantTimeZone(), Culture);
			const FString ChapterID = Chapter.ToString();
			const FString ChapterNumber = ChapterID.StartsWith(TEXT("Chapter")) ? ChapterID.Mid(7) : FString();
			const FText ChapterLabel = !ChapterNumber.IsEmpty() && ChapterNumber.IsNumeric()
				? FText::Format(Text(TEXT("SAVE_SLOTS_CHAPTER"), LOCTEXT("Chapter", "{0}장")), FText::AsNumber(FCString::Atoi(*ChapterNumber), nullptr, Culture))
				: FText::FromName(Chapter);
			Details = Chapter.IsNone() ? Date : FText::Format(FText::FromString(TEXT("{0}  ·  {1}")), ChapterLabel, Date);
		}
		SlotData.Heading = Heading;
		SlotData.Details = Details;
	}
}

bool ULCOSaveSlotsWidget::IsSlotEnabled(int32 SlotIndex) const
{
	const ULCOSaveManager* Manager = GetSaveManager();
	if (!Slots.IsValidIndex(SlotIndex) || !Manager || Manager->IsSaving()) return false;
	if (bDeleteMode) return Slots[SlotIndex].bOccupied;
	return bSaveMode ? SlotIndex < ULCOSaveManager::ManualSlotCount : Slots[SlotIndex].bReadable;
}

FReply ULCOSaveSlotsWidget::ChooseSlot(int32 SlotIndex)
{
	if (bShowingConfirmation || !IsSlotEnabled(SlotIndex)) return FReply::Handled();
	LastSelectedSlot = SlotIndex;
	if (bDeleteMode)
	{
		DeleteSlot = SlotIndex;
		DeleteConfirmationStep = 1;
		ShowConfirmation();
		return FReply::Handled();
	}
	if (!bSaveMode)
	{
		if (!OnSlotChosen.IsBound() || !OnSlotChosen.Execute(SlotIndex)) Status = Text(TEXT("SAVE_SLOTS_ERROR"), LOCTEXT("Error", "작업을 완료하지 못했습니다."));
		return FReply::Handled();
	}
	if (Slots[SlotIndex].bOccupied)
	{
		PendingOverwrite = SlotIndex;
		ShowConfirmation();
		return FReply::Handled();
	}
	return WriteSlot(SlotIndex);
}

FReply ULCOSaveSlotsWidget::WriteSlot(int32 SlotIndex)
{
	PendingOverwrite = INDEX_NONE;
	if (!IsSlotEnabled(SlotIndex) || !CanWrite.IsBound() || !CanWrite.Execute())
	{
		Status = Text(TEXT("SAVE_SLOTS_UNAVAILABLE"), LOCTEXT("Unavailable", "지금은 저장할 수 없습니다."));
		return FReply::Handled();
	}
	if (OnSlotChosen.IsBound() && OnSlotChosen.Execute(SlotIndex)) return FReply::Handled();
	Status = Text(TEXT("SAVE_SLOTS_ERROR"), LOCTEXT("Error", "작업을 완료하지 못했습니다."));
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
