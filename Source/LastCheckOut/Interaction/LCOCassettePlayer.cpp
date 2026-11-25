#include "Interaction/LCOCassettePlayer.h"
#include "Interaction/LCOInteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ALCOCassettePlayer::ALCOCassettePlayer()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	CassetteAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("CassetteAudio"));
	CassetteAudio->SetupAttachment(RootComponent);
	CassetteAudio->bAutoActivate = false;

	InsertPrompt = NSLOCTEXT("LCOInteraction", "CassetteInsertPrompt", "카세트 재생");
	PlayPrompt = NSLOCTEXT("LCOInteraction", "CassettePlayPrompt", "재생");
	StopPrompt = NSLOCTEXT("LCOInteraction", "CassetteStopPrompt", "정지");
	MissingCassettePrompt = NSLOCTEXT("LCOInteraction", "CassetteMissingPrompt", "카세트테이프가 필요하다");
}

void ALCOCassettePlayer::BeginPlay()
{
	Super::BeginPlay();

	CassetteAudio->OnAudioFinished.AddDynamic(this, &ALCOCassettePlayer::HandleAudioFinished);

	for (const FLCOCassetteEntry& Entry : Cassettes)
	{
		if (Entry.ItemID.IsNone() || !Entry.Sound)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOCassettePlayer] %s has a cassette entry without ItemID or Sound"), *GetName());
		}
	}

	OnCassettePlayerInitialized(GetCurrentCassette());
}

void ALCOCassettePlayer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 맵 이동 등으로 소리가 끊길 때 "끝까지 재생"으로 처리되지 않도록
	bIgnoreAudioFinished = true;
	CassetteAudio->OnAudioFinished.RemoveDynamic(this, &ALCOCassettePlayer::HandleAudioFinished);

	Super::EndPlay(EndPlayReason);
}

void ALCOCassettePlayer::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	if (bPlaying)
	{
		StopInternal(true);
		return;
	}

	const FName NewCassette = FindCassetteToInsert(Interactor);
	if (!NewCassette.IsNone())
	{
		InsertCassette(NewCassette, Interactor->FindComponentByClass<UInventoryComponent>());
		return;
	}

	if (!GetCurrentCassette().IsNone())
	{
		PlayCurrentCassette();
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s: no cassette"), *GetName());
	OnCassetteMissing();
}

bool ALCOCassettePlayer::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return false;
}

FText ALCOCassettePlayer::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (bPlaying)
	{
		return StopPrompt;
	}

	if (!FindCassetteToInsert(Interactor).IsNone())
	{
		return InsertPrompt;
	}

	if (!GetCurrentCassette().IsNone())
	{
		return PlayPrompt;
	}

	return MissingCassettePrompt;
}

FLCOActorSaveState ALCOCassettePlayer::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;

	// 넣은 순서대로 저장 (마지막 = 현재 들어 있는 카세트)
	for (const FName ItemID : InsertedCassettes)
	{
		FLCOSavedItem& Saved = State.Items.AddDefaulted_GetRef();
		Saved.ItemID = ItemID;
		Saved.Quantity = 1;
	}

	return State;
}

void ALCOCassettePlayer::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 재생 중이던 소리는 연출 없이 끊음
	if (bPlaying)
	{
		bIgnoreAudioFinished = true;
		CassetteAudio->Stop();
		bIgnoreAudioFinished = false;
		bPlaying = false;
	}

	InsertedCassettes.Reset();
	for (const FLCOSavedItem& Saved : State.Items)
	{
		if (!Saved.ItemID.IsNone())
		{
			InsertedCassettes.Remove(Saved.ItemID);
			InsertedCassettes.Add(Saved.ItemID);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s LoadActorState (Current: %s, Inserted: %d)"), *GetName(), *GetCurrentCassette().ToString(), InsertedCassettes.Num());
	OnCassettePlayerInitialized(GetCurrentCassette());
}

void ALCOCassettePlayer::PlayCurrentCassette()
{
	const FName ItemID = GetCurrentCassette();
	const FLCOCassetteEntry* Entry = FindEntry(ItemID);
	if (!Entry || !Entry->Sound)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOCassettePlayer] %s: no sound for cassette %s"), *GetName(), *ItemID.ToString());
		return;
	}

	// 재생 중이면 끊고 처음부터
	StopInternal(false);

	CassetteAudio->SetSound(Entry->Sound);
	CassetteAudio->Play(0.f);
	bPlaying = true;

	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s Play %s"), *GetName(), *ItemID.ToString());
	OnPlaybackStarted(ItemID);
	OnPlaybackStartedDelegate.Broadcast(this, ItemID);
}

void ALCOCassettePlayer::StopCassette()
{
	StopInternal(true);
}

bool ALCOCassettePlayer::FindCassetteEntry(FName ItemID, FLCOCassetteEntry& OutEntry) const
{
	if (const FLCOCassetteEntry* Entry = FindEntry(ItemID))
	{
		OutEntry = *Entry;
		return true;
	}

	return false;
}

FName ALCOCassettePlayer::FindCassetteToInsert(const AActor* Interactor) const
{
	const UInventoryComponent* Inventory = IsValid(Interactor) ? Interactor->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		return NAME_None;
	}

	// 1) 아직 재생한 적 없는 카세트 (배열 순서)
	for (const FLCOCassetteEntry& Entry : Cassettes)
	{
		if (!Entry.ItemID.IsNone() && Inventory->HasItem(Entry.ItemID) && !InsertedCassettes.Contains(Entry.ItemID))
		{
			return Entry.ItemID;
		}
	}

	// 2) 모두 재생했으면 현재 카세트 다음 것부터 순환
	const int32 Num = Cassettes.Num();
	if (Num == 0)
	{
		return NAME_None;
	}

	const FName Current = GetCurrentCassette();
	const int32 CurrentIndex = Cassettes.IndexOfByPredicate([Current](const FLCOCassetteEntry& Entry) { return Entry.ItemID == Current; });
	for (int32 Offset = 1; Offset <= Num; ++Offset)
	{
		const FLCOCassetteEntry& Entry = Cassettes[(CurrentIndex + Offset + Num) % Num];
		if (!Entry.ItemID.IsNone() && Inventory->HasItem(Entry.ItemID))
		{
			return Entry.ItemID;
		}
	}

	return NAME_None;
}

void ALCOCassettePlayer::InsertCassette(FName ItemID, UInventoryComponent* Inventory)
{
	if (!Inventory || !Inventory->HasItem(ItemID))
	{
		return;
	}

	if (bConsumeCassette && !Inventory->RemoveItem(ItemID, 1))
	{
		return;
	}

	// 이전 카세트 재생은 끊음 (교체)
	StopInternal(false);

	InsertedCassettes.Remove(ItemID);
	InsertedCassettes.Add(ItemID);

	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s Insert %s"), *GetName(), *ItemID.ToString());

	if (InsertSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, InsertSound, GetActorLocation());
	}
	OnCassetteInserted(ItemID);

	PlayCurrentCassette();
}

void ALCOCassettePlayer::StopInternal(bool bPlayStopSound)
{
	if (!bPlaying)
	{
		return;
	}

	bPlaying = false;

	bIgnoreAudioFinished = true;
	CassetteAudio->Stop();
	bIgnoreAudioFinished = false;

	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s Stop"), *GetName());

	if (bPlayStopSound && StopSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, StopSound, GetActorLocation());
	}
	OnPlaybackStopped(GetCurrentCassette(), false);
}

const FLCOCassetteEntry* ALCOCassettePlayer::FindEntry(FName ItemID) const
{
	if (ItemID.IsNone())
	{
		return nullptr;
	}

	return Cassettes.FindByPredicate([ItemID](const FLCOCassetteEntry& Entry) { return Entry.ItemID == ItemID; });
}

void ALCOCassettePlayer::HandleAudioFinished()
{
	if (bIgnoreAudioFinished || !bPlaying)
	{
		return;
	}

	bPlaying = false;

	const FName ItemID = GetCurrentCassette();
	UE_LOG(LogTemp, Log, TEXT("[LCOCassettePlayer] %s Finished %s"), *GetName(), *ItemID.ToString());

	OnPlaybackStopped(ItemID, true);
	OnPlaybackFinishedDelegate.Broadcast(this, ItemID);
}
