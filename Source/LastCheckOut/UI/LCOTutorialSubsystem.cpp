#include "UI/LCOTutorialSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LastCheckOut.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOPhoneOverlayWidget.h"

const FName ULCOTutorialSubsystem::CameraTutorialId(TEXT("Camera"));
const FName ULCOTutorialSubsystem::NotebookTutorialId(TEXT("Notebook"));

namespace
{
	// 다른 위젯(대화창 등)보다 위
	constexpr int32 TutorialCardZOrder = 900;
}

void ULCOTutorialSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ULCONotebookSubsystem* Notebook = Collection.InitializeDependency<ULCONotebookSubsystem>();
	ULCOStorySubsystem* Story = Collection.InitializeDependency<ULCOStorySubsystem>();

	if (Notebook)
	{
		Notebook->OnNotebookEntryAdded.AddUniqueDynamic(this, &ThisClass::HandleNotebookEntryAdded);
	}
	if (Story)
	{
		Story->OnStoryFlagUnlocked.AddUniqueDynamic(this, &ThisClass::HandleStoryFlagUnlocked);
	}
}

void ULCOTutorialSubsystem::Deinitialize()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	CloseCard();
	PendingTutorials.Empty();
	Super::Deinitialize();
}

FName ULCOTutorialSubsystem::MakeShownFlag(FName TutorialId)
{
	return FName(*FString::Printf(TEXT("TUT_SHOWN_%s"), *TutorialId.ToString()));
}

bool ULCOTutorialSubsystem::HasShownTutorial(FName TutorialId) const
{
	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	return Story && Story->HasStateFlag(MakeShownFlag(TutorialId));
}

void ULCOTutorialSubsystem::RequestTutorial(FName TutorialId)
{
	if (TutorialId.IsNone() || HasShownTutorial(TutorialId) || PendingTutorials.Contains(TutorialId)) return;

	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] RequestTutorial: %s"), *TutorialId.ToString());
	PendingTutorials.Add(TutorialId);
	EnsureTicker();
}

void ULCOTutorialSubsystem::HandleNotebookEntryAdded(const FLCONotebookEntry& Entry)
{
	CheckNotebookTutorial();
}

void ULCOTutorialSubsystem::HandleStoryFlagUnlocked(ELCOStoryFlag Flag)
{
	CheckNotebookTutorial();
}

void ULCOTutorialSubsystem::CheckNotebookTutorial()
{
	if (HasShownTutorial(NotebookTutorialId)) return;

	const ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>();
	if (Story && Story->HasAvailableDeduction())
	{
		RequestTutorial(NotebookTutorialId);
	}
}

void ULCOTutorialSubsystem::EnsureTicker()
{
	if (TickerHandle.IsValid()) return;
	// 코어 티커: 게임 일시정지·레벨 이동과 상관없이 매 프레임 확인
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Tick));
}

APlayerController* ULCOTutorialSubsystem::GetReadyPlayerController() const
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PC || !PC->GetPawn() || !PC->IsLocalController()) return nullptr;

	UWorld* World = PC->GetWorld();
	if (!World || !World->IsGameWorld() || UGameplayStatics::IsGamePaused(World)) return nullptr;

	// 수첩·인벤토리·메뉴 등 마우스 커서를 쓰는 UI가 열려 있으면 대기
	if (PC->bShowMouseCursor) return nullptr;

	// 대화 중이면 대화가 끝난 뒤에
	if (const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
	{
		if (const ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			if (Dialogue->IsDialogueActive()) return nullptr;
		}
	}
	return PC;
}

bool ULCOTutorialSubsystem::Tick(float DeltaTime)
{
	if (ActiveCard)
	{
		// 카드 위젯이 레벨 이동 등으로 사라졌으면 상태만 정리
		if (bCloseRequested || !ActivePlayerController.IsValid() || !ActiveCard->IsInViewport())
		{
			CloseCard();
		}
		return true;
	}

	// 이미 본 튜토리얼은 대기열에서 제거
	PendingTutorials.RemoveAll([this](FName Id) { return HasShownTutorial(Id); });
	if (PendingTutorials.Num() == 0)
	{
		TickerHandle.Reset();
		return false;	// 티커 해제
	}

	if (APlayerController* PC = GetReadyPlayerController())
	{
		const FName Id = PendingTutorials[0];
		PendingTutorials.RemoveAt(0);
		ShowCard(PC, Id);
	}
	return true;
}

void ULCOTutorialSubsystem::ShowCard(APlayerController* PC, FName TutorialId)
{
	ULCOPhoneOverlayWidget* Card = CreateWidget<ULCOPhoneOverlayWidget>(PC);
	if (!Card) return;

	Card->ConfigureTutorial(TutorialId, false);
	// 상호작용(F)으로 증거를 줍다가 뜬 경우: F를 한 번 뗀 뒤부터 홀드 인정
	const bool bFHeld = PC->IsInputKeyDown(EKeys::F);
	Card->BeginStandaloneHold(HoldToCloseSeconds, bFHeld, FSimpleDelegate::CreateUObject(this, &ThisClass::HandleCardHoldComplete));
	Card->AddToViewport(TutorialCardZOrder);

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Card->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(InputMode);
	PC->FlushPressedKeys();
	PC->SetShowMouseCursor(false);

	bPausedByCard = !UGameplayStatics::IsGamePaused(PC);
	if (bPausedByCard) UGameplayStatics::SetGamePaused(PC, true);

	ActiveCard = Card;
	ActivePlayerController = PC;
	bCloseRequested = false;

	// 본 것으로 기록 (세이브 대상)
	if (ULCOStorySubsystem* Story = GetGameInstance()->GetSubsystem<ULCOStorySubsystem>())
	{
		Story->SetStateFlag(MakeShownFlag(TutorialId));
	}
	UE_LOG(LogLCOCore, Log, TEXT("[LCOTutorialSubsystem] ShowCard: %s"), *TutorialId.ToString());
}

void ULCOTutorialSubsystem::HandleCardHoldComplete()
{
	// 위젯 틱 안에서 불리므로 실제 닫기는 다음 티커에서
	bCloseRequested = true;
}

void ULCOTutorialSubsystem::CloseCard()
{
	if (ActiveCard)
	{
		ActiveCard->RemoveFromParent();
		ActiveCard = nullptr;
	}

	if (APlayerController* PC = ActivePlayerController.Get())
	{
		if (bPausedByCard) UGameplayStatics::SetGamePaused(PC, false);
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		PC->FlushPressedKeys();
	}

	ActivePlayerController.Reset();
	bPausedByCard = false;
	bCloseRequested = false;
}
