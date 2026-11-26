#include "Game/LCOArrivalCinematic.h"
#include "LastCheckOut.h"
#include "UI/LCODialogueSubsystem.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "LevelSequenceActor.h"
#include "MovieSceneSequencePlaybackSettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	ULCODialogueSubsystem* GetDialogueSubsystem(const AActor* Actor)
	{
		const UGameInstance* GameInstance = Actor ? Actor->GetGameInstance() : nullptr;
		const ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
		return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	}
}

ALCOArrivalCinematic::ALCOArrivalCinematic()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ALCOArrivalCinematic::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this))
	{
		Dialogue->OnDialogueNodeConfirmed.RemoveDynamic(this, &ThisClass::HandleDialogueNodeConfirmed);
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	if (bPlayerLocked)
	{
		SetPlayerLocked(false);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOArrivalCinematic::StartCinematic()
{
	if (bStarted)
	{
		return;
	}
	bStarted = true;

	SetPlayerLocked(true);
	SetHUDHidden(true);

	if (ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this))
	{
		Dialogue->OnDialogueNodeConfirmed.AddUniqueDynamic(this, &ThisClass::HandleDialogueNodeConfirmed);
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	// 본관 후진 시퀀스는 미리 만들어 둠 (터널이 끝나면 첫 프레임으로)
	PullBackPlayer = CreatePlayer(PullBackSequence, PullBackActor);

	TunnelPlayer = CreatePlayer(TunnelSequence, TunnelActor);
	if (TunnelPlayer)
	{
		TunnelPlayer->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleTunnelFinished);
		TunnelPlayer->Play();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Tunnel sequence start"));
		return;
	}

	// 터널 시퀀스가 없으면 바로 본관 화면
	ShowHotelShot();
}

ULevelSequencePlayer* ALCOArrivalCinematic::CreatePlayer(ULevelSequence* Sequence, TObjectPtr<ALevelSequenceActor>& OutActor)
{
	if (!Sequence)
	{
		return nullptr;
	}

	// 끝 프레임에서 멈춰 있음 (카메라 유지)
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;

	ALevelSequenceActor* SpawnedActor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, SpawnedActor);
	OutActor = SpawnedActor;
	return Player;
}

void ALCOArrivalCinematic::HandleTunnelFinished()
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Tunnel sequence finished"));

	ShowHotelShot();
}

void ALCOArrivalCinematic::ShowHotelShot()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;

	// 검은 화면 유지한 채 카메라 교체
	if (CameraManager)
	{
		CameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	}

	// 본관 정면 (후진 시퀀스 첫 프레임에서 정지)
	if (PullBackPlayer)
	{
		PullBackPlayer->Play();
		PullBackPlayer->Pause();
		PullBackPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime(0), EUpdatePositionMethod::Jump));
		PullBackPlayer->OnFinished.AddUniqueDynamic(this, &ThisClass::HandlePullBackFinished);
	}

	if (TunnelPlayer)
	{
		TunnelPlayer->Stop();
	}

	if (CameraManager)
	{
		CameraManager->StartCameraFade(1.f, 0.f, HotelFadeInDuration, FLinearColor::Black, false, true);
	}

	if (HotelFadeInDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::NotifyReadyForDialogue, HotelFadeInDuration, false);
	}
	else
	{
		NotifyReadyForDialogue();
	}
}

void ALCOArrivalCinematic::NotifyReadyForDialogue()
{
	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Hotel shot ready -> taxi dialogue"));

	OnReadyForDialogue.Broadcast();
}

void ALCOArrivalCinematic::HandleDialogueNodeConfirmed(FName DialogueID, FName NodeID)
{
	if (DialogueID != TaxiDialogueID || NodeID != PullBackStartNode || bPullBackStarted)
	{
		return;
	}
	bPullBackStarted = true;

	if (PullBackPlayer)
	{
		PullBackPlayer->Play();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Pull back start"));
	}
	else
	{
		bPullBackFinished = true;
	}
}

void ALCOArrivalCinematic::HandlePullBackFinished()
{
	if (!bPullBackStarted || bPullBackFinished)
	{
		return;
	}
	bPullBackFinished = true;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Pull back finished"));

	TryBlendToFirstPerson();
}

void ALCOArrivalCinematic::HandleDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	if (DialogueID == TaxiDialogueID && bStarted && !bTaxiDialogueFinished)
	{
		bTaxiDialogueFinished = true;

		// 택시 인트로가 대화 종료 때 HUD를 다시 켜므로 연출 중에는 다시 숨김
		GetWorldTimerManager().SetTimerForNextTick([this]() { SetHUDHidden(true); });

		// 후진 대사를 건너뛴 경우에도 진행
		if (!bPullBackStarted)
		{
			HandleDialogueNodeConfirmed(TaxiDialogueID, PullBackStartNode);
		}

		TryBlendToFirstPerson();
	}
	else if (DialogueID == EndDialogueID && bEndDialogueStarted)
	{
		FinishCinematic();
	}
}

void ALCOArrivalCinematic::TryBlendToFirstPerson()
{
	if (bBlendStarted || !bPullBackFinished || !bTaxiDialogueFinished)
	{
		return;
	}
	bBlendStarted = true;

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	APawn* PlayerPawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	APlayerCameraManager* CameraManager = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr;
	if (!PlayerController || !PlayerPawn || !CameraManager)
	{
		FinishBlend();
		return;
	}

	// 지금 보이는 시퀀스 카메라 위치에 임시 카메라 → 시퀀스를 멈춰도 화면이 튀지 않게
	const FVector CameraLocation = CameraManager->GetCameraLocation();
	const FRotator CameraRotation = CameraManager->GetCameraRotation();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BlendCamera = GetWorld()->SpawnActor<ACameraActor>(CameraLocation, CameraRotation, SpawnParams);
	if (BlendCamera && BlendCamera->GetCameraComponent())
	{
		BlendCamera->GetCameraComponent()->SetFieldOfView(CameraManager->GetFOVAngle());
		BlendCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	}

	if (bMatchControlRotation)
	{
		PlayerController->SetControlRotation(FRotator(CameraRotation.Pitch, CameraRotation.Yaw, 0.f));
	}

	if (BlendCamera)
	{
		PlayerController->SetViewTarget(BlendCamera);
	}

	if (PullBackPlayer)
	{
		PullBackPlayer->Stop();
	}

	if (BlendCamera)
	{
		PlayerController->SetViewTarget(BlendCamera);
	}
	PlayerController->SetViewTargetWithBlend(PlayerPawn, FirstPersonBlendTime, VTBlend_EaseInOut, 2.f);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Blend to first person (%.2fs)"), FirstPersonBlendTime);

	if (FirstPersonBlendTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::FinishBlend, FirstPersonBlendTime, false);
	}
	else
	{
		FinishBlend();
	}
}

void ALCOArrivalCinematic::FinishBlend()
{
	if (BlendCamera)
	{
		BlendCamera->Destroy();
		BlendCamera = nullptr;
	}

	ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this);
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!EndDialogueID.IsNone() && Dialogue && Dialogue->StartDialogue(EndDialogueID, EndDialogueNode, PlayerPawn))
	{
		bEndDialogueStarted = true;
		return;
	}

	// Log Test
	UE_LOG(LogLCOCore, Warning, TEXT("[LCOArrivalCinematic] End dialogue skipped: %s"), *EndDialogueID.ToString());
	FinishCinematic();
}

void ALCOArrivalCinematic::FinishCinematic()
{
	SetPlayerLocked(false);
	SetHUDHidden(false);

	if (ULCODialogueSubsystem* Dialogue = GetDialogueSubsystem(this))
	{
		Dialogue->OnDialogueNodeConfirmed.RemoveDynamic(this, &ThisClass::HandleDialogueNodeConfirmed);
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Finished"));
}

void ALCOArrivalCinematic::SetPlayerLocked(bool bLocked)
{
	if (bPlayerLocked == bLocked)
	{
		return;
	}

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController)
	{
		return;
	}

	PlayerController->SetIgnoreMoveInput(bLocked);
	PlayerController->SetIgnoreLookInput(bLocked);
	bPlayerLocked = bLocked;
}

void ALCOArrivalCinematic::SetHUDHidden(bool bHideHUD) const
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (ULCOQuickSlotComponent* QuickSlot = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr)
	{
		QuickSlot->SetHUDHiddenByCutscene(bHideHUD);
	}
}
