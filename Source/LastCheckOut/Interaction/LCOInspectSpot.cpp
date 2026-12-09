#include "Interaction/LCOInspectSpot.h"

#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Game/LCOViewFocusComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Interaction/LCOInteractComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "UI/LCODialogueSubsystem.h"
#include "UObject/ConstructorHelpers.h"

ALCOInspectSpot::ALCOInspectSpot()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	InspectBox = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("InspectBox"));
	InspectBox->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		InspectBox->SetStaticMesh(CubeMesh.Object);
	}
	InspectBox->SetHitboxOnly(true);
	InspectBox->SetHiddenInGame(true);
	InspectBox->SetCastShadow(false);
	InspectBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InspectBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InspectBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InspectBox->SetGenerateOverlapEvents(false);

	ViewFocus = CreateDefaultSubobject<ULCOViewFocusComponent>(TEXT("ViewFocus"));
}

void ALCOInspectSpot::BeginPlay()
{
	InspectBox->SetHighlightActors(HighlightActors);
	Super::BeginPlay();
	ApplyInspectedState();
}

void ALCOInspectSpot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	InspectBox->SetFocused(false);
	ReleaseInspection();
	Super::EndPlay(EndPlayReason);
}

ULCODialogueSubsystem* ALCOInspectSpot::GetDialogueSubsystem() const
{
	const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
}

void ALCOInspectSpot::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	if (!IsValid(Interactor) || DialogueID.IsNone()
		|| IsInteractionLocked_Implementation(SourceComponent, Interactor) || !Condition.IsMet(this))
	{
		return;
	}

	ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem();
	if (!DialogueSubsystem)
	{
		return;
	}

	BoundDialogueSubsystem = DialogueSubsystem;
	ActiveDialogueID = DialogueID;
	bInspectionActive = true;
	DialogueSubsystem->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	ViewFocus->StartFocus(this, FocusDuration);
	if (!DialogueSubsystem->StartDialogue(DialogueID, StartNodeID, Interactor))
	{
		ReleaseInspection();
	}
}

bool ALCOInspectSpot::CanRevealWithSense() const
{
	return bSenseDetectable && bInspectionAvailable && !(bOnlyOnce && bHasInspected)
		&& !HighlightActors.IsEmpty() && Condition.IsMet(this);
}

bool ALCOInspectSpot::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	const ULCODialogueSubsystem* DialogueSubsystem = GetDialogueSubsystem();
	return !bInspectionAvailable || bInspectionActive || (bOnlyOnce && bHasInspected)
		|| (DialogueSubsystem && DialogueSubsystem->IsDialogueActive());
}

FText ALCOInspectSpot::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	return Localization ? Localization->GetUIText(PromptKey) : FText::GetEmpty();
}

void ALCOInspectSpot::HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally)
{
	if (!bInspectionActive || FinishedDialogueID != ActiveDialogueID)
	{
		return;
	}

	// 대화창이 닫히면 중단 여부와 관계없이 한 번 조사한 것으로 기록한다.
	bHasInspected = true;
	ReleaseInspection();
	ApplyInspectedState();
}

void ALCOInspectSpot::SetInspectionAvailable(bool bAvailable)
{
	if (bInspectionAvailable == bAvailable)
	{
		return;
	}

	bInspectionAvailable = bAvailable;
	if (bAvailable && !(bOnlyOnce && bHasInspected))
	{
		InspectBox->SetInteractionEnabled(true);
		InspectBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		return;
	}
	ApplyInspectedState();
}

void ALCOInspectSpot::ApplyInspectedState()
{
	if (!bInspectionAvailable || (bOnlyOnce && bHasInspected))
	{
		InspectBox->SetFocused(false);
		InspectBox->SetInteractionEnabled(false);
		InspectBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ALCOInspectSpot::ReleaseInspection()
{
	if (ULCODialogueSubsystem* DialogueSubsystem = BoundDialogueSubsystem.Get())
	{
		DialogueSubsystem->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
	}
	BoundDialogueSubsystem.Reset();
	ActiveDialogueID = NAME_None;
	bInspectionActive = false;
	ViewFocus->StopFocus();
}

FLCOActorSaveState ALCOInspectSpot::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasInspected;
	return State;
}

void ALCOInspectSpot::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	bHasInspected = !State.bIsEnabled;
	ApplyInspectedState();
}

TArray<FName> ALCOInspectSpot::GetDialogueIDOptions() const
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Localization/DialogueFlow_*.csv")), true, false);
	Files.Sort();
	TArray<FName> Options;
	const FString Prefix(TEXT("DialogueFlow_"));
	for (const FString& File : Files)
	{
		const FString ID = FPaths::GetBaseFilename(File).RightChop(Prefix.Len());
		if (!ID.IsEmpty())
		{
			Options.AddUnique(FName(*ID));
		}
	}
	return Options;
}

TArray<FName> ALCOInspectSpot::GetStartNodeOptions() const
{
	TArray<FName> Options;
	if (DialogueID.IsNone())
	{
		return Options;
	}

	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Localization"),
		FString::Printf(TEXT("DialogueFlow_%s.csv"), *DialogueID.ToString()));
	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *Path))
	{
		return Options;
	}

	FCsvParser Parser(Content);
	const FCsvParser::FRows& Rows = Parser.GetRows();
	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		if (Rows[RowIndex].IsEmpty())
		{
			continue;
		}
		const FString NodeID = FString(Rows[RowIndex][0]).TrimStartAndEnd();
		if (!NodeID.IsEmpty())
		{
			Options.AddUnique(FName(*NodeID));
		}
	}
	return Options;
}

TArray<FName> ALCOInspectSpot::GetPromptKeyOptions() const
{
	TArray<FName> Options;
	FString Content;
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Localization/UI.csv"));
	if (!FFileHelper::LoadFileToString(Content, *Path))
	{
		return Options;
	}

	FCsvParser Parser(Content);
	const FCsvParser::FRows& Rows = Parser.GetRows();
	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		if (Rows[RowIndex].IsEmpty())
		{
			continue;
		}
		const FString Key = FString(Rows[RowIndex][0]).TrimStartAndEnd();
		if (Key.StartsWith(TEXT("INTERACT_")))
		{
			Options.AddUnique(FName(*Key));
		}
	}
	return Options;
}
