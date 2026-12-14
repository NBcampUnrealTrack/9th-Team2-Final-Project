#include "Game/LCOArrivalCinematic.h"
#include "Player/LCOPlayerController.h"
#include "LastCheckOut.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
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

void ALCOArrivalCinematic::StartCinematic(bool bRequirePullBackBeforeDialogue)
{
	if (bStarted)
	{
		return;
	}
	bStarted = true;
	// An overlaid caption must disappear during this shot before dialogue can start.
	// Keep the authored mode for callers that do not require that ordering.
	bPlayDialogueAfterPullBack = bDialogueAfterPullBack || bRequirePullBackBeforeDialogue;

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
		GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::HandleHotelFadedIn, HotelFadeInDuration, false);
	}
	else
	{
		HandleHotelFadedIn();
	}
}

void ALCOArrivalCinematic::HandleHotelFadedIn()
{
	// 본관 화면 후 바로 뒤로 빠짐 (대화는 1인칭이 된 뒤)
	if (bPlayDialogueAfterPullBack)
	{
		StartPullBack();
		return;
	}

	NotifyReadyForDialogue();
}

void ALCOArrivalCinematic::StartPullBack()
{
	if (bPullBackStarted)
	{
		return;
	}
	bPullBackStarted = true;

	if (PullBackPlayer)
	{
		PullBackPlayer->Play();
		OnPullBackStarted.Broadcast();

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOArrivalCinematic] Pull back start"));
		return;
	}

	// 후진 시퀀스가 없으면 바로 끝난 것으로
	OnPullBackStarted.Broadcast(); // Keep caption dismissal progressing if the sequence is unavailable.
	bPullBackFinished = true;
	if (bPlayDialogueAfterPullBack)
	{
		BeginBlend();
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
	if (DialogueID == TaxiDialogueID && NodeID == TaxiEndLineNode)
	{
		bTaxiShowedEndLine = true;
	}

	if (bPlayDialogueAfterPullBack || DialogueID != TaxiDialogueID || NodeID != PullBackStartNode)
	{
		return;
	}

	StartPullBack();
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

	// 1인칭이 된 뒤 택시 기사 대화
	if (bPlayDialogueAfterPullBack)
	{
		BeginBlend();
		return;
	}

	TryBlendToFirstPerson();
}

void ALCOArrivalCinematic::HandleDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	// 안전장치: 대화가 끝까지 가지 않고 닫혀도 완료와 똑같이 다음 단계로 진행 (아래 분기는 bCompletedNormally를 보지 않음)
	if (!bCompletedNormally && (DialogueID == TaxiDialogueID || DialogueID == EndDialogueID))
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOArrivalCinematic] Dialogue %s closed before completion -> continue anyway"), *DialogueID.ToString());
	}

	if (DialogueID == TaxiDialogueID && bStarted && !bTaxiDialogueFinished)
	{
		bTaxiDialogueFinished = true;

		// 택시 인트로가 대화 종료 때 HUD를 다시 켜므로 연출 중에는 다시 숨김
		GetWorldTimerManager().SetTimerForNextTick([this]() { SetHUDHidden(true); });

		// 이미 1인칭 (후진 → 1인칭 → 대화 순서) → 대화창이 닫힌 뒤 마지막 대사
		if (bPlayDialogueAfterPullBack)
		{
			// 마지막 대사까지 택시 대화에서 이어서 나왔으면 바로 끝 (조작이 잠깐 풀리는 틈 없음)
			if (bTaxiShowedEndLine)
			{
				GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::FinishCinematic);
				return;
			}
			GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::StartEndDialogue, 0.3f, false);
			return;
		}

		// 후진 대사를 건너뛴 경우에도 진행
		if (!bPullBackStarted)
		{
			StartPullBack();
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
	if (!bPullBackFinished || !bTaxiDialogueFinished)
	{
		return;
	}

	BeginBlend();
}

void ALCOArrivalCinematic::BeginBlend()
{
	if (bBlendStarted)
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

	// 1인칭이 된 뒤 택시 기사 대화 (택시 인트로가 대화 시작)
	if (bPlayDialogueAfterPullBack && !bTaxiDialogueFinished)
	{
		NotifyReadyForDialogue();
		return;
	}

	StartEndDialogue();
}

void ALCOArrivalCinematic::StartEndDialogue()
{
	if (bEndDialogueStarted)
	{
		return;
	}
	if (bTaxiShowedEndLine)
	{
		FinishCinematic();
		return;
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

	// 도착 연출이 끝나면 이동 조작 설명 (한 번만, 조작이 풀린 뒤 표시)
	if (ULCOTutorialSubsystem* Tutorials = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOTutorialSubsystem>() : nullptr)
	{
		Tutorials->RequestTutorial(ULCOTutorialSubsystem::MoveTutorialId);
	}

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
	if (bPlayerLocked == bLocked) return;
	APlayerController* PlayerController = bLocked ? UGameplayStatics::GetPlayerController(this, 0) : LockedPlayerController.Get();
	if (!PlayerController)
	{
		if (!bLocked)
		{
			bPlayerLocked = false;
			LockedPlayerController.Reset();
		}
		return;
	}
	if (bLocked) LockedPlayerController = PlayerController;
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController); LCOPC && (!bLocked || LCOPC->IsLocalController()))
		LCOPC->SetActionRestricted(bLocked, this);
	PlayerController->SetIgnoreMoveInput(bLocked);
	PlayerController->SetIgnoreLookInput(bLocked);
	bPlayerLocked = bLocked;
	if (!bLocked) LockedPlayerController.Reset();
}

void ALCOArrivalCinematic::SetHUDHidden(bool bHideHUD) const
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (ULCOQuickSlotComponent* QuickSlot = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr)
	{
		QuickSlot->SetHUDHiddenByCutscene(bHideHUD);
	}
}
