#include "UI/LCOCameraUIWidget.h"
#include "UI/LCOControlHints.h"
#include "Core/LCOGameSettingsSubsystem.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UI/LCOMonologueSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Components/CanvasPanel.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "UI/LCOGamepadGlyph.h"
#include "UI/LCOUIWidgetLookup.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "HAL/PlatformTime.h"

ULCOCameraUIWidget::ULCOCameraUIWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 기본 키 (WBP 클래스 디폴트에서 변경 가능)
	FailMessageKeys.Add(ELCOCameraCaptureResult::NoTarget,        TEXT("CAMERA_FAIL_NO_TARGET"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::Cooldown,        TEXT("CAMERA_FAIL_COOLDOWN"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::AlreadyCaptured, TEXT("CAMERA_FAIL_ALREADY_CAPTURED"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::InvalidData,     TEXT("CAMERA_FAIL_ERROR"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::SystemError,     TEXT("CAMERA_FAIL_ERROR"));

	// 기본 줌 소리 (WBP 클래스 디폴트에서 변경 가능)
	ZoomSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Audio/SFX/Camera/SFX_Camera_Zoom.SFX_Camera_Zoom")));
	FocusLockSound = ZoomSound;
}

void ULCOCameraUIWidget::PlayZoomSound()
{
	if (ZoomSound.IsNull())
	{
		return;
	}

	// 짧은 소리라 처음 한 번만 동기 로드 (UI 소리: 일시정지 중에도 들림)
	if (USoundBase* Sound = ZoomSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(this, Sound, ZoomVolume, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}

void ULCOCameraUIWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 시작 시 전부 숨김
	SetMessagePanelVisible(false);

	if (CameraModePanel)
	{
		CameraModePanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	ResetAimDisplay();

	// 필름 감는 중 게이지 / 플래시는 시작 시 숨김
	BuildWindTicks();
	SetWidgetOpacity(FilmWindPanel, 0.f);
	if (FilmWindPanel)
	{
		FilmWindPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (Txt_FilmWind)
	{
		Txt_FilmWind->SetText(GetUIText(FilmWindTextKey));
	}
	for (UWidget* Overlay : { Img_Flash.Get(), Img_Shutter.Get() })
	{
		if (Overlay)
		{
			Overlay->SetRenderOpacity(0.f);
			Overlay->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 위젯 자체는 클릭을 막지 않음 (게임 조작 유지)
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

}

void ULCOCameraUIWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	RefreshKeyHints();
}

void ULCOCameraUIWidget::NativeDestruct()
{
	RestoreNotificationLayout();
	if (ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MessageTimerHandle);
	}

	StopFilmWindSound(0.f);
	StopFocusLockSound(0.f);

	Super::NativeDestruct();
}

void ULCOCameraUIWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 뷰파인더 창 / 양옆 기둥 / 필름 게이지 위치 (해상도 비율에 맞춰)
	UpdateViewfinderLayout(MyGeometry.GetLocalSize());

	// 촬영 순간 연출 / 필름 감는 중은 카메라를 내려도 계속 진행
	UpdateFlash(InDeltaTime);
	UpdateFilmWind(InDeltaTime);

	if (!bCameraMode)
	{
		return;
	}

	// 인벤토리 / 수첩 / 대화 / 상자 / 일시정지 UI는 모두 마우스 커서를 켜거나 게임을 일시정지함
	// (위젯 Tick은 일시정지 중에도 돌아서 수첩·일시정지 메뉴도 바로 감지됨)
	const APlayerController* PlayerController = GetOwningPlayer();
	const bool bUIOpen = (PlayerController && PlayerController->bShowMouseCursor) || UGameplayStatics::IsGamePaused(this);
	if (!bUIOpen)
	{
		UpdateAimState(InDeltaTime);
		UpdateFocusVisual(InDeltaTime);
		return;
	}

	// 카메라 내리기 → 퀵슬롯 OnCameraEquipChanged(false) → 서브시스템이 SetCameraMode(false) 호출
	const APawn* Pawn = GetOwningPlayerPawn();
	if (ULCOQuickSlotComponent* QuickSlot = Pawn ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr)
	{
		QuickSlot->SetCameraEquipped(false);
	}
	else
	{
		// 퀵슬롯이 없으면 화면만 정리
		SetCameraMode(false);
	}
}

// ---------- 실패 문구 ----------

void ULCOCameraUIWidget::ShowCaptureFailed(ELCOCameraCaptureResult Result)
{
	const FName* Key = FailMessageKeys.Find(Result);
	if (!Key || Key->IsNone())
	{
		return;
	}

	ShowMessage(GetUIText(*Key));
}

void ULCOCameraUIWidget::ShowMessage(const FText& Message)
{
	if (Message.IsEmpty())
	{
		return;
	}

	// 주인공 독백 UI로 표시 (독백 위젯이 설정돼 있지 않을 때만 아래 기존 방식으로 표시)
	if (bUseMonologueForMessages && ULCOMonologueSubsystem::ShowMonologue(this, Message))
	{
		BP_OnMessageShown(Message);
		return;
	}

	if (!Txt_CaptureMessage)
	{
		return;
	}

	Txt_CaptureMessage->SetText(Message);
	SetMessagePanelVisible(true);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MessageTimerHandle);
		World->GetTimerManager().SetTimer(MessageTimerHandle, this, &ThisClass::HideMessage, MessageDisplayTime, false);
	}

	BP_OnMessageShown(Message);
}

void ULCOCameraUIWidget::HideMessage()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MessageTimerHandle);
	}

	const UWidget* Target = MessagePanel ? MessagePanel.Get() : static_cast<UWidget*>(Txt_CaptureMessage.Get());
	if (!Target || Target->GetVisibility() == ESlateVisibility::Collapsed)
	{
		return;
	}

	SetMessagePanelVisible(false);
	BP_OnMessageHidden();
}

// ---------- 촬영 모드 ----------

void ULCOCameraUIWidget::SetCameraMode(bool bEquipped)
{
	if (bEquipped) RefreshKeyHints();
	if (!bEquipped)
	{
		RestoreNotificationLayout();
		StopFocusLockSound(0.f);
	}

	if (bCameraMode == bEquipped)
	{
		return;
	}

	bCameraMode = bEquipped;

	if (CameraModePanel)
	{
		CameraModePanel->SetVisibility(bCameraMode ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	// 들면 다음 Tick에서 바로 판정, 내리면 표시 초기화
	ResetAimDisplay();
	AimCheckElapsed = AimCheckInterval;

	BP_OnCameraModeChanged(bCameraMode);
}

// ---------- 내부 ----------

void ULCOCameraUIWidget::SetMessagePanelVisible(bool bVisible)
{
	UWidget* Target = MessagePanel ? MessagePanel.Get() : static_cast<UWidget*>(Txt_CaptureMessage.Get());
	if (Target)
	{
		Target->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULCOCameraUIWidget::BuildZoomHint()
{
	if (Txt_Keycap_Zoom || !WidgetTree || !Txt_HintClose) return;
	UHorizontalBox* Row = Cast<UHorizontalBox>(Txt_HintClose->GetParent());
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOCameraUI] Zoom hint not built (Txt_HintClose parent is not a HorizontalBox)"));
		return;
	}

	// 키캡 (공통 규격)
	UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Keycap_Zoom"));
	UWidget* CapBox = LCOKeycapStyle::Wrap(WidgetTree, Cap);
	Txt_Keycap_Zoom = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_Keycap_Zoom"));
	FSlateFontInfo KeyFont = Txt_HintClose->GetFont();
	KeyFont.Size = LCOKeycapStyle::FontSize;
	Txt_Keycap_Zoom->SetFont(KeyFont);
	Txt_Keycap_Zoom->SetColorAndOpacity(FSlateColor(LCOKeycapStyle::KeyColor()));
	Txt_Keycap_Zoom->SetJustification(ETextJustify::Center);
	Cap->SetContent(Txt_Keycap_Zoom);
	if (UHorizontalBoxSlot* CapSlot = Row->AddChildToHorizontalBox(CapBox))
	{
		CapSlot->SetPadding(FMargin(28.f, 0.f, 0.f, 0.f));
		CapSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 글자 (닫기 글자와 같은 모양)
	Txt_HintZoom = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Txt_HintZoom"));
	Txt_HintZoom->SetFont(Txt_HintClose->GetFont());
	Txt_HintZoom->SetColorAndOpacity(Txt_HintClose->GetColorAndOpacity());
	Txt_HintZoom->SetShadowOffset(Txt_HintClose->GetShadowOffset());
	Txt_HintZoom->SetShadowColorAndOpacity(Txt_HintClose->GetShadowColorAndOpacity());
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Txt_HintZoom))
	{
		const UHorizontalBoxSlot* CloseSlot = Cast<UHorizontalBoxSlot>(Txt_HintClose->Slot);
		LabelSlot->SetPadding(CloseSlot ? CloseSlot->GetPadding() : FMargin(8.f, 0.f, 0.f, 0.f));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
}

void ULCOCameraUIWidget::RefreshKeyHints()
{
	BuildZoomHint();
	if (Txt_HintZoom) Txt_HintZoom->SetText(GetUIText(TEXT("KEYHINT_ZOOM")));
	if (Txt_Keycap_Zoom)
	{
		// 패드: 십자키 ↑/↓ 그림 (SyncTextBlocks가 이름에 Keycap이 든 글자를 그림으로 바꿈)
		Txt_Keycap_Zoom->SetText(LCOControlHints::UsesGamepad(this)
			? FText::FromString(FString::Printf(TEXT("%s/%s"),
				*ULCOGameSettingsSubsystem::GetGamepadButtonLabel(EKeys::Gamepad_DPad_Up).ToString(),
				*ULCOGameSettingsSubsystem::GetGamepadButtonLabel(EKeys::Gamepad_DPad_Down).ToString()))
			: GetUIText(TEXT("KEYHINT_WHEEL")));
		// 패드 그림일 때는 키캡 테두리 숨김 (닫기 버튼 그림과 같은 모양)
		if (UBorder* Cap = Cast<UBorder>(Txt_Keycap_Zoom->GetParent()))
		{
			Cap->SetBrush(LCOKeycapStyle::MakeBrush(LCOControlHints::UsesGamepad(this) ? 0.f : 0.6f));
		}
	}
	if (Txt_HintClose) Txt_HintClose->SetText(GetUIText(TEXT("KEYHINT_CLOSE")));
	// Esc는 WBP의 별도 키캡(Keycap_Esc). 여기는 취소 키만 (수첩 / 인벤토리와 같은 모양)
	LCOControlHints::RefreshBackKeycaps(this, Txt_Keycap_Cancel);
}

void ULCOCameraUIWidget::HandleLanguageChanged(FName /*NewLanguage*/)
{
	RefreshKeyHints();
}

FText ULCOCameraUIWidget::GetUIText(FName Key) const
{
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			return Localization->GetUIText(Key);
		}
	}

	return FText::FromName(Key);
}

// ---------- 조준 판정 ----------

ULCOCameraCaptureComponent* ULCOCameraUIWidget::GetCaptureComponent() const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	return Pawn ? Pawn->FindComponentByClass<ULCOCameraCaptureComponent>() : nullptr;
}

void ULCOCameraUIWidget::UpdateAimState(float DeltaTime)
{
	AimCheckElapsed += DeltaTime;
	if (AimCheckElapsed < AimCheckInterval)
	{
		return;
	}
	AimCheckElapsed = 0.f;

	const ULCOCameraCaptureComponent* CaptureComponent = GetCaptureComponent();
	CurrentAimState = CaptureComponent ? CaptureComponent->GetAimState() : ELCOCameraAimState::None;
	ApplyAimState(CurrentAimState == ELCOCameraAimState::Captured, false);

	const bool bLocked = CurrentAimState == ELCOCameraAimState::Capturable;
	if (bLocked != bFocusLocked)
	{
		bFocusLocked = bLocked;
		if (bFocusLocked)
		{
			StartFocusLockSound();
		}
		else
		{
			StopFocusLockSound(FocusUnlockFadeOutTime);
		}
		BP_OnFocusLockChanged(bFocusLocked);
	}
}

void ULCOCameraUIWidget::ApplyAimState(bool bAimingAtCaptured, bool bForce)
{
	if (!bForce && bAimingAtCaptured == bAimingAtCapturedTarget)
	{
		return;
	}

	bAimingAtCapturedTarget = bAimingAtCaptured;

	if (Txt_AimState)
	{
		if (bCameraMode && bAimingAtCaptured && !AlreadyCapturedTextKey.IsNone())
		{
			Txt_AimState->SetText(GetUIText(AlreadyCapturedTextKey));
			Txt_AimState->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Txt_AimState->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	BP_OnAimingAtCapturedTargetChanged(bAimingAtCaptured);
}

void ULCOCameraUIWidget::ResetAimDisplay()
{
	ApplyAimState(false, true);

	CurrentAimState = ELCOCameraAimState::None;
	bFocusLocked = false;
	FocusAlpha = 0.f;
	UpdateFocusVisual(0.f);
}

// ---------- 뷰파인더 초점 연출 ----------

void ULCOCameraUIWidget::SetWidgetOpacity(UWidget* Widget, float Opacity) const
{
	if (Widget)
	{
		Widget->SetRenderOpacity(FMath::Clamp(Opacity, 0.f, 1.f));
	}
}

void ULCOCameraUIWidget::UpdateFocusVisual(float DeltaTime)
{
	const float Target = CurrentAimState == ELCOCameraAimState::Capturable ? 1.f : 0.f;
	FocusAlpha = FMath::FInterpConstantTo(FocusAlpha, Target, DeltaTime, FocusLockSpeed);

	// 끝에서 살짝 탁 걸리는 느낌 (ease-out)
	const float Eased = 1.f - FMath::Square(1.f - FocusAlpha);
	const float Unfocus = 1.f - Eased;

	// 스플릿 초점선: 위 / 아래 반쪽이 반대로 어긋났다가 맞물림
	if (Img_FocusTop)
	{
		Img_FocusTop->SetRenderTranslation(FVector2D(FocusSplitOffset * Unfocus, 0.f));
	}
	if (Img_FocusBottom)
	{
		Img_FocusBottom->SetRenderTranslation(FVector2D(-FocusSplitOffset * Unfocus, 0.f));
	}

	const float Opacity = FMath::Lerp(UnfocusedOpacity, 1.f, Eased);
	SetWidgetOpacity(FocusRing, Opacity);

	// 꺾쇠: 밝아지며 안쪽으로 좁혀짐 (TL / TR / BR / BL 방향)
	const float Tighten = CornerTightenOffset * Eased;
	UWidget* const Corners[] = { Img_Corner_TL.Get(), Img_Corner_TR.Get(), Img_Corner_BR.Get(), Img_Corner_BL.Get() };
	const FVector2D CornerDirs[] = { FVector2D(1.f, 1.f), FVector2D(-1.f, 1.f), FVector2D(-1.f, -1.f), FVector2D(1.f, -1.f) };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Corners); ++i)
	{
		if (Corners[i])
		{
			Corners[i]->SetRenderTranslation(CornerDirs[i] * Tighten);
			Corners[i]->SetRenderOpacity(Opacity);
		}
	}

	// 노출계 바늘: 풀리면 아래에서 흔들리다가 맞물리면 가운데
	NeedleTime += DeltaTime;
	if (Img_Needle)
	{
		const float Wobble = NeedleWobble * Unfocus * (FMath::Sin(NeedleTime * 7.3f) * 0.6f + FMath::Sin(NeedleTime * 12.9f) * 0.4f);
		Img_Needle->SetRenderTranslation(FVector2D(0.f, NeedleRestOffset * Unfocus + Wobble));
	}
}

// ---------- 뷰파인더 배치 ----------

void ULCOCameraUIWidget::RestoreNotificationLayout()
{
	UWidget* Notifications = NotificationContainer.Get();
	if (Notifications && NotificationOriginalLayout.IsSet())
	{
		if (UCanvasPanelSlot* CanvasLayoutSlot = Cast<UCanvasPanelSlot>(Notifications->Slot))
		{
			CanvasLayoutSlot->SetLayout(NotificationOriginalLayout.GetValue());
			CanvasLayoutSlot->SetAutoSize(bNotificationOriginalAutoSize);
		}
		Notifications->SetRenderScale(NotificationOriginalScale);
		Notifications->SetRenderTransformPivot(NotificationOriginalPivot);
	}
	NotificationOriginalLayout.Reset();
}

void ULCOCameraUIWidget::UpdateViewfinderLayout(const FVector2D& ViewSize)
{
	if (ViewSize.X <= 0.f || ViewSize.Y <= 0.f) return;
	const float WindowWidth = FMath::Min(ViewSize.X, ViewSize.Y * ViewfinderAspect);
	PillarWidth = FMath::Max(0.f, (ViewSize.X - WindowWidth) * 0.5f);
	for (USizeBox* Pillar : { SizeBox_PillarL.Get(), SizeBox_PillarR.Get() })
	{
		if (Pillar) Pillar->SetWidthOverride(PillarWidth);
	}
	if (!bCameraMode)
	{
		RestoreNotificationLayout();
		return;
	}

	const FGeometry RootGeometry = GetCachedGeometry();
	const FGeometry LayoutGeometry = Canvas_CameraHUD && Canvas_CameraHUD->GetCachedGeometry().GetLocalSize().X > 0.f
		? Canvas_CameraHUD->GetCachedGeometry() : RootGeometry;
	const FVector2D LayoutSize = LayoutGeometry.GetLocalSize();
	if (LayoutSize.X <= 0.f || LayoutSize.Y <= 0.f) return;
	// Intersect the physical SafeZone with the unobscured viewfinder, using one coordinate space.
	const FVector2D WindowMin = LayoutGeometry.AbsoluteToLocal(RootGeometry.LocalToAbsolute(FVector2D(PillarWidth, 0.f)));
	const FVector2D WindowMax = LayoutGeometry.AbsoluteToLocal(RootGeometry.LocalToAbsolute(FVector2D(ViewSize.X - PillarWidth, ViewSize.Y)));
	const float SafeInset = FMath::Min(FMath::Max(0.f, LayoutSafePadding), static_cast<float>(FMath::Min(LayoutSize.X, LayoutSize.Y)) * 0.1f);
	const float Gap = FMath::Max(0.f, LayoutMinGap);
	const FVector2D Min(FMath::Max(0.f, static_cast<float>(WindowMin.X)) + SafeInset, FMath::Max(0.f, static_cast<float>(WindowMin.Y)) + SafeInset);
	const FVector2D Max(FMath::Min(LayoutSize.X, WindowMax.X) - SafeInset, FMath::Min(LayoutSize.Y, WindowMax.Y) - SafeInset);
	const FVector2D Available = Max - Min;
	if (Available.X <= 0.f || Available.Y <= 0.f) return;

	auto Place = [&](UWidget* Widget, FVector2D Point, FVector2D Alignment, FVector2D Size, bool bAutoSize)
	{
		if (!Widget) return;
		UCanvasPanelSlot* CanvasLayoutSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
		UPanelWidget* Parent = Widget->GetParent();
		if (!CanvasLayoutSlot || !Parent) return;
		const FGeometry ParentGeometry = Parent->GetCachedGeometry();
		const FVector2D ParentSize = ParentGeometry.GetLocalSize();
		if (ParentSize.X <= 0.f || ParentSize.Y <= 0.f) return;
		const FVector2D LocalPoint = ParentGeometry.AbsoluteToLocal(LayoutGeometry.LocalToAbsolute(Point));
		const FVector2D Anchor(LocalPoint.X / ParentSize.X, LocalPoint.Y / ParentSize.Y);
		CanvasLayoutSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
		CanvasLayoutSlot->SetAlignment(Alignment);
		CanvasLayoutSlot->SetPosition(FVector2D::ZeroVector);
		CanvasLayoutSlot->SetAutoSize(bAutoSize);
		if (!bAutoSize)
		{
			const FVector2D LocalEnd = ParentGeometry.AbsoluteToLocal(LayoutGeometry.LocalToAbsolute(Point + Size));
			CanvasLayoutSlot->SetSize(LocalEnd - LocalPoint);
		}
		Widget->SetRenderTransformPivot(Alignment);
	};
	auto Desired = [](UWidget* Widget, FVector2D Fallback)
	{
		if (!Widget) return FVector2D::ZeroVector;
		const FVector2D Size = Widget->GetDesiredSize();
		return FVector2D(Size.X > 0.f ? Size.X : Fallback.X, Size.Y > 0.f ? Size.Y : Fallback.Y);
	};
	// Reserve one bottom band for both sets of controls, scaling the pair together on narrow screens.
	const FVector2D WindSize = Desired(FilmWindPanel, FVector2D(180.f, 64.f));
	const FVector2D HintSize = Desired(KeyHintsPanel, FVector2D(360.f, 48.f));
	// Bottom-right is kept clear for streamer overlays (facecam): stack the film-wind gauge above the key hints at bottom-left.
	const float FooterScale = FMath::Min(1.f, FMath::Min(
		static_cast<float>(Available.X) * 0.45f / FMath::Max(1.f, static_cast<float>(FMath::Max(WindSize.X, HintSize.X))),
		static_cast<float>(Available.Y) * 0.25f / FMath::Max(1.f, static_cast<float>(WindSize.Y + HintSize.Y + Gap))));
	const float FooterHeight = (WindSize.Y + HintSize.Y + Gap) * FooterScale;
	Place(KeyHintsPanel, FVector2D(Min.X, Max.Y), FVector2D(0.f, 1.f), HintSize, true);
	Place(FilmWindPanel, FVector2D(Min.X, Max.Y - (HintSize.Y + Gap) * FooterScale), FVector2D(0.f, 1.f), WindSize, true);
	if (FilmWindPanel) FilmWindPanel->SetRenderScale(FVector2D(FooterScale, FooterScale));
	if (KeyHintsPanel) KeyHintsPanel->SetRenderScale(FVector2D(FooterScale, FooterScale));

	const float CaptionHeight = CaptionPanel ? FMath::Clamp(static_cast<float>(Desired(CaptionPanel, FVector2D(400.f, 56.f)).Y), 0.f, static_cast<float>(Available.Y) * 0.2f) : 0.f;
	const float CaptionBottom = Max.Y - FooterHeight - Gap;
	Place(CaptionPanel, FVector2D((Min.X + Max.X) * 0.5f, CaptionBottom), FVector2D(0.5f, 1.f), FVector2D(Available.X, CaptionHeight), false);
	if (Txt_AimState)
	{
		Txt_AimState->SetAutoWrapText(true);
		Txt_AimState->SetWrapTextAt(static_cast<float>(Available.X));
	}
	if (Txt_CaptureMessage)
	{
		Txt_CaptureMessage->SetAutoWrapText(true);
		Txt_CaptureMessage->SetWrapTextAt(static_cast<float>(Available.X));
	}
	if (CaptionPanel) CaptionPanel->SetClipping(EWidgetClipping::ClipToBounds);
	const float ContentBottom = CaptionBottom - CaptionHeight - Gap;
	const float ContentHeight = FMath::Max(1.f, ContentBottom - static_cast<float>(Min.Y));

	const FVector2D ZoomSize = Desired(ZoomGaugePanel, FVector2D(80.f, 260.f));
	const float ZoomScale = FMath::Min(1.f, FMath::Min(ContentHeight / FMath::Max(1.f, static_cast<float>(ZoomSize.Y)), static_cast<float>(Available.X) * 0.2f / FMath::Max(1.f, static_cast<float>(ZoomSize.X))));
	Place(ZoomGaugePanel, FVector2D(Max.X, Min.Y + ContentHeight * 0.5f), FVector2D(1.f, 0.5f), ZoomSize, true);
	if (ZoomGaugePanel) ZoomGaugePanel->SetRenderScale(FVector2D(ZoomScale, ZoomScale));
	float SideWidth = ZoomSize.X * ZoomScale;

	if (bMoveNotificationsWithViewfinder)
	{
		if (!NotificationContainer.IsValid())
		{
			NotificationOriginalLayout.Reset();
			NotificationSearchCooldown -= FApp::GetDeltaTime();
			if (NotificationSearchCooldown <= 0.f)
			{
				NotificationSearchCooldown = 1.f;
				NotificationContainer = LCOUIWidgetLookup::FindChildInPlayerWidgets(GetOwningPlayer(), NotificationHudName, NotificationContainerName);
			}
		}
		UWidget* Notifications = NotificationContainer.Get();
		if (UCanvasPanelSlot* CanvasLayoutSlot = Notifications ? Cast<UCanvasPanelSlot>(Notifications->Slot) : nullptr)
		{
			if (!NotificationOriginalLayout.IsSet())
			{
				NotificationOriginalLayout = CanvasLayoutSlot->GetLayout();
				bNotificationOriginalAutoSize = CanvasLayoutSlot->GetAutoSize();
				NotificationOriginalScale = Notifications->GetRenderTransform().Scale;
				NotificationOriginalPivot = Notifications->GetRenderTransformPivot();
			}
			const FVector2D Size = Desired(Notifications, FVector2D(300.f, 120.f));
			const float Scale = FMath::Min(1.f, FMath::Min(static_cast<float>(Available.X) * 0.22f / FMath::Max(1.f, static_cast<float>(Size.X)), ContentHeight / FMath::Max(1.f, static_cast<float>(Size.Y))));
			Place(Notifications, Min, FVector2D::ZeroVector, Size, true);
			Notifications->SetRenderScale(FVector2D(Scale, Scale));
			SideWidth = FMath::Max(SideWidth, static_cast<float>(Size.X) * Scale);
		}
	}
	else RestoreNotificationLayout();

	// Decorative frame only; keep the focus reticle centered on the capture ray in the WBP.
	const FVector2D Center = LayoutGeometry.AbsoluteToLocal(RootGeometry.LocalToAbsolute(ViewSize * 0.5f));
	const float HalfWidth = FMath::Max(1.f, static_cast<float>(FMath::Min(Center.X - Min.X, Max.X - Center.X)) - SideWidth - Gap);
	const float HalfHeight = FMath::Max(1.f, static_cast<float>(FMath::Min(Center.Y - Min.Y, ContentBottom - Center.Y)) - Gap);
	const float FrameWidth = FMath::Min(HalfWidth * 2.f, HalfHeight * 2.f * ViewfinderAspect);
	Place(ViewfinderFrame, Center, FVector2D(0.5f, 0.5f), FVector2D(FrameWidth, FrameWidth / ViewfinderAspect), false);
}

// ---------- 필름 감는 중 ----------

void ULCOCameraUIWidget::BuildWindTicks()
{
	WindTicks.Reset();
	if (!Canvas_WindTicks || !WidgetTree)
	{
		return;
	}

	// 디자이너에서 직접 만든 눈금이 있으면 그대로 사용
	if (Canvas_WindTicks->GetChildrenCount() > 0)
	{
		for (int32 i = 0; i < Canvas_WindTicks->GetChildrenCount(); ++i)
		{
			WindTicks.Add(Canvas_WindTicks->GetChildAt(i));
		}
		return;
	}

	const int32 Count = FMath::Max(4, WindTickCount);
	const float Center = WindTickRadius + WindTickSize.Y;
	for (int32 i = 0; i < Count; ++i)
	{
		UImage* Tick = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Tick->SetColorAndOpacity(WindTickColor);
		Tick->SetVisibility(ESlateVisibility::HitTestInvisible);

		const float AngleDeg = 360.f * i / Count;
		const float AngleRad = FMath::DegreesToRadians(AngleDeg);
		if (UCanvasPanelSlot* TickSlot = Canvas_WindTicks->AddChildToCanvas(Tick))
		{
			TickSlot->SetAutoSize(false);
			TickSlot->SetSize(WindTickSize);
			TickSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			TickSlot->SetPosition(FVector2D(Center + WindTickRadius * FMath::Sin(AngleRad), Center - WindTickRadius * FMath::Cos(AngleRad)));
		}
		Tick->SetRenderTransformAngle(AngleDeg);
		WindTicks.Add(Tick);
	}
}

void ULCOCameraUIWidget::UpdateFilmWind(float DeltaTime)
{
	const ULCOCameraCaptureComponent* CaptureComponent = GetCaptureComponent();
	const float Remaining = CaptureComponent ? CaptureComponent->GetCooldownRemaining() : 0.f;
	const float Total = CaptureComponent ? CaptureComponent->CaptureCooldown : 0.f;
	if (bWinding && (Remaining <= 0.f || Total <= 0.f))
	{
		bWinding = false;
		StopFilmWindSound(FilmWindFadeOutTime);
	}

	// 부드럽게 나타났다 사라짐
	WindPanelOpacity = FMath::FInterpConstantTo(WindPanelOpacity, bWinding ? 1.f : 0.f, DeltaTime, 4.f);
	if (FilmWindPanel)
	{
		FilmWindPanel->SetRenderOpacity(WindPanelOpacity);
		const ESlateVisibility Wanted = WindPanelOpacity > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (FilmWindPanel->GetVisibility() != Wanted)
		{
			FilmWindPanel->SetVisibility(Wanted);
		}
	}
	if (WindPanelOpacity <= 0.f)
	{
		return;
	}

	// 감긴 만큼 눈금이 밝아지고, 링은 계속 돌아감
	const float Progress = Total > 0.f ? 1.f - FMath::Clamp(Remaining / Total, 0.f, 1.f) : 1.f;
	const int32 Lit = FMath::RoundToInt(Progress * WindTicks.Num());
	for (int32 i = 0; i < WindTicks.Num(); ++i)
	{
		SetWidgetOpacity(WindTicks[i], i < Lit ? 1.f : WindTickDimOpacity);
	}

	if (Canvas_WindTicks && bWinding)
	{
		WindAngle = FMath::Fmod(WindAngle + WindRotateSpeed * DeltaTime, 360.f);
		Canvas_WindTicks->SetRenderTransformAngle(WindAngle);
	}
}

// ---------- 소리 ----------

void ULCOCameraUIWidget::StartFocusLockSound()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	World->GetTimerManager().ClearTimer(FocusLockFadeOutTimerHandle);
	UAudioComponent* Audio = FocusLockAudio.Get();
	if (Audio && Audio->IsPlaying())
	{
		if (bFocusLockFadingOut)
		{
			Audio->FadeIn(0.05f, FocusLockVolume);
			bFocusLockFadingOut = false;
		}
	}
	else
	{
		const double Now = FPlatformTime::Seconds();
		if (FocusLockSound.IsNull() || (LastFocusLockStartTime >= 0.0
			&& Now - LastFocusLockStartTime < FocusLockRetriggerCooldown))
		{
			return;
		}

		USoundBase* Sound = FocusLockSound.LoadSynchronous();
		if (!Sound)
		{
			return;
		}

		Audio = UGameplayStatics::SpawnSound2D(this, Sound, FocusLockVolume, FocusLockPitch, 0.f, nullptr,
			/*bPersistAcrossLevelTransition*/ false, /*bAutoDestroy*/ true);
		if (!Audio)
		{
			return;
		}
		Audio->bIsUISound = true;
		FocusLockAudio = Audio;
		LastFocusLockStartTime = FPlatformTime::Seconds();
		bFocusLockFadingOut = false;
	}

	if (FocusLockPlayTime > 0.f)
	{
		World->GetTimerManager().SetTimer(FocusLockFadeOutTimerHandle, this,
			&ULCOCameraUIWidget::FadeOutFocusLockSound, FocusLockPlayTime, false);
	}
	else
	{
		FadeOutFocusLockSound();
	}
}

void ULCOCameraUIWidget::StopFocusLockSound(float FadeTime)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FocusLockFadeOutTimerHandle);
	}

	if (UAudioComponent* Audio = FocusLockAudio.Get())
	{
		if (Audio->IsPlaying())
		{
			if (FadeTime > 0.f)
			{
				Audio->FadeOut(FadeTime, 0.f);
				bFocusLockFadingOut = true;
				return;
			}
			Audio->Stop();
		}
	}
	FocusLockAudio.Reset();
	bFocusLockFadingOut = false;
}

void ULCOCameraUIWidget::FadeOutFocusLockSound()
{
	StopFocusLockSound(FocusLockFadeOutTime);
}

void ULCOCameraUIWidget::StartFilmWindSound()
{
	// 연달아 찍으면 이전 소리는 끊고 처음부터
	StopFilmWindSound(0.f);
	if (!FilmWindSound)
	{
		return;
	}

	FilmWindAudio = UGameplayStatics::CreateSound2D(this, FilmWindSound, FilmWindVolume, 1.f, 0.f, nullptr,
		/*bPersistAcrossLevelTransition*/ false, /*bAutoDestroy*/ true);
	if (FilmWindAudio)
	{
		FilmWindAudio->bIsUISound = true;
		FilmWindAudio->Play();
	}
}

void ULCOCameraUIWidget::StopFilmWindSound(float FadeTime)
{
	if (FilmWindAudio && FilmWindAudio->IsPlaying())
	{
		if (FadeTime > 0.f)
		{
			FilmWindAudio->FadeOut(FadeTime, 0.f);
		}
		else
		{
			FilmWindAudio->Stop();
		}
	}
	FilmWindAudio = nullptr;
}

// ---------- 촬영 순간 ----------

void ULCOCameraUIWidget::PlayCaptureFlash(bool bSuccess)
{
	if (!bSuccess && !bFlashOnFailedShot)
	{
		return;
	}

	// 셔터 소리 (UI 소리: 일시정지 중에도 들림)
	if (ShutterSound)
	{
		UGameplayStatics::PlaySound2D(this, ShutterSound, ShutterVolume, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}

	if (bSuccess)
	{
		bWinding = true;
		StartFilmWindSound();
	}

	// 사진이 어두운 곳이면 플래시를 약하게 (실패 샷은 기본 세기)
	const ULCOPhotoSubsystem* PhotoSubsystem = bSuccess ? ULCOPhotoSubsystem::Get(this) : nullptr;
	const bool bDark = PhotoSubsystem && PhotoSubsystem->GetLastPhotoLuminance() < DarkLuminanceThreshold;
	FlashPeak = bDark ? FlashDarkOpacity : FlashOpacity;

	bFlashUsesWhite = FlashStyle != ELCOCameraFlashStyle::Blackout;
	bFlashUsesShutter = FlashStyle != ELCOCameraFlashStyle::Flash;
	FlashTime = 0.f;
	bFlashPlaying = true;

	for (UWidget* Overlay : { Img_Flash.Get(), Img_Shutter.Get() })
	{
		if (Overlay)
		{
			Overlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	UpdateFlash(0.f);
}

void ULCOCameraUIWidget::UpdateFlash(float DeltaTime)
{
	if (!bFlashPlaying)
	{
		return;
	}

	FlashTime += DeltaTime;

	float ShutterOpacity = 0.f;
	float WhiteOpacity = 0.f;
	const float CloseTime = bFlashUsesShutter ? ShutterCloseTime : 0.f;

	if (FlashTime < CloseTime)
	{
		// 셔터 닫힘
		ShutterOpacity = 1.f;
	}
	else
	{
		const float Alpha = FMath::Clamp((FlashTime - CloseTime) / FlashFadeTime, 0.f, 1.f);
		const float Fade = FMath::Square(1.f - Alpha); // 처음에 확 빠지고 끝은 천천히
		if (bFlashUsesWhite)
		{
			WhiteOpacity = FlashPeak * Fade;
		}
		else
		{
			// 블랙아웃: 검은 화면이 빠짐
			ShutterOpacity = Fade;
		}

		if (Alpha >= 1.f)
		{
			bFlashPlaying = false;
		}
	}

	SetWidgetOpacity(Img_Shutter, ShutterOpacity);
	SetWidgetOpacity(Img_Flash, WhiteOpacity);

	if (!bFlashPlaying)
	{
		for (UWidget* Overlay : { Img_Flash.Get(), Img_Shutter.Get() })
		{
			if (Overlay)
			{
				Overlay->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}
}
