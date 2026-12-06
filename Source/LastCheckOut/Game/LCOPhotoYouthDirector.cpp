#include "Game/LCOPhotoYouthDirector.h"
#include "Player/LCOPlayerController.h"
#include "Core/LCOAudio.h"
#include "LastCheckOut.h"
#include "Game/LCOViewFocusComponent.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Game/LCOScareTypes.h"
#include "NPC/LCONPCBase.h"
#include "NPC/LCOSigolYouth.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "TimerManager.h"

namespace
{
	const FName CameraBlockReason = TEXT("PhotoYouth");
}

ALCOPhotoYouthDirector::ALCOPhotoYouthDirector()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
}

void ALCOPhotoYouthDirector::BeginPlay()
{
	Super::BeginPlay();

	if (ULCOPhotoQuestSubsystem* PhotoQuest = GetPhotoQuest())
	{
		PhotoQuest->OnFirstMainSpotCaptured.AddUniqueDynamic(this, &ThisClass::HandleFirstMainSpotCaptured);
		PhotoQuest->OnMainSpotsCompleted.AddUniqueDynamic(this, &ThisClass::HandleMainSpotsCompleted);

		// 두 번째 만남 도중 게임을 껐다면 (본관은 다 찍었는데 청년 사진이 없음) 다시 연출
		if (PhotoQuest->IsInProgress() && PhotoQuest->IsMainComplete() && !PhotoQuest->HasYouthPhoto())
		{
			FTimerHandle RecoverTimer;
			GetWorldTimerManager().SetTimer(RecoverTimer, FTimerDelegate::CreateUObject(this, &ThisClass::StartEncounter, true), 2.f, false);
		}
	}

	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->OnDialogueNodeEntered.AddUniqueDynamic(this, &ThisClass::HandleDialogueNodeEntered);
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	}
}

void ALCOPhotoYouthDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 서브시스템은 맵이 바뀌어도 남아 있으므로 꼭 해제
	if (ULCOPhotoQuestSubsystem* PhotoQuest = GetPhotoQuest())
	{
		PhotoQuest->OnFirstMainSpotCaptured.RemoveDynamic(this, &ThisClass::HandleFirstMainSpotCaptured);
		PhotoQuest->OnMainSpotsCompleted.RemoveDynamic(this, &ThisClass::HandleMainSpotsCompleted);
	}

	if (ULCODialogueSubsystem* Dialogue = GetDialogue())
	{
		Dialogue->OnDialogueNodeEntered.RemoveDynamic(this, &ThisClass::HandleDialogueNodeEntered);
		Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	if (Step != EStep::None)
	{
		ViewFocus->StopFocus();
		SetCameraBlocked(false);
	}
	if (ALCOPlayerController* LCOPC = ActionRestrictionController.Get()) LCOPC->SetActionRestricted(false, this);
	ActionRestrictionController.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(PreparationTicker);
	PreparationTicker.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ALCOPhotoYouthDirector::HandleFirstMainSpotCaptured()
{
	StartEncounter(false);
}

void ALCOPhotoYouthDirector::HandleMainSpotsCompleted()
{
	StartEncounter(true);
}

void ALCOPhotoYouthDirector::StartEncounter(bool bSecond)
{
	if (Step != EStep::None)
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoYouth] Encounter ignored (already running, Second = %s)"), bSecond ? TEXT("true") : TEXT("false"));
		return;
	}

	bSecondEncounter = bSecond;
	Step = EStep::Prepare;
	StepStartTime = GetWorld()->GetTimeSeconds();
	PreparationStartTime = FPlatformTime::Seconds();
	if (ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(UGameplayStatics::GetPlayerController(this, 0)); LCOPC && LCOPC->IsLocalController())
	{
		ActionRestrictionController = LCOPC;
		LCOPC->SetActionRestricted(true, this);
	}

	// 촬영 직후 바로 카메라 내림 + 사용 금지 + 이동·시점 잠금 (회전 없음)
	SetCameraBlocked(true);
	ViewFocus->StartFocus(nullptr, 0.f);

	PreparationTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickPreparation), 0.2f);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoYouth] Encounter prepare (Second = %s)"), bSecond ? TEXT("true") : TEXT("false"));
}

bool ALCOPhotoYouthDirector::TickPreparation(float /*DeltaTime*/)
{
	if (Step == EStep::Prepare) TickPrepare();
	const bool bContinuePreparing = Step == EStep::Prepare;
	if (!bContinuePreparing) PreparationTicker.Reset();
	return bContinuePreparing;
}

void ALCOPhotoYouthDirector::TickPrepare()
{
	// A real-time ticker lets the menu deadline run while a notebook or log pauses world timers.
	const double Elapsed = FPlatformTime::Seconds() - PreparationStartTime;
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController);
	auto IsMenuOpen = [LCOPC]()
	{
		return LCOPC && (LCOPC->IsInUIMode() || LCOPC->IsDialogueLogOpen());
	};
	if (Elapsed >= MaxPrepareTime && IsMenuOpen())
	{
		ULCODialogueSubsystem::CloseMenusForDialogue(PlayerController);
	}
	// Never dismiss the pause/options menu to advance a forced event.
	if (IsMenuOpen() || UGameplayStatics::IsGamePaused(this)) return;

	const ULCODialogueSubsystem* Dialogue = GetDialogue();
	const bool bDialogueOpen = Dialogue && Dialogue->IsDialogueActive();
	const bool bMonologueBusy = ULCOMonologueSubsystem::IsMonologueBusy(this);
	const bool bHasPlayer = UGameplayStatics::GetPlayerPawn(this, 0) != nullptr;
	if (!bHasPlayer || bDialogueOpen || Elapsed < MinPrepareTime || (bMonologueBusy && Elapsed < MaxPrepareTime)) return;

	GetWorldTimerManager().ClearTimer(StepTimer);
	BeginNarration();
}

void ALCOPhotoYouthDirector::BeginNarration()
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ALCONPCBase* TargetYouth = ResolveYouth();
	if (!TargetYouth || !PlayerPawn)
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoYouth] Youth not found"));

		// 청년이 없어도 퀘스트는 끝낼 수 있게
		EndEncounter();
		return;
	}

	// 첫 만남 뒤 숨기기 대기 중이면 그대로 이어서 (원래 상태는 처음 값 유지)
	if (bHidePending)
	{
		bHidePending = false;
		GetWorldTimerManager().ClearTimer(HideTimer);
	}
	else
	{
		bYouthWasActive = TargetYouth->IsNPCActive();
	}

	if (!TargetYouth->IsNPCActive())
	{
		TargetYouth->ActivateNPC();
	}

	// 이동 / BT만 멈춤 → 자세 정리 → 플레이어 뒤로
	// (BeginConversation은 회전 때. 미리 부르면 플레이어 대화 시점이 나레이션 전에 청년 쪽으로 돌아감)
	if (AAIController* AIController = Cast<AAIController>(TargetYouth->GetController()))
	{
		AIController->StopMovement();
		if (AIController->BrainComponent)
		{
			AIController->BrainComponent->PauseLogic(TEXT("PhotoYouth"));
		}
	}
	if (TargetYouth->GetPosture() == ENPCPosture::Sitting)
	{
		TargetYouth->SetPosture(ENPCPosture::Standing);
	}
	PlaceYouthBehindPlayer(TargetYouth, PlayerPawn);

	Step = EStep::Narration;

	ULCODialogueSubsystem* Dialogue = GetDialogue();
	const FName NarrationNode = bSecondEncounter ? SecondNarrationNode : FirstNarrationNode;
	if (!Dialogue || !Dialogue->StartDialogue(DialogueID, NarrationNode, TargetYouth))
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoYouth] Narration failed: %s / %s"), *DialogueID.ToString(), *NarrationNode.ToString());
		BeginTurn();
		return;
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoYouth] Narration (Youth = %s, WasActive = %s)"),
		*GetNameSafe(TargetYouth), bYouthWasActive ? TEXT("true") : TEXT("false"));
}

void ALCOPhotoYouthDirector::BeginTurn()
{
	Step = EStep::Turning;
	StepStartTime = GetWorld()->GetTimeSeconds();

	// 잠금은 유지한 채 청년 쪽으로 회전 (청년 대화 상태도 여기서 시작)
	if (Youth && !Youth->IsInConversation())
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Youth->BeginConversation(PlayerPawn);
		}
	}
	ViewFocus->StartFocus(Youth.Get(), 0.f);
	GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::TickTurn, 0.1f, true);
}

void ALCOPhotoYouthDirector::TickTurn()
{
	const float Elapsed = GetWorld()->GetTimeSeconds() - StepStartTime;
	if ((Elapsed >= MinTurnTime && IsPlayerFacingYouth()) || Elapsed >= MaxTurnTime)
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
		BeginTalk();
	}
}

void ALCOPhotoYouthDirector::BeginTalk()
{
	Step = EStep::Talking;

	ULCODialogueSubsystem* Dialogue = GetDialogue();
	const FName TalkNode = bSecondEncounter ? SecondTalkNode : FirstTalkNode;
	if (!Dialogue || !Dialogue->StartDialogue(DialogueID, TalkNode, Youth.Get()))
	{
		// Log Test
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOPhotoYouth] Dialogue failed: %s / %s"), *DialogueID.ToString(), *TalkNode.ToString());
		EndEncounter();
	}
}

void ALCOPhotoYouthDirector::HandleDialogueNodeEntered(FName InDialogueID, FName NodeID)
{
	if (Step == EStep::Talking && bSecondEncounter && InDialogueID == DialogueID && NodeID == ShutterNode && ShutterSound)
	{
		LCOAudio::PlayGameplaySound2D(this, ShutterSound);
	}
}

void ALCOPhotoYouthDirector::HandleDialogueFinished(FName InDialogueID, bool bCompletedNormally)
{
	if (InDialogueID != DialogueID)
	{
		return;
	}

	if (Step == EStep::Narration)
	{
		BeginTurn();
	}
	else if (Step == EStep::Talking)
	{
		EndEncounter();
	}
}

void ALCOPhotoYouthDirector::EndEncounter()
{
	if (ALCOPlayerController* LCOPC = ActionRestrictionController.Get()) LCOPC->SetActionRestricted(false, this);
	ActionRestrictionController.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(PreparationTicker);
	PreparationTicker.Reset();
	Step = EStep::None;
	GetWorldTimerManager().ClearTimer(StepTimer);

	ViewFocus->StopFocus();
	SetCameraBlocked(false);

	if (Youth)
	{
		if (Youth->IsInConversation())
		{
			Youth->EndConversation();
		}
		else if (const AAIController* AIController = Cast<AAIController>(Youth->GetController()))
		{
			// 대화 전에 끝난 경우 (대화 실패 등) 멈춰 둔 BT 재개
			if (AIController->BrainComponent)
			{
				AIController->BrainComponent->ResumeLogic(TEXT("PhotoYouth"));
			}
		}
	}

	// 청년 사진 등록 → 본관 7/6 → 완료 독백
	if (bSecondEncounter)
	{
		if (ULCOPhotoQuestSubsystem* PhotoQuest = GetPhotoQuest())
		{
			PhotoQuest->CaptureYouthPhoto();
		}
	}

	if (!bYouthWasActive && Youth)
	{
		bHidePending = true;
		HideStartTime = GetWorld()->GetTimeSeconds();
		GetWorldTimerManager().SetTimer(HideTimer, this, &ThisClass::TickHide, 0.5f, true);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoYouth] Encounter end (Second = %s, HidePending = %s)"),
		bSecondEncounter ? TEXT("true") : TEXT("false"), bHidePending ? TEXT("true") : TEXT("false"));
}

void ALCOPhotoYouthDirector::TickHide()
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Youth || !PlayerPawn || !Youth->IsNPCActive())
	{
		bHidePending = false;
		GetWorldTimerManager().ClearTimer(HideTimer);
		return;
	}

	const float Distance = FVector::Dist(PlayerPawn->GetActorLocation(), Youth->GetActorLocation());
	const float Elapsed = GetWorld()->GetTimeSeconds() - HideStartTime;
	const bool bReady = Distance > HideDistance || Elapsed > HideDelay;

	// 보는 앞에서 사라지지 않게 화면 밖일 때만
	if (bReady && !LCOScare::IsLocationInView(this, Youth->GetActorLocation(), 0.f))
	{
		Youth->DeactivateNPC();
		bHidePending = false;
		GetWorldTimerManager().ClearTimer(HideTimer);

		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoYouth] Youth hidden again (Distance = %.0f, Elapsed = %.1f)"), Distance, Elapsed);
	}
}

void ALCOPhotoYouthDirector::SetCameraBlocked(bool bBlocked) const
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (ULCOQuickSlotComponent* QuickSlot = PlayerPawn ? PlayerPawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr)
	{
		QuickSlot->SetCameraBlocked(CameraBlockReason, bBlocked);
	}
}

ALCONPCBase* ALCOPhotoYouthDirector::ResolveYouth()
{
	if (!Youth)
	{
		Youth = Cast<ALCONPCBase>(UGameplayStatics::GetActorOfClass(this, ALCOSigolYouth::StaticClass()));
	}
	return Youth;
}

void ALCOPhotoYouthDirector::PlaceYouthBehindPlayer(ALCONPCBase* InYouth, const APawn* PlayerPawn) const
{
	const AController* PlayerController = PlayerPawn->GetController();
	const float ViewYaw = PlayerController ? PlayerController->GetControlRotation().Yaw : PlayerPawn->GetActorRotation().Yaw;
	const FVector Back = -FRotator(0.f, ViewYaw, 0.f).Vector();

	const FVector PlayerLocation = PlayerPawn->GetActorLocation();
	FVector TargetLocation = PlayerLocation + Back * BehindDistance;

	const UCapsuleComponent* YouthCapsule = InYouth->GetCapsuleComponent();
	const float YouthRadius = YouthCapsule ? YouthCapsule->GetScaledCapsuleRadius() : 34.f;
	const float YouthHalfHeight = YouthCapsule ? YouthCapsule->GetScaledCapsuleHalfHeight() : 88.f;

	// 뒤가 벽이면 벽 앞까지만
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LCOPhotoYouthPlace), false, PlayerPawn);
	Params.AddIgnoredActor(InYouth);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, PlayerLocation, TargetLocation, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(YouthRadius), Params))
	{
		TargetLocation = Hit.Location;
	}

	// 플레이어와 같은 바닥 높이
	const ACharacter* PlayerCharacter = Cast<ACharacter>(PlayerPawn);
	const float PlayerHalfHeight = (PlayerCharacter && PlayerCharacter->GetCapsuleComponent())
		? PlayerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	TargetLocation.Z = PlayerLocation.Z - PlayerHalfHeight + YouthHalfHeight;

	const FRotator FaceRotation(0.f, (PlayerLocation - TargetLocation).Rotation().Yaw, 0.f);
	InYouth->SetActorLocationAndRotation(TargetLocation, FaceRotation, false, nullptr, ETeleportType::TeleportPhysics);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOPhotoYouth] Youth placed behind player (Distance = %.0f)"),
		FVector::Dist2D(PlayerLocation, TargetLocation));
}

bool ALCOPhotoYouthDirector::IsPlayerFacingYouth() const
{
	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!CameraManager || !Youth)
	{
		return false;
	}

	FVector LookLocation = Youth->GetActorLocation();
	if (const USkeletalMeshComponent* YouthMesh = Youth->GetMesh())
	{
		if (YouthMesh->DoesSocketExist(TEXT("head")))
		{
			LookLocation = YouthMesh->GetSocketLocation(TEXT("head"));
		}
	}

	FVector ToYouth = LookLocation - CameraManager->GetCameraLocation();
	if (!ToYouth.Normalize())
	{
		return true;
	}

	const float Dot = FMath::Clamp(FVector::DotProduct(CameraManager->GetCameraRotation().Vector(), ToYouth), -1.f, 1.f);
	return FMath::RadiansToDegrees(FMath::Acos(Dot)) <= FacingAngle;
}

ULCOPhotoQuestSubsystem* ALCOPhotoYouthDirector::GetPhotoQuest() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCOPhotoQuestSubsystem>() : nullptr;
}

ULCODialogueSubsystem* ALCOPhotoYouthDirector::GetDialogue() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
}
