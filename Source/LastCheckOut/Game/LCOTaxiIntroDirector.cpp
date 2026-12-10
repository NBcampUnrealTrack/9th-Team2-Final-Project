#include "Game/LCOTaxiIntroDirector.h"
#include "UI/LCONameInputWidget.h"
#include "Player/LCOPlayerController.h"
#include "Core/LCOAudio.h"
#include "Game/LCOGameMode.h"
#include "Game/LCOTaxiScrollSegment.h"
#include "Game/LCOArrivalCinematic.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Story/LCOStorySubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraShakeBase.h"
#include "TimerManager.h"

namespace
{
	ULCODialogueSubsystem* GetDialogueSubsystem(const UObject* WorldContextObject)
	{
		APlayerController* PlayerController = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
		ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
		return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	}

	// 인트로 동안 퀵슬롯 HUD 숨김
	void SetQuickSlotHUDHidden(const UObject* WorldContextObject, bool bHidden)
	{
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(WorldContextObject, 0);
		if (ULCOQuickSlotComponent* QuickSlot = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr)
		{
			QuickSlot->SetHUDHiddenByCutscene(bHidden);
		}
	}
}

ALCOTaxiIntroDirector::ALCOTaxiIntroDirector()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALCOTaxiIntroDirector::BeginPlay()
{
	Super::BeginPlay();

	// 이미 본 인트로면 건너뜀
	ULCOStorySubsystem* StorySubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!PlayedStateFlag.IsNone() && StorySubsystem && StorySubsystem->HasStateFlag(PlayedStateFlag))
	{
		HideActorsAfterIntro();
		// Log Test
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Already played (%s) -> skip"), *PlayedStateFlag.ToString());
		return;
	}

	SetIntroInputRestricted(true);
	SetQuickSlotHUDHidden(this, true);

	// 창밖 배경 조각 (로딩 화면 동안 미리 배치)
	SpawnScrollSegments();

	// 좌석: 캐릭터 움직임 끄기 (중력으로 떨어지지 않게)
	if (bFreezeCharacter)
	{
		ACharacter* PlayerCharacter = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (PlayerCharacter && PlayerCharacter->GetCharacterMovement())
		{
			PlayerCharacter->GetCharacterMovement()->DisableMovement();
			bCharacterFrozen = true;
		}
	}

	// 이동 · 시점 잠금은 다음 프레임에 (PlayerController BeginPlay가 입력 잠금을 초기화하므로)
	LockInputTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::LockPlayerInput);

	// 페이드 인 전까지 검은 화면 유지 (카메라 설정이라 입력 초기화와 무관, 바로 적용)
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (bStartScreenBlack && PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	}

	// 택시 출발 사운드 (대사 확인 시점) / 터널 등장 (대사 표시 시점)
	if (ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(this))
	{
		DialogueSubsystem->OnDialogueNodeConfirmed.AddUniqueDynamic(this, &ThisClass::HandleDialogueNodeConfirmed);
		DialogueSubsystem->OnDialogueNodeEntered.AddUniqueDynamic(this, &ThisClass::HandleDialogueNodeEntered);
	}

	// 터널은 대사가 나올 때까지 숨김
	if (bHideTunnelUntilTriggered && !TunnelNodeID.IsNone() && IsValid(TunnelActor))
	{
		TunnelActor->SetActorHiddenInGame(true);
	}

	ULCOLoadingSubsystem* LoadingSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>() : nullptr;
	if (bWaitForLoadingScreen && LoadingSubsystem && LoadingSubsystem->IsLoading())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Waiting for loading screen"));
		LoadingSubsystem->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
		LoadingSubsystem->OnLoadingFinished.AddDynamic(this, &ThisClass::HandleLoadingFinished);
		return;
	}

	ScheduleIntroDialogue();
}

void ALCOTaxiIntroDirector::HandleLoadingFinished(bool bSuccess)
{
	if (ULCOLoadingSubsystem* LoadingSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>() : nullptr)
	{
		LoadingSubsystem->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Loading finished (Success = %s) -> Start dialogue in %.1fs"),
		bSuccess ? TEXT("true") : TEXT("false"), StartDelay);
	ScheduleIntroDialogue();
}

void ALCOTaxiIntroDirector::ScheduleIntroDialogue()
{
	// 화면이 보이는 시점부터 달리는 중
	StartDrivingEffects();

	GetWorldTimerManager().SetTimer(StartDialogueTimerHandle, this, &ThisClass::BeginIntroSequence, StartDelay, false);
}

void ALCOTaxiIntroDirector::BeginIntroSequence()
{
	// Retry after controller creation when BeginPlay had no local controller yet.
	SetIntroInputRestricted(true);
	// BeginPlay 때 폰이 아직 없었을 수 있어서 한 번 더
	SetQuickSlotHUDHidden(this, true);

	if (IsValid(ArrivalCinematic))
	{
		if (bArrivalSequenceStarted) return;
		bArrivalSequenceStarted = true;
		bArrivalCinematicReady = false;
		// Create the overlay before starting the cinematic: missing/zero-length shots may notify synchronously.
		bLocationCaptionFinished = !StartLocationCaption(true);
		ArrivalCinematic->OnReadyForDialogue.AddUniqueDynamic(this, &ThisClass::HandleArrivalCinematicReady);
		ArrivalCinematic->OnPullBackStarted.AddUniqueDynamic(this, &ThisClass::HandleArrivalPullBackStarted);
		ArrivalCinematic->StartCinematic(true);
		TriggerArrivalFadeIn();
		return;
	}

	// Without a cinematic, retain the black-screen caption -> fade-in -> dialogue ordering.
	if (bStartScreenBlack && StartLocationCaption(false)) return;
	ContinueIntroSequence();
}

bool ALCOTaxiIntroDirector::StartLocationCaption(bool bHoldCaption)
{
	if (bLocationCaptionShown || !LocationCaptionClass || LocationCaptionLines.IsEmpty()) return false;
	bLocationCaptionShown = true;
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	LocationCaptionWidget = PlayerController ? CreateWidget<ULCOLocationCaptionWidget>(PlayerController, LocationCaptionClass) : nullptr;
	if (!LocationCaptionWidget)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Location caption widget creation failed -> skip"));
		return false;
	}

	LocationCaptionWidget->bHoldUntilDismissed = bHoldCaption;
	LocationCaptionWidget->AddToViewport(50);
	LocationCaptionWidget->OnCaptionFinished.AddUniqueDynamic(this, &ThisClass::HandleLocationCaptionFinished);
	LocationCaptionWidget->StartCaption(LocationCaptionLines, ClockStartHour * 3600 + ClockStartMinute * 60 + ClockStartSecond);
	return true;
}

void ALCOTaxiIntroDirector::HandleLocationCaptionFinished()
{
	if (LocationCaptionWidget)
	{
		LocationCaptionWidget->OnCaptionFinished.RemoveDynamic(this, &ThisClass::HandleLocationCaptionFinished);
		LocationCaptionWidget->RemoveFromParent();
		LocationCaptionWidget = nullptr;
	}

	if (bArrivalSequenceStarted)
	{
		bLocationCaptionFinished = true;
		TryStartArrivalDialogue();
		return;
	}
	ContinueIntroSequence();
}

void ALCOTaxiIntroDirector::ContinueIntroSequence()
{
	if (!bStartScreenBlack)
	{
		StartIntroDialogue();
		return;
	}

	// 대사를 넘길 때 페이드 인: 검은 화면 그대로 대화 시작
	if (!FadeInNodeID.IsNone())
	{
		StartIntroDialogue();
		return;
	}

	// 페이드 인이 끝난 뒤 대화 시작
	TriggerArrivalFadeIn();

	if (ArrivalFadeInDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(ArrivalFadeTimerHandle, this, &ThisClass::StartIntroDialogue, 
			ArrivalFadeInDuration, false);
	}
	else
	{
		StartIntroDialogue();
	}
}

void ALCOTaxiIntroDirector::HandleArrivalCinematicReady()
{
	if (IsValid(ArrivalCinematic))
	{
		ArrivalCinematic->OnReadyForDialogue.RemoveDynamic(this, &ThisClass::HandleArrivalCinematicReady);
	}
	bArrivalCinematicReady = true;
	TryStartArrivalDialogue();
}

void ALCOTaxiIntroDirector::HandleArrivalPullBackStarted()
{
	if (IsValid(ArrivalCinematic))
	{
		ArrivalCinematic->OnPullBackStarted.RemoveDynamic(this, &ThisClass::HandleArrivalPullBackStarted);
	}
	if (!LocationCaptionWidget) return;
	if (CaptionDismissDelayAfterPullBack <= 0.f)
	{
		DismissArrivalCaption();
	}
	else
	{
		GetWorldTimerManager().SetTimer(CaptionDismissTimerHandle, this, &ThisClass::DismissArrivalCaption,
			CaptionDismissDelayAfterPullBack, false);
	}
}

void ALCOTaxiIntroDirector::DismissArrivalCaption()
{
	GetWorldTimerManager().ClearTimer(CaptionDismissTimerHandle);
	if (LocationCaptionWidget)
	{
		LocationCaptionWidget->DismissCaption(CaptionDismissFadeTime);
	}
	else
	{
		bLocationCaptionFinished = true;
		TryStartArrivalDialogue();
	}
}

void ALCOTaxiIntroDirector::TryStartArrivalDialogue()
{
	if (!bArrivalSequenceStarted || !bArrivalCinematicReady || !bLocationCaptionFinished
		|| bArrivalDialogueRequested || bInputUnlockRequested) return;
	bArrivalDialogueRequested = true;
	StartIntroDialogue();
}

void ALCOTaxiIntroDirector::TriggerArrivalFadeIn()
{
	if (bArrivalFadePlayed)
	{
		return;
	}
	bArrivalFadePlayed = true;

	PlayTaxiArrivalFadeIn();

	// 페이드 인이 끝나면 브금
	if (ArrivalFadeInDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(ArrivalBGMTimerHandle, this, &ThisClass::PlayArrivalBGM, 
			ArrivalFadeInDuration, false);
	}
	else
	{
		PlayArrivalBGM();
	}
}

void ALCOTaxiIntroDirector::PlayArrivalBGM_Implementation()
{
	if (!ArrivalBGM)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] PlayArrivalBGM: ArrivalBGM is not set"));
		return;
	}

	ArrivalBGMComponent = LCOAudio::CreateGameplaySound2D(this, ArrivalBGM, ArrivalBGMVolume,
		1.f, 0.f, nullptr, false, true);
	
	if (!ArrivalBGMComponent)
	{
		return;
	}

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] PlayArrivalBGM: %s"), *ArrivalBGM->GetName());

	if (ArrivalBGMFadeInTime > 0.f)
	{
		ArrivalBGMComponent->FadeIn(ArrivalBGMFadeInTime, 1.f);
	}
	else
	{
		ArrivalBGMComponent->Play();
	}
}

void ALCOTaxiIntroDirector::PlayTaxiArrivalFadeIn_Implementation()
{
	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] PlayTaxiArrivalFadeIn (%.1fs)"), ArrivalFadeInDuration);

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->StartCameraFade(1.f, 0.f, 
			ArrivalFadeInDuration, FLinearColor::Black, false, false);
	}
}

void ALCOTaxiIntroDirector::HandleDialogueNodeConfirmed(FName ConfirmedDialogueID, FName NodeID)
{
	// 다른 NPC 대화는 무시
	if (ConfirmedDialogueID != DialogueID)
	{
		return;
	}

	if (ConfirmedDialogueID == TEXT("TaxiDriver") && NodeID == TEXT("NAME_01") && !NameInputWidget)
	{
		ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this);
		APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
		NameInputWidget = PC ? CreateWidget<ULCONameInputWidget>(PC, ULCONameInputWidget::StaticClass()) : nullptr;
		if (NameInputWidget && Dialogue && Dialogue->WaitForExternalInput(this, ConfirmedDialogueID, NodeID))
		{
			NameInputWidget->OnNameConfirmed.AddUniqueDynamic(this, &ThisClass::HandleNameConfirmed);
			NameInputWidget->AddToViewport(1000);
		}
		else
		{
			NameInputWidget = nullptr;
			UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Name input unavailable; retain current name"));
		}
	}

	// 검은 화면 대사를 넘길 때 페이드 인
	if (bStartScreenBlack && !FadeInNodeID.IsNone() && NodeID == FadeInNodeID)
	{
		TriggerArrivalFadeIn();
	}

	// 택시 출발 사운드 (한 번만)
	if (!bDepartureSoundPlayed && NodeID == DepartureSoundNodeID)
	{
		bDepartureSoundPlayed = true;
		PlayTaxiDepartureSound();
	}
}

void ALCOTaxiIntroDirector::HandleNameConfirmed()
{
	CloseNameInput();
	if (ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this)) Dialogue->ResumeExternalInput(this);
}

void ALCOTaxiIntroDirector::CloseNameInput()
{
	if (!NameInputWidget) return;
	NameInputWidget->OnNameConfirmed.RemoveDynamic(this, &ThisClass::HandleNameConfirmed);
	NameInputWidget->RemoveFromParent();
	NameInputWidget = nullptr;
}

void ALCOTaxiIntroDirector::HandleDialogueNodeEntered(FName EnteredDialogueID, FName NodeID)
{
	if (EnteredDialogueID != DialogueID || bTunnelStarted || TunnelNodeID.IsNone() || NodeID != TunnelNodeID)
	{
		return;
	}

	StartTunnelApproach();
}

void ALCOTaxiIntroDirector::StartTunnelApproach()
{
	if (!IsValid(TunnelActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] StartTunnelApproach: TunnelActor is not set"));
		return;
	}

	bTunnelStarted = true;
	TunnelActor->SetActorHiddenInGame(false);

	// 이동 거리가 없으면 시간으로 터널 진입 판단
	if (TunnelMoveDistance <= 0.f)
	{
		if (TunnelEnterDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(TunnelEnterTimerHandle, this, &ThisClass::HandleTaxiEnteredTunnel, TunnelEnterDelay, false);
		}
		else
		{
			HandleTaxiEnteredTunnel();
		}
	}

	if (TunnelMoveSpeed <= 0.f || TunnelMoveDirection.IsNearlyZero())
	{
		return;
	}

	TunnelMovedDistance = 0.f;
	TunnelLastMoveTime = GetWorld()->GetTimeSeconds();

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Tunnel approach start (%.0f cm/s)"), TunnelMoveSpeed);

	GetWorldTimerManager().SetTimer(TunnelMoveTimerHandle, this, &ThisClass::TickTunnelApproach, 0.01f, true);
}

void ALCOTaxiIntroDirector::TickTunnelApproach()
{
	if (!IsValid(TunnelActor))
	{
		GetWorldTimerManager().ClearTimer(TunnelMoveTimerHandle);
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	const float DeltaSeconds = Now - TunnelLastMoveTime;
	TunnelLastMoveTime = Now;

	float Step = TunnelMoveSpeed * DeltaSeconds;
	if (TunnelMoveDistance > 0.f)
	{
		Step = FMath::Min(Step, TunnelMoveDistance - TunnelMovedDistance);
	}

	TunnelActor->AddActorWorldOffset(TunnelMoveDirection.GetSafeNormal() * Step);
	TunnelMovedDistance += Step;

	if (TunnelMoveDistance > 0.f && TunnelMovedDistance >= TunnelMoveDistance)
	{
		GetWorldTimerManager().ClearTimer(TunnelMoveTimerHandle);
		HandleTaxiEnteredTunnel();
	}
}

void ALCOTaxiIntroDirector::PlayTaxiDepartureSound_Implementation()
{
	if (!TaxiDepartureSound)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] PlayTaxiDepartureSound: TaxiDepartureSound is not set"));
		return;
	}

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] PlayTaxiDepartureSound: %s"), *TaxiDepartureSound->GetName());
	LCOAudio::PlayGameplaySound2D(this, TaxiDepartureSound, DepartureSoundVolume);
}

void ALCOTaxiIntroDirector::SetIntroInputRestricted(bool bRestricted)
{
	if (!bRestricted)
	{
		if (ALCOPlayerController* LCOPC = IntroRestrictionController.Get())
		{
			LCOPC->SetDialogueLogBlocked(false, this);
			LCOPC->SetActionRestricted(false, this);
		}
		IntroRestrictionController.Reset();
		return;
	}
	if (bInputUnlockRequested) return;
	ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!LCOPC || !LCOPC->IsLocalController()) return;
	if (ALCOPlayerController* PreviousController = IntroRestrictionController.Get(); PreviousController && PreviousController != LCOPC)
	{
		PreviousController->SetDialogueLogBlocked(false, this);
		PreviousController->SetActionRestricted(false, this);
	}
	IntroRestrictionController = LCOPC;
	LCOPC->SetActionRestricted(true, this);
	LCOPC->SetDialogueLogBlocked(true, this);
}

void ALCOTaxiIntroDirector::LockPlayerInput()
{
	if (bInputLocked || bInputUnlockRequested)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		return;
	}

	LockedPlayerController = PlayerController;
	SetIntroInputRestricted(true);
	if (bLockPlayerMovement)
	{
		PlayerController->SetIgnoreMoveInput(true);
	}
	if (bLockPlayerLook)
	{
		PlayerController->SetIgnoreLookInput(true);
	}
	bInputLocked = bLockPlayerMovement || bLockPlayerLook;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Player input locked (Move = %s, Look = %s)"),
		bLockPlayerMovement ? TEXT("true") : TEXT("false"), bLockPlayerLook ? TEXT("true") : TEXT("false"));

	// PlayerController BeginPlay가 시점 각도를 설정한 뒤에 적용
	ApplySeatedLookLimit();
}

void ALCOTaxiIntroDirector::ApplySeatedLookLimit()
{
	if (!bLimitSeatedLook || bSeatedLookLimited)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager : nullptr;
	if (!CameraManager)
	{
		return;
	}

	SavedViewYawMin = CameraManager->ViewYawMin;
	SavedViewYawMax = CameraManager->ViewYawMax;
	SavedViewPitchMin = CameraManager->ViewPitchMin;
	SavedViewPitchMax = CameraManager->ViewPitchMax;

	// 시작 방향 기준 좌우 SeatedYawRange
	const float StartYaw = PlayerController->GetControlRotation().Yaw;
	CameraManager->ViewYawMin = StartYaw - SeatedYawRange;
	CameraManager->ViewYawMax = StartYaw + SeatedYawRange;
	CameraManager->ViewPitchMin = SeatedPitchMin;
	CameraManager->ViewPitchMax = SeatedPitchMax;
	bSeatedLookLimited = true;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Seated look limit: Yaw %.0f ~ %.0f, Pitch %.0f ~ %.0f"),
		CameraManager->ViewYawMin, CameraManager->ViewYawMax, SeatedPitchMin, SeatedPitchMax);
}

void ALCOTaxiIntroDirector::RestoreSeatedLookLimit()
{
	if (!bSeatedLookLimited)
	{
		return;
	}
	bSeatedLookLimited = false;

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager : nullptr)
	{
		CameraManager->ViewYawMin = SavedViewYawMin;
		CameraManager->ViewYawMax = SavedViewYawMax;
		CameraManager->ViewPitchMin = SavedViewPitchMin;
		CameraManager->ViewPitchMax = SavedViewPitchMax;
	}
}

void ALCOTaxiIntroDirector::BeginLookAtDriver()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController || !IsValid(DriverLookTarget))
	{
		bLookAtDriverDone = true;
		StartIntroDialogue();
		return;
	}

	// 회전 중에는 마우스 시점 입력 막기 (대화가 끝날 때까지 유지)
	if (!bLookLockedByDriver)
	{
		LockedPlayerController = PlayerController;
		SetIntroInputRestricted(true);
		PlayerController->SetIgnoreLookInput(true);
		bLookLockedByDriver = true;
	}

	LookAtStartRotation = PlayerController->GetControlRotation();
	LookAtStartTime = GetWorld()->GetTimeSeconds();

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Look at driver: %s (%.1fs)"), *DriverLookTarget->GetName(), LookAtDriverDuration);

	GetWorldTimerManager().SetTimer(LookAtDriverTimerHandle, this, &ThisClass::TickLookAtDriver, 0.01f, true);
	TickLookAtDriver();
}

void ALCOTaxiIntroDirector::TickLookAtDriver()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController || !IsValid(DriverLookTarget))
	{
		GetWorldTimerManager().ClearTimer(LookAtDriverTimerHandle);
		bLookAtDriverDone = true;
		StartIntroDialogue();
		return;
	}

	const float Elapsed = GetWorld()->GetTimeSeconds() - LookAtStartTime;
	const float Alpha = LookAtDriverDuration > 0.f ? FMath::Clamp(Elapsed / LookAtDriverDuration, 0.f, 1.f) : 1.f;

	// 처음과 끝이 느린 곡선
	const float EasedAlpha = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);

	const FVector CameraLocation = PlayerController->PlayerCameraManager
		? PlayerController->PlayerCameraManager->GetCameraLocation()
		: PlayerController->GetPawn() ? PlayerController->GetPawn()->GetPawnViewLocation() : GetActorLocation();
	const FRotator TargetRotation = (DriverLookTarget->GetActorLocation() - CameraLocation).Rotation();

	FRotator NewRotation = FQuat::Slerp(LookAtStartRotation.Quaternion(), TargetRotation.Quaternion(), EasedAlpha).Rotator();
	NewRotation.Roll = 0.f;
	PlayerController->SetControlRotation(NewRotation);

	if (Alpha < 1.f)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(LookAtDriverTimerHandle);
	bLookAtDriverDone = true;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Look at driver finished -> Start dialogue"));
	StartIntroDialogue();
}

void ALCOTaxiIntroDirector::HideActorsAfterIntro()
{
	for (AActor* IntroActor : HideAfterIntroActors)
	{
		if (!IsValid(IntroActor))
		{
			continue;
		}

		IntroActor->SetActorHiddenInGame(true);
		IntroActor->SetActorEnableCollision(false);
	}
}

void ALCOTaxiIntroDirector::UnlockPlayerInput()
{
	APlayerController* LockedController = LockedPlayerController.Get();
	SetIntroInputRestricted(false);
	LockedPlayerController.Reset();
	SetQuickSlotHUDHidden(this, false);
	bInputUnlockRequested = true;
	GetWorldTimerManager().ClearTimer(LockInputTimerHandle);
	GetWorldTimerManager().ClearTimer(LookAtDriverTimerHandle);

	// 기사 쪽 시점 고정 / 좌석 각도 제한 / 캐릭터 고정 해제
	APlayerController* LookController = LockedController;
	if (bLookLockedByDriver && LookController)
	{
		LookController->SetIgnoreLookInput(false);
	}
	bLookLockedByDriver = false;
	RestoreSeatedLookLimit();

	if (bCharacterFrozen)
	{
		bCharacterFrozen = false;
		ACharacter* PlayerCharacter = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (PlayerCharacter && PlayerCharacter->GetCharacterMovement())
		{
			PlayerCharacter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}

	if (!bInputLocked)
	{
		return;
	}
	bInputLocked = false;

	if (APlayerController* PlayerController = LockedController)
	{
		if (bLockPlayerMovement)
		{
			PlayerController->SetIgnoreMoveInput(false);
		}
		if (bLockPlayerLook)
		{
			PlayerController->SetIgnoreLookInput(false);
		}
	}

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Player input unlocked"));
}

void ALCOTaxiIntroDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseNameInput();
	UnlockPlayerInput();
	GetWorldTimerManager().ClearTimer(StartDialogueTimerHandle);
	GetWorldTimerManager().ClearTimer(ArrivalFadeTimerHandle);
	GetWorldTimerManager().ClearTimer(ArrivalBGMTimerHandle);
	GetWorldTimerManager().ClearTimer(CaptionDismissTimerHandle);
	GetWorldTimerManager().ClearTimer(LockInputTimerHandle);
	GetWorldTimerManager().ClearTimer(LookAtDriverTimerHandle);
	GetWorldTimerManager().ClearTimer(TunnelMoveTimerHandle);
	GetWorldTimerManager().ClearTimer(TunnelEnterTimerHandle);
	GetWorldTimerManager().ClearTimer(DrivingTimerHandle);
	GetWorldTimerManager().ClearTimer(TravelFadeTimerHandle);
	RestoreSeatedLookLimit();

	if (IsValid(ArrivalCinematic))
	{
		ArrivalCinematic->OnReadyForDialogue.RemoveDynamic(this, &ThisClass::HandleArrivalCinematicReady);
		ArrivalCinematic->OnPullBackStarted.RemoveDynamic(this, &ThisClass::HandleArrivalPullBackStarted);
	}

	if (LocationCaptionWidget)
	{
		LocationCaptionWidget->OnCaptionFinished.RemoveDynamic(this, &ThisClass::HandleLocationCaptionFinished);
		LocationCaptionWidget->RemoveFromParent();
		LocationCaptionWidget = nullptr;
	}

	if (ULCOLoadingSubsystem* LoadingSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLoadingSubsystem>() : nullptr)
	{
		LoadingSubsystem->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
	}

	if (ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(this))
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		DialogueSubsystem->OnDialogueNodeConfirmed.RemoveDynamic(this, &ThisClass::HandleDialogueNodeConfirmed);
		DialogueSubsystem->OnDialogueNodeEntered.RemoveDynamic(this, &ThisClass::HandleDialogueNodeEntered);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOTaxiIntroDirector::StartIntroDialogue()
{
	// 기사 쪽으로 카메라를 먼저 돌린 뒤 대사 시작
	if (!bLookAtDriverDone && IsValid(DriverLookTarget))
	{
		BeginLookAtDriver();
		return;
	}

	ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(this);
	if (!DialogueSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[LCOTaxiIntroDirector] Dialogue subsystem not found; intro stopped"));
		UnlockPlayerInput();
		return;
	}

	DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	DialogueSubsystem->OnDialogueFinished.AddDynamic(this, &ThisClass::HandleDialogueFinished);

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!DialogueSubsystem->StartDialogue(DialogueID, StartNodeID, PlayerPawn))
	{
		UE_LOG(LogTemp, Error, TEXT("[LCOTaxiIntroDirector] StartDialogue failed: %s / %s; intro stopped"),
			*DialogueID.ToString(), *StartNodeID.ToString());
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		UnlockPlayerInput();   // 대화 실패 시 갇히지 않게
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Dialogue started: %s"), *DialogueID.ToString());
}

void ALCOTaxiIntroDirector::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (FinishedDialogueID != DialogueID)
	{
		return;
	}

	CloseNameInput();

	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Dialogue finished: %s (Completed = %s)"),
		*FinishedDialogueID.ToString(), bCompletedNormally ? TEXT("true") : TEXT("false"));

	if (ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem(this))
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	// 인트로를 본 기록
	if (!PlayedStateFlag.IsNone())
	{
		if (ULCOStorySubsystem* StorySubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOStorySubsystem>() : nullptr)
		{
			StorySubsystem->SetStateFlag(PlayedStateFlag);

			// Log Test
			UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Intro played flag set: %s"), *PlayedStateFlag.ToString());
		}
	}

	// 다음 맵이 없으면 (호텔 도착 맵) 여기서 잠금 해제
	if (NextLevel.IsNull())
	{
		StopDrivingEffects(TravelFadeOutDuration);
		HideActorsAfterIntro();
		UnlockPlayerInput();
		return;
	}

	// 안전장치: 대화가 끝까지 가지 않고 닫혀도(다른 UI가 대화를 닫는 등) 택시에 갇히지 않게 그대로 다음 맵으로 진행
	// (예전에는 여기서 return → 위에서 종료 알림 바인딩을 이미 해제했기 때문에 다시 시작할 방법이 없어 진행 불가)
	if (!bCompletedNormally)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Dialogue closed before completion -> continue to next level anyway"));
	}
	bDialogueCompleted = true;

	// 터널 진입으로 이미 페이드 아웃했으면 끝난 뒤 바로 이동, 아니면 지금 페이드 아웃
	if (!bFadeOutStarted)
	{
		BeginFadeOut();
	}
	else if (bFadeOutFinished)
	{
		TravelToNextLevel();
	}
}

void ALCOTaxiIntroDirector::TravelToNextLevel()
{
	if (bTravelStarted)
	{
		return;
	}

	ALCOGameMode* GameMode = Cast<ALCOGameMode>(UGameplayStatics::GetGameMode(this));
	if (!GameMode)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] LCOGameMode not found"));
		UnlockPlayerInput();
		return;
	}

	if (NextLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] NextLevel is not set"));
		UnlockPlayerInput();
		return;
	}

	bTravelStarted = true;

	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Travel: %s (Entry = %s)"),
		*NextLevel.ToString(), *NextPlayerStartTag.ToString());
	GameMode->TravelToLevel(NextLevel, NextPlayerStartTag, bAutoSaveOnArrival);
}

void ALCOTaxiIntroDirector::StartDrivingEffects()
{
	if (bDrivingStarted)
	{
		return;
	}
	bDrivingStarted = true;

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);

	// 카메라 흔들림 (멈출 때까지 반복)
	if (DrivingCameraShake && PlayerController && PlayerController->PlayerCameraManager)
	{
		ActiveDrivingShake = PlayerController->PlayerCameraManager->StartCameraShake(DrivingCameraShake, DrivingShakeScale);
	}

	// 엔진 루프 사운드
	if (EngineLoopSound)
	{
		EngineLoopComponent = LCOAudio::CreateGameplaySound2D(this, EngineLoopSound, EngineLoopVolume,
			1.f, 0.f, nullptr, false, true);
		if (EngineLoopComponent)
		{
			if (EngineFadeInTime > 0.f)
			{
				EngineLoopComponent->FadeIn(EngineFadeInTime, 1.f);
			}
			else
			{
				EngineLoopComponent->Play();
			}
		}
	}

	// 배경 스크롤
	bScrollingActive = ScrollSpeed > 0.f && !ScrollDirection.IsNearlyZero() && (ScrollingActors.Num() > 0 || SpawnedSegments.Num() > 0);
	if (bScrollingActive)
	{
		DrivingLastTickTime = GetWorld()->GetTimeSeconds();
		GetWorldTimerManager().SetTimer(DrivingTimerHandle, this, &ThisClass::TickDriving, 0.01f, true);
	}

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Driving effects start (Scroll = %d actors, Shake = %s, Engine = %s)"),
		bScrollingActive ? ScrollingActors.Num() + SpawnedSegments.Num() : 0,
		ActiveDrivingShake ? TEXT("true") : TEXT("false"),
		EngineLoopComponent ? TEXT("true") : TEXT("false"));
}

void ALCOTaxiIntroDirector::TickDriving()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float DeltaSeconds = Now - DrivingLastTickTime;
	DrivingLastTickTime = Now;

	// 창밖 배경: 직접 배치한 액터 / 스폰한 조각 (반복 구간이 다름)
	if (bScrollingActive)
	{
		ScrollActorGroup(ScrollingActors, ScrollLoopLength, DeltaSeconds);
		ScrollActorGroup(SpawnedSegments, SegmentLoopLength, DeltaSeconds);
	}
}

void ALCOTaxiIntroDirector::ScrollActorGroup(const TArray<TObjectPtr<AActor>>& Actors, float LoopLength, float DeltaSeconds) const
{
	if (Actors.Num() == 0 || LoopLength <= 0.f)
	{
		return;
	}

	const FVector Direction = ScrollDirection.GetSafeNormal();
	const FVector Step = Direction * ScrollSpeed * DeltaSeconds;
	const FVector Center = GetActorLocation();
	const float HalfLoop = LoopLength * 0.5f;

	for (AActor* ScrollActor : Actors)
	{
		if (!IsValid(ScrollActor))
		{
			continue;
		}

		ScrollActor->AddActorWorldOffset(Step);

		// 액터마다 따로 되돌림 → 조각끼리 간격이 항상 유지됨
		const float Along = FVector::DotProduct(ScrollActor->GetActorLocation() - Center, Direction);
		if (Along > HalfLoop)
		{
			ScrollActor->AddActorWorldOffset(-Direction * LoopLength);
		}
	}
}

void ALCOTaxiIntroDirector::SpawnScrollSegments()
{
	if (!ScrollSegmentClass || ScrollSegmentCount <= 0 || ScrollDirection.IsNearlyZero() || SpawnedSegments.Num() > 0)
	{
		return;
	}

	const float SegmentLength = GetDefault<ALCOTaxiScrollSegment>(ScrollSegmentClass)->GetSegmentLength();
	if (SegmentLength <= 0.f)
	{
		return;
	}

	// 조각 +X = 택시 앞쪽
	const FVector Forward = -ScrollDirection.GetSafeNormal();
	const FRotator SegmentRotation = Forward.Rotation();
	SegmentLoopLength = SegmentLength * ScrollSegmentCount;

	// 거울 반전은 짝수 개여야 마지막 조각 → 첫 조각 이음매도 맞음
	if (bMirrorAlternateSegments && ScrollSegmentCount % 2 == 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] ScrollSegmentCount should be even when mirroring (%d)"), ScrollSegmentCount);
	}

	for (int32 Index = 0; Index < ScrollSegmentCount; ++Index)
	{
		// 택시 뒤쪽 끝부터 앞쪽으로 이어 붙임 (디렉터가 전체 구간 가운데)
		const float AlongForward = -SegmentLoopLength * 0.5f + SegmentLength * (Index + 0.5f);
		const FVector Location = GetActorLocation() + ScrollSegmentOffset + Forward * AlongForward;

		const bool bMirror = bMirrorAlternateSegments && (Index % 2 == 1);
		const FTransform SpawnTransform(SegmentRotation, Location, FVector(bMirror ? -1.f : 1.f, 1.f, 1.f));

		ALCOTaxiScrollSegment* Segment = GetWorld()->SpawnActorDeferred<ALCOTaxiScrollSegment>(
			ScrollSegmentClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Segment)
		{
			continue;
		}

		// 나무 배치가 조각마다 다르게 (컨스트럭션 전에 시드 설정)
		Segment->SetScatterSeed(ScrollSegmentBaseSeed + Index);
		Segment->FinishSpawning(SpawnTransform);
		SpawnedSegments.Add(Segment);
	}

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Spawned %d scroll segments (Length = %.0f, Loop = %.0f)"),
		SpawnedSegments.Num(), SegmentLength, SegmentLoopLength);
}

void ALCOTaxiIntroDirector::HandleTaxiEnteredTunnel()
{
	if (bTaxiInTunnel)
	{
		return;
	}
	bTaxiInTunnel = true;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Taxi entered tunnel"));

	// 터널 들어가는 장면까지만 보여 주고 페이드 아웃 (다음 맵이 있을 때만)
	if (bFadeOutOnTunnelEnter && !NextLevel.IsNull())
	{
		BeginFadeOut();
	}
}

void ALCOTaxiIntroDirector::StopDrivingEffects(float FadeOutTime)
{
	if (EngineLoopComponent)
	{
		if (FadeOutTime > 0.f)
		{
			EngineLoopComponent->FadeOut(FadeOutTime, 0.f);
		}
		else
		{
			EngineLoopComponent->Stop();
		}
		EngineLoopComponent = nullptr;
	}

	if (ActiveDrivingShake)
	{
		APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
		if (PlayerController && PlayerController->PlayerCameraManager)
		{
			PlayerController->PlayerCameraManager->StopCameraShake(ActiveDrivingShake, false);
		}
		ActiveDrivingShake = nullptr;
	}
}

void ALCOTaxiIntroDirector::BeginFadeOut()
{
	if (bFadeOutStarted)
	{
		return;
	}
	bFadeOutStarted = true;

	// Log Test
	UE_LOG(LogTemp, Warning, TEXT("[LCOTaxiIntroDirector] Fade out (%.1fs)"), TravelFadeOutDuration);

	// 화면은 검은색으로 유지 (대사 UI는 그 위에 계속 표시, 로딩 화면 / 도착 맵 검은 화면으로 이어짐)
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->StartCameraFade(0.f, 1.f, TravelFadeOutDuration, FLinearColor::Black, false, true);
	}

	StopDrivingEffects(TravelFadeOutDuration);

	if (TravelFadeOutDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(TravelFadeTimerHandle, this, &ThisClass::HandleFadeOutFinished, TravelFadeOutDuration, false);
	}
	else
	{
		HandleFadeOutFinished();
	}
}

void ALCOTaxiIntroDirector::HandleFadeOutFinished()
{
	bFadeOutFinished = true;

	// 스크롤 정지 (화면이 이미 검음)
	bScrollingActive = false;
	GetWorldTimerManager().ClearTimer(DrivingTimerHandle);

	// 대화가 끝났으면 이동, 아니면 대화가 끝날 때 이동
	if (bDialogueCompleted)
	{
		TravelToNextLevel();
	}
}
