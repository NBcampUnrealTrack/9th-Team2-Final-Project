#include "UI/LCOCameraUIWidget.h"

#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UI/LCOMonologueSubsystem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "UI/LCOUIWidgetLookup.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"

ULCOCameraUIWidget::ULCOCameraUIWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 기본 키 (WBP 클래스 디폴트에서 변경 가능)
	FailMessageKeys.Add(ELCOCameraCaptureResult::NoTarget,        TEXT("CAMERA_FAIL_NO_TARGET"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::Cooldown,        TEXT("CAMERA_FAIL_COOLDOWN"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::AlreadyCaptured, TEXT("CAMERA_FAIL_ALREADY_CAPTURED"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::InvalidData,     TEXT("CAMERA_FAIL_ERROR"));
	FailMessageKeys.Add(ELCOCameraCaptureResult::SystemError,     TEXT("CAMERA_FAIL_ERROR"));
}

void ULCOCameraUIWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 시작 시 전부 숨김
	SetPhotoPanelVisible(false);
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

	if (Txt_CloseHint)
	{
		Txt_CloseHint->SetText(GetUIText(TEXT("CAMERA_PHOTO_CLOSE_HINT")));
	}

	BindCloseInput();
}

void ULCOCameraUIWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PhotoTimerHandle);
		World->GetTimerManager().ClearTimer(MessageTimerHandle);
	}

	UnbindCloseInput();
	StopFilmWindSound(0.f);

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
		UpdateCooldownBar();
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

// ---------- 사진 팝업 ----------

void ULCOCameraUIWidget::ShowPhoto(FName CaptureID, UTexture2D* PhotoImage, const FText& Title, const FText& Description)
{
	if (Img_Photo)
	{
		Img_Photo->SetBrushFromTexture(PhotoImage, false);
	}

	if (Txt_PhotoTitle)
	{
		Txt_PhotoTitle->SetText(Title);
	}

	if (Txt_PhotoDescription)
	{
		Txt_PhotoDescription->SetText(Description);
	}

	// 성공 팝업이 뜨면 실패 문구는 정리
	HideMessage();

	SetPhotoPanelVisible(true);
	bPhotoVisible = true;

	// 자동 닫힘 타이머 (이미 떠 있던 경우에도 재시작)
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PhotoTimerHandle);

		if (PhotoDisplayTime > 0.f)
		{
			World->GetTimerManager().SetTimer(PhotoTimerHandle, this, &ThisClass::HidePhoto, PhotoDisplayTime, false);
		}
	}

	BP_OnPhotoShown(CaptureID);
}

void ULCOCameraUIWidget::HidePhoto()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PhotoTimerHandle);
	}

	if (!bPhotoVisible)
	{
		return;
	}

	SetPhotoPanelVisible(false);
	bPhotoVisible = false;

	BP_OnPhotoHidden();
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

// ---------- 닫기 키 ----------

void ULCOCameraUIWidget::BindCloseInput()
{
	if (bCloseInputBound || !ClosePhotoAction)
	{
		return;
	}

	APlayerController* PlayerController = GetOwningPlayer();
	UEnhancedInputComponent* EIC = PlayerController ? Cast<UEnhancedInputComponent>(PlayerController->InputComponent) : nullptr;
	if (!EIC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOCameraUIWidget] EnhancedInputComponent not found - 닫기 키 바인딩 실패 (자동 닫힘만 동작)"));
		return;
	}

	CloseBindingHandle = EIC->BindAction(ClosePhotoAction, ETriggerEvent::Started, this, &ThisClass::HandleClosePressed).GetHandle();
	bCloseInputBound = true;
}

void ULCOCameraUIWidget::UnbindCloseInput()
{
	if (!bCloseInputBound)
	{
		return;
	}

	APlayerController* PlayerController = GetOwningPlayer();
	if (UEnhancedInputComponent* EIC = PlayerController ? Cast<UEnhancedInputComponent>(PlayerController->InputComponent) : nullptr)
	{
		EIC->RemoveBindingByHandle(CloseBindingHandle);
	}

	bCloseInputBound = false;
	CloseBindingHandle = 0;
}

void ULCOCameraUIWidget::HandleClosePressed()
{
	// 팝업이 없을 때는 아무것도 하지 않음 (같은 키를 다른 기능과 공유해도 안전)
	if (bPhotoVisible)
	{
		HidePhoto();
	}
}

// ---------- 내부 ----------

void ULCOCameraUIWidget::SetPhotoPanelVisible(bool bVisible)
{
	if (PhotoPanel)
	{
		PhotoPanel->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULCOCameraUIWidget::SetMessagePanelVisible(bool bVisible)
{
	UWidget* Target = MessagePanel ? MessagePanel.Get() : static_cast<UWidget*>(Txt_CaptureMessage.Get());
	if (Target)
	{
		Target->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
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

void ULCOCameraUIWidget::UpdateCooldownBar()
{
	if (!Bar_CaptureCooldown)
	{
		return;
	}

	const ULCOCameraCaptureComponent* CaptureComponent = GetCaptureComponent();
	const float Remaining = CaptureComponent ? CaptureComponent->GetCooldownRemaining() : 0.f;
	if (!CaptureComponent || Remaining <= 0.f || CaptureComponent->CaptureCooldown <= 0.f)
	{
		Bar_CaptureCooldown->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	Bar_CaptureCooldown->SetPercent(1.f - FMath::Clamp(Remaining / CaptureComponent->CaptureCooldown, 0.f, 1.f));
	Bar_CaptureCooldown->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULCOCameraUIWidget::ResetAimDisplay()
{
	ApplyAimState(false, true);

	CurrentAimState = ELCOCameraAimState::None;
	bFocusLocked = false;
	FocusAlpha = 0.f;
	UpdateFocusVisual(0.f);

	if (Bar_CaptureCooldown)
	{
		Bar_CaptureCooldown->SetVisibility(ESlateVisibility::Collapsed);
	}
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

void ULCOCameraUIWidget::UpdateViewfinderLayout(const FVector2D& ViewSize)
{
	if (ViewSize.X <= 0.f || ViewSize.Y <= 0.f)
	{
		return;
	}

	// 디자이너 배치 기억 (기둥 폭을 바꾸기 전에 한 번)
	UCanvasPanelSlot* WindSlot = FilmWindPanel ? Cast<UCanvasPanelSlot>(FilmWindPanel->Slot) : nullptr;
	if (!bLayoutBaseCaptured)
	{
		bLayoutBaseCaptured = true;
		DesignPillarWidth = SizeBox_PillarL ? SizeBox_PillarL->GetWidthOverride() : 0.f;
		PillarWidth = DesignPillarWidth;
		if (WindSlot)
		{
			FilmWindBasePos = WindSlot->GetPosition();
		}
	}

	// 창 가로 = 세로 x 비율, 남는 양옆은 검은 기둥
	const float WindowWidth = FMath::Min(ViewSize.X, ViewSize.Y * ViewfinderAspect);
	const float NewPillar = FMath::Max(0.f, (ViewSize.X - WindowWidth) * 0.5f);
	if (!FMath::IsNearlyEqual(NewPillar, PillarWidth, 0.5f))
	{
		PillarWidth = NewPillar;
		for (USizeBox* Pillar : { SizeBox_PillarL.Get(), SizeBox_PillarR.Get() })
		{
			if (Pillar)
			{
				Pillar->SetWidthOverride(PillarWidth);
			}
		}
	}

	// 촬영 모드에서 기둥 폭이 디자이너와 다를 때만 그 차이만큼 좌우 보정 (16:9면 0)
	const float PillarDelta = bCameraMode ? (PillarWidth - DesignPillarWidth) : 0.f;

	if (WindSlot)
	{
		const FVector2D Wanted = FilmWindBasePos + FVector2D(PillarDelta, 0.f);
		if (!WindSlot->GetPosition().Equals(Wanted, 0.5f))
		{
			WindSlot->SetPosition(Wanted);
		}
	}

	// HUD 알림 목록 (WBP_HUD에서 놓은 위치 기준)
	if (!bMoveNotificationsWithViewfinder)
	{
		return;
	}

	if (!NotificationContainer.IsValid())
	{
		NotificationSearchCooldown -= FApp::GetDeltaTime();
		if (NotificationSearchCooldown > 0.f)
		{
			return;
		}
		NotificationSearchCooldown = 1.f;

		UWidget* Found = LCOUIWidgetLookup::FindChildInPlayerWidgets(GetOwningPlayer(), NotificationHudName, NotificationContainerName);
		if (UCanvasPanelSlot* FoundSlot = Found ? Cast<UCanvasPanelSlot>(Found->Slot) : nullptr)
		{
			NotificationBasePos = FoundSlot->GetPosition();
			NotificationContainer = Found;
		}
	}

	if (UCanvasPanelSlot* NotifySlot = NotificationContainer.IsValid() ? Cast<UCanvasPanelSlot>(NotificationContainer->Slot) : nullptr)
	{
		const FVector2D Wanted = NotificationBasePos + FVector2D(PillarDelta, 0.f);
		if (!NotifySlot->GetPosition().Equals(Wanted, 0.5f))
		{
			NotifySlot->SetPosition(Wanted);
		}
	}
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
