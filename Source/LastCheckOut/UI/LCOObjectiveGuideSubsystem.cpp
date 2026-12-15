#include "UI/LCOObjectiveGuideSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LCOWaypointMarker.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Containers/UnrealString.h"
#include "Serialization/Csv/CsvParser.h"
#include "HAL/IConsoleManager.h"
#include "Inventory/InventoryComponent.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Story/LCOStoryIDs.h"
#include "Story/LCOStorySubsystem.h"
#include "UI/LCOCameraUISubsystem.h"
#include "UI/LCOCameraUIWidget.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "UI/LCOLocationCaptionWidget.h"
#include "UI/LCOObjectiveGuideWidget.h"
#include "UI/LCONotificationSubsystem.h"

namespace
{
	constexpr double CaptionCheckInterval = 0.25;
}

ULCOObjectiveGuideSubsystem::ULCOObjectiveGuideSubsystem()
{
	auto AddDefinition = [this](ELCOObjectiveTrack Track, const TCHAR* Key, const TCHAR* Show, const TCHAR* Previous, const TCHAR* Complete)
	{
		FLCOObjectiveDefinition Def;
		Def.Track = Track;
		Def.ObjectiveKey = Key;
		Def.RequiredStateFlag = Show;
		Def.RequiredCompletedObjective = Previous;
		Def.CompleteStateFlag = Complete;
		ObjectiveDefinitions.Add(Def);
	};
	AddDefinition(ELCOObjectiveTrack::Photo, TEXT("OBJECTIVE_SUB_PHOTO_OUTDOOR"), TEXT("PhotoQuest_Accepted"), TEXT(""), TEXT("PhotoQuest_OutdoorDone"));
	AddDefinition(ELCOObjectiveTrack::Photo, TEXT("OBJECTIVE_SUB_PHOTO_MAIN"), TEXT(""), TEXT("OBJECTIVE_SUB_PHOTO_OUTDOOR"), TEXT("PhotoQuest_ReadyToReport"));
	AddDefinition(ELCOObjectiveTrack::Photo, TEXT("OBJECTIVE_SUB_PHOTO_REPORT"), TEXT(""), TEXT("OBJECTIVE_SUB_PHOTO_MAIN"), TEXT("PhotoQuest_Reported"));
	AddDefinition(ELCOObjectiveTrack::Bartender, TEXT("OBJECTIVE_SUB_BARTENDER_LIQUEUR"), TEXT("BT_Q1_Accepted"), TEXT(""), TEXT("BT_Q1_Done"));
	AddDefinition(ELCOObjectiveTrack::Bartender, TEXT("OBJECTIVE_SUB_BARTENDER_COFFEE"), TEXT("BT_Q1_Done"), TEXT("OBJECTIVE_SUB_BARTENDER_LIQUEUR"), TEXT("BT_Q2_Done"));
}

void ULCOObjectiveGuideSubsystem::LoadObjectiveTiers()
{
	ObjectiveTiers.Reset();
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Localization/ObjectiveTiers.csv"));
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] Failed to load %s"), *Path);
		return;
	}
	if (Bytes.Num() >= 3 && Bytes[0] == 0xef && Bytes[1] == 0xbb && Bytes[2] == 0xbf)
		Bytes.RemoveAt(0, 3, EAllowShrinking::No);
	FUTF8ToTCHAR Utf8(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
	const FString Content(Utf8.Length(), Utf8.Get());
	FCsvParser Parser(Content);
	const auto& Rows = Parser.GetRows();
	if (Rows.IsEmpty()) return;
	TMap<FString, int32> Columns;
	for (int32 I = 0; I < Rows[0].Num(); ++I) Columns.Add(FString(Rows[0][I]).TrimStartAndEnd(), I);
	for (const TCHAR* Column : {TEXT("Track"), TEXT("Tier"), TEXT("ObjectiveKey"), TEXT("Target"), TEXT("Requires"), TEXT("SkipIf")})
		if (!Columns.Contains(Column))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] Missing tier column: %s"), Column);
			return;
		}
	for (int32 I = 1; I < Rows.Num(); ++I)
	{
		auto Cell = [&](const TCHAR* Column) -> FString
		{
			const int32 Index = Columns.FindChecked(Column);
			return Rows[I].IsValidIndex(Index) ? FString(Rows[I][Index]).TrimStartAndEnd() : FString();
		};
		const FString Track = Cell(TEXT("Track"));
		if (Track.IsEmpty()) continue;
		FLCOObjectiveTierRow Row;
		Row.ObjectiveKey = FName(*Cell(TEXT("ObjectiveKey")));
		if ((Track != TEXT("Fall") && Track != TEXT("Past")) || !LexTryParseString(Row.Tier, *Cell(TEXT("Tier")))
			|| Row.Tier < 0 || Row.ObjectiveKey.IsNone()
			|| ((Row.Tier == 0) != (Row.ObjectiveKey == FName(TEXT("__START__")))))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] Invalid tier CSV row %d"), I + 1);
			continue;
		}
		Row.Track = Track == TEXT("Fall") ? ELCOObjectiveTrack::Main : ELCOObjectiveTrack::Past;
		Row.Target = FName(*Cell(TEXT("Target")));
		Row.Requires = Cell(TEXT("Requires"));
		Row.SkipIf = Cell(TEXT("SkipIf"));
		ObjectiveTiers.Add(MoveTemp(Row));
	}
	ObjectiveTiers.StableSort([](const FLCOObjectiveTierRow& A, const FLCOObjectiveTierRow& B) { return A.Tier < B.Tier; });
}

bool ULCOObjectiveGuideSubsystem::EvaluateTierCondition(const FString& Expression) const
{
	if (Expression.TrimStartAndEnd().IsEmpty()) return true;
	const UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	const ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	auto TokenValue = [&](const FString& Token)
	{
		if (Token.StartsWith(TEXT("GUIDE:"))) return IsGuideObjectiveCompleted(FName(*Token.Mid(6)));
		if (Token.StartsWith(TEXT("MAP:")))
		{
			const UWorld* World = ActiveWorld.Get();
			return World && UWorld::RemovePIEPrefix(World->GetMapName()) == Token.Mid(4);
		}
		if (Token.StartsWith(TEXT("ITEM:")))
		{
			const APlayerController* PC = GetLocalPlayer() ? GetLocalPlayer()->GetPlayerController(GetWorld()) : nullptr;
			const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			const UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
			return Inventory && Inventory->HasItem(FName(*Token.Mid(5)));
		}
		// Named notebook IDs (including photo spots) resolve through ownership first.
		if (Notebook && Notebook->HasEntry(FName(*Token))) return true;
		// Canonical clue IDs reserve one letter followed by digits; flags such as Stage1 remain flags.
		bool bEntryID = Token.Len() > 1 && FChar::IsAlpha(Token[0]);
		for (int32 I = 1; I < Token.Len(); ++I) bEntryID &= FChar::IsDigit(Token[I]);
		if (bEntryID) return false;
		return Story && Story->HasStateFlag(FName(*Token));
	};
	int32 Pos = 0, Depth = 0;
	bool bValid = true;
	auto Space = [&]() { while (Pos < Expression.Len() && FChar::IsWhitespace(Expression[Pos])) ++Pos; };
	auto Consume = [&](TCHAR C) { Space(); if (Pos < Expression.Len() && Expression[Pos] == C) { ++Pos; return true; } return false; };
	TFunction<bool()> Or, And, Unary;
	Unary = [&]() -> bool
	{
		if (++Depth > 64) { bValid = false; --Depth; return false; }
		ON_SCOPE_EXIT { --Depth; };
		if (Consume('!')) return !Unary();
		if (Consume('(')) { const bool Value = Or(); if (!Consume(')')) bValid = false; return Value; }
		Space();
		const int32 Begin = Pos;
		while (Pos < Expression.Len() && (FChar::IsAlnum(Expression[Pos]) || Expression[Pos] == '_' || Expression[Pos] == ':')) ++Pos;
		const FString Token = Expression.Mid(Begin, Pos - Begin);
		FString Identifier = Token;
		if (Token.StartsWith(TEXT("GUIDE:"))) Identifier = Token.Mid(6);
		else if (Token.StartsWith(TEXT("ITEM:"))) Identifier = Token.Mid(5);
		else if (Token.StartsWith(TEXT("MAP:"))) Identifier = Token.Mid(4);
		if (Identifier.IsEmpty() || Identifier.Contains(TEXT(":")) || FChar::IsDigit(Identifier[0])) { bValid = false; return false; }
		return TokenValue(Token);
	};
	And = [&]() { bool Value = Unary(); while (Consume('&')) { const bool Right = Unary(); Value = Value && Right; } return Value; };
	Or = [&]() { bool Value = And(); while (Consume('|')) { const bool Right = And(); Value = Value || Right; } return Value; };
	const bool Value = Or();
	Space();
	if (!bValid || Pos != Expression.Len())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] Invalid tier condition: %s"), *Expression);
		return false;
	}
	return Value;
}

bool ULCOObjectiveGuideSubsystem::IsTrackStarted(ELCOObjectiveTrack Track) const
{
	if (Track != ELCOObjectiveTrack::Main && Track != ELCOObjectiveTrack::Past) return true;
	const FLCOObjectiveTierRow* Start = ObjectiveTiers.FindByPredicate([Track](const FLCOObjectiveTierRow& Row) { return Row.Track == Track && Row.Tier == 0; });
	return Start && EvaluateTierCondition(Start->Requires);
}

bool ULCOObjectiveGuideSubsystem::IsTierRowComplete(const FLCOObjectiveTierRow& Row) const
{
	const UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	return (!Row.Target.IsNone() && Notebook && Notebook->HasEntry(Row.Target))
		|| (!Row.SkipIf.TrimStartAndEnd().IsEmpty() && EvaluateTierCondition(Row.SkipIf));
}

bool ULCOObjectiveGuideSubsystem::ReconcileTierObjectives()
{
	bool bChanged = false;
	for (ELCOObjectiveTrack Track : {ELCOObjectiveTrack::Main, ELCOObjectiveTrack::Past})
	{
		if (!IsTrackStarted(Track))
		{
			if (Track == ELCOObjectiveTrack::Past) bChanged |= CurrentObjectiveKeys.Remove(Track) > 0;
			continue;
		}
		FName FirstIncomplete, Selected;
		// Resolve GUIDE dependencies before selecting the current row.
		for (int32 Pass = 0; Pass <= ObjectiveTiers.Num(); ++Pass)
		{
			bool bRecorded = false;
			for (const FLCOObjectiveTierRow& Row : ObjectiveTiers)
			{
				if (Row.Track != Track || Row.Tier == 0) continue;
				KnownObjectiveTracks.Add(Row.ObjectiveKey, Track);
				if (IsTierRowComplete(Row) && !IsGuideObjectiveCompleted(Row.ObjectiveKey))
				{
					CompletedGuideObjectives.Add(Row.ObjectiveKey);
					UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Tier objective completed: %s"), *Row.ObjectiveKey.ToString());
					bChanged = bRecorded = true;
				}
			}
			if (!bRecorded) break;
		}
		for (const FLCOObjectiveTierRow& Row : ObjectiveTiers)
		{
			if (Row.Track != Track || Row.Tier == 0 || IsTierRowComplete(Row)) continue;
			if (FirstIncomplete.IsNone()) FirstIncomplete = Row.ObjectiveKey;
			if (Selected.IsNone() && EvaluateTierCondition(Row.Requires)) Selected = Row.ObjectiveKey;
		}
		if (Selected.IsNone()) Selected = FirstIncomplete;
		bChanged |= CurrentObjectiveKeys.FindRef(Track) != Selected;
		if (Selected.IsNone()) CurrentObjectiveKeys.Remove(Track);
		else CurrentObjectiveKeys.Add(Track, Selected);
	}
	return bChanged;
}

bool ULCOObjectiveGuideSubsystem::IsTrackComplete(ELCOObjectiveTrack Track) const
{
	if (Track == ELCOObjectiveTrack::Main || Track == ELCOObjectiveTrack::Past)
	{
		if (!IsTrackStarted(Track)) return false;
		bool bHasRows = false;
		for (const FLCOObjectiveTierRow& Row : ObjectiveTiers)
			if (Row.Track == Track && Row.Tier != 0) { bHasRows = true; if (!IsTierRowComplete(Row)) return false; }
		return bHasRows;
	}
	return CurrentObjectiveKeys.FindRef(Track).IsNone() && !GetCompletedObjectivesForTrack(Track).IsEmpty();
}

TArray<FName> ULCOObjectiveGuideSubsystem::GetCompletedObjectivesForTrack(ELCOObjectiveTrack Track) const
{
	TArray<FName> Result;
	for (FName Key : CompletedGuideObjectives) if (ResolveObjectiveTrack(Key) == Track) Result.Add(Key);
	return Result;
}

void ULCOObjectiveGuideSubsystem::DumpObjectives() const
{
	for (ELCOObjectiveTrack Track : GetObjectiveTracks())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCO.Objective] %s START=%d Current=%s Complete=%d"),
			*StaticEnum<ELCOObjectiveTrack>()->GetNameStringByValue(static_cast<int64>(Track)),
			IsTrackStarted(Track), *CurrentObjectiveKeys.FindRef(Track).ToString(), IsTrackComplete(Track));
		for (const FLCOObjectiveTierRow& Row : ObjectiveTiers)
			if (Row.Track == Track) UE_LOG(LogTemp, Log, TEXT("  Tier=%d %s Complete=%d Requires=%d"),
				Row.Tier, *Row.ObjectiveKey.ToString(), Row.Tier != 0 && IsTierRowComplete(Row), EvaluateTierCondition(Row.Requires));
	}
}

bool ULCOObjectiveGuideSubsystem::IsObjectiveTrackingLocked() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GI = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	const ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return Story && Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveActive)
		&& !Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveDone);
}

void ULCOObjectiveGuideSubsystem::SetTrackedTrack(ELCOObjectiveTrack Track)
{
	if (!TutorialObjectiveKey.IsNone() && TutorialObjectiveWorld == ActiveWorld) return;
	if (Track != ELCOObjectiveTrack::Main && IsObjectiveTrackingLocked()) return;
	if (!GetObjectiveTracks().Contains(Track) || (Track == ELCOObjectiveTrack::Past && !IsTrackStarted(Track))) return;
	if (TrackedTrack == Track) return;
	TrackedTrack = Track;
	bReturnToMainAfterCompletion = false;
	RemoveGuideWidget();
	RefreshGuide();
	OnTrackedTrackChanged.Broadcast(TrackedTrack);
}

TArray<FLCOActiveObjective> ULCOObjectiveGuideSubsystem::GetActiveObjectives() const
{
	TArray<FLCOActiveObjective> Result;
	const bool bTrackingLocked = IsObjectiveTrackingLocked();
	for (ELCOObjectiveTrack Track : GetObjectiveTracks())
	{
		if (Track == ELCOObjectiveTrack::Past && !IsTrackStarted(Track)) continue;
		const FName Key = bTrackingLocked && Track == ELCOObjectiveTrack::Main
			? LCOStoryIDs::RestoreBasementPowerObjective : CurrentObjectiveKeys.FindRef(Track);
		if (Key.IsNone() || IsGuideObjectiveCompleted(Key)) continue;
		FLCOActiveObjective Entry;
		Entry.Track = Track;
		Entry.ObjectiveKey = Key;
		Result.Add(Entry);
	}
	return Result;
}

void ULCOObjectiveGuideSubsystem::RestoreObjectiveTracks(ELCOObjectiveTrack Track, const TMap<ELCOObjectiveTrack, FName>& Keys)
{
	TrackBeforeTrackingLock.Reset();
	CurrentObjectiveKeys = Keys;
	bPastTrackStarted = IsTrackStarted(ELCOObjectiveTrack::Past);
	KnownObjectiveTracks.Reset();
	for (const auto& Pair : Keys) KnownObjectiveTracks.Add(Pair.Value, Pair.Key);
	TrackedTrack = IsObjectiveTrackingLocked() || (Track == ELCOObjectiveTrack::Past && !IsTrackStarted(Track))
		? ELCOObjectiveTrack::Main : Track;
	bReturnToMainAfterCompletion = false;
	ReconcileTierObjectives();
	SyncNotebookObjectives();
	RestartCurrentWorld();
	OnTrackedTrackChanged.Broadcast(TrackedTrack);
}

ELCOObjectiveTrack ULCOObjectiveGuideSubsystem::ResolveObjectiveTrack(FName Key) const
{
	for (const FLCOObjectiveTierRow& Row : ObjectiveTiers) if (Row.Tier != 0 && Row.ObjectiveKey == Key) return Row.Track;
	for (const FLCOObjectiveDefinition& Def : ObjectiveDefinitions) if (Def.ObjectiveKey == Key) return Def.Track;
	if (const ELCOObjectiveTrack* Track = KnownObjectiveTracks.Find(Key)) return *Track;
	const UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	FLCONotebookEntry Entry;
	if (Notebook && Notebook->FindEntry(Key, Entry)) return Entry.ObjectiveTrack;
	return ELCOObjectiveTrack::Main;
}

const FLCOObjectiveDefinition* ULCOObjectiveGuideSubsystem::FindObjectiveDefinition(FName Key) const
{
	return ObjectiveDefinitions.FindByPredicate([Key](const FLCOObjectiveDefinition& Def) { return Def.ObjectiveKey == Key; });
}

bool ULCOObjectiveGuideSubsystem::HasObjectiveDefinitions(ELCOObjectiveTrack Track) const
{
	return ObjectiveDefinitions.ContainsByPredicate([Track](const FLCOObjectiveDefinition& Def) { return Def.Track == Track; });
}

TArray<ELCOObjectiveTrack> ULCOObjectiveGuideSubsystem::GetObjectiveTracks() const
{
	TArray<ELCOObjectiveTrack> Tracks { ELCOObjectiveTrack::Main, ELCOObjectiveTrack::Past, ELCOObjectiveTrack::Photo, ELCOObjectiveTrack::Bartender };
	for (const FLCOObjectiveDefinition& Def : ObjectiveDefinitions) Tracks.AddUnique(Def.Track);
	for (const auto& Ptr : WorldMarkers) if (Ptr.IsValid()) Tracks.AddUnique(Ptr->Track);
	for (const auto& Pair : CurrentObjectiveKeys) Tracks.AddUnique(Pair.Key);
	return Tracks;
}

bool ULCOObjectiveGuideSubsystem::IsDefinitionComplete(const FLCOObjectiveDefinition& Definition) const
{
	const UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	// Reporting clears ReadyToReport, including in older photo saves.
	return Story && ((Definition.Track == ELCOObjectiveTrack::Photo && Story->HasStateFlag(TEXT("PhotoQuest_Reported")))
		|| (!Definition.CompleteStateFlag.IsNone() && Story->HasStateFlag(Definition.CompleteStateFlag)));
}

bool ULCOObjectiveGuideSubsystem::IsDefinitionVisible(const FLCOObjectiveDefinition& Definition) const
{
	const UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	return (Definition.RequiredStateFlag.IsNone() || (Story && Story->HasStateFlag(Definition.RequiredStateFlag)))
		&& (Definition.RequiredCompletedObjective.IsNone() || IsGuideObjectiveCompleted(Definition.RequiredCompletedObjective));
}

bool ULCOObjectiveGuideSubsystem::ReconcileDefinitionObjectives()
{
	bool bChanged = false;
	for (int32 Index = CompletedGuideObjectives.Num() - 1; Index >= 0; --Index)
	{
		const FName Key = CompletedGuideObjectives[Index];
		const FLCOObjectiveDefinition* Definition = FindObjectiveDefinition(Key);
		if ((Definition && !IsDefinitionComplete(*Definition))
			|| (!Definition && HasObjectiveDefinitions(ResolveObjectiveTrack(Key))))
		{
			CompletedGuideObjectives.RemoveAt(Index);
			bChanged = true;
			UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Removed invalid saved completion without definition state: %s"), *Key.ToString());
		}
	}

	TSet<ELCOObjectiveTrack> Tracks;
	for (const FLCOObjectiveDefinition& Def : ObjectiveDefinitions)
	{
		Tracks.Add(Def.Track);
		KnownObjectiveTracks.Add(Def.ObjectiveKey, Def.Track);
	}
	for (ELCOObjectiveTrack Track : Tracks)
	{
		FName SelectedKey;
		for (const FLCOObjectiveDefinition& Def : ObjectiveDefinitions)
		{
			if (Def.Track != Track || IsGuideObjectiveCompleted(Def.ObjectiveKey) || !IsDefinitionVisible(Def)) continue;
			if (IsDefinitionComplete(Def))
			{
				RecordObjectiveKey(Def.ObjectiveKey, true);
				bChanged = true;
				continue;
			}
			SelectedKey = Def.ObjectiveKey;
			break;
		}
		bChanged |= CurrentObjectiveKeys.FindRef(Track) != SelectedKey;
		if (SelectedKey.IsNone()) CurrentObjectiveKeys.Remove(Track);
		else CurrentObjectiveKeys.Add(Track, SelectedKey);
	}
	return bChanged;
}

void ULCOObjectiveGuideSubsystem::RecordObjectiveKey(FName Key, bool bFromDefinition)
{
	if (Key.IsNone()) return;
	const FLCOObjectiveDefinition* Definition = FindObjectiveDefinition(Key);
	if (!bFromDefinition && (Definition || HasObjectiveDefinitions(ResolveObjectiveTrack(Key))))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Ignored marker completion for definition objective: %s"), *Key.ToString());
		return;
	}
	if (bFromDefinition && (!Definition || !IsDefinitionComplete(*Definition))) return;
	if (CompletedGuideObjectives.Contains(Key)) return;
	CompletedGuideObjectives.Add(Key);
	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Objective completed: %s"), *Key.ToString());
}

void ULCOObjectiveGuideSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	// 대화 종료(첫 대화 완료 조건) 감지용. 같은 LocalPlayer 서브시스템이라 먼저 만들어지도록
	ULCODialogueSubsystem* Dialogue = Collection.InitializeDependency<ULCODialogueSubsystem>();

	Super::Initialize(Collection);
	LoadObjectiveTiers();

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (Dialogue)
	{
		Dialogue->OnDialogueFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	}

	if (UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr)
	{
		if (ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->OnStateFlagChanged.AddUniqueDynamic(this, &ThisClass::HandleStateFlagChanged);
		}
		if (ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			Loading->OnLoadingFinished.AddUniqueDynamic(this, &ThisClass::HandleLoadingFinished);
		}
		if (ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			Localization->OnLanguageChanged.AddUniqueDynamic(this, &ThisClass::HandleLanguageChanged);
		}
		if (ULCOGameSettingsSubsystem* GameSettings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			GameSettings->OnKeyMappingChanged.AddUniqueDynamic(this, &ThisClass::HandleKeyMappingChanged);
			GameSettings->OnGamepadBindingsChanged.AddUObject(this, &ThisClass::RefreshControlHints);
			GameSettings->OnControlHintModeChanged.AddUObject(this, &ThisClass::RefreshControlHints);
		}
		if (ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>())
		{
			Notebook->OnNotebookChanged.AddUniqueDynamic(this, &ThisClass::HandleNotebookChanged);
		}
	}

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
		{
			TryStartForWorld(PlayerController->GetWorld());
		}
	}
}

void ULCOObjectiveGuideSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (ULCODialogueSubsystem* Dialogue = LocalPlayer->GetSubsystem<ULCODialogueSubsystem>())
		{
			Dialogue->OnDialogueFinished.RemoveDynamic(this, &ThisClass::HandleDialogueFinished);
		}
	}

	if (UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr)
	{
		if (ULCOStorySubsystem* Story = GameInstance->GetSubsystem<ULCOStorySubsystem>())
		{
			Story->OnStateFlagChanged.RemoveDynamic(this, &ThisClass::HandleStateFlagChanged);
		}
		if (ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>())
		{
			Loading->OnLoadingFinished.RemoveDynamic(this, &ThisClass::HandleLoadingFinished);
		}
		if (ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
		{
			Localization->OnLanguageChanged.RemoveDynamic(this, &ThisClass::HandleLanguageChanged);
		}
		if (ULCOGameSettingsSubsystem* GameSettings = GameInstance->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			GameSettings->OnKeyMappingChanged.RemoveDynamic(this, &ThisClass::HandleKeyMappingChanged);
			GameSettings->OnGamepadBindingsChanged.RemoveAll(this);
			GameSettings->OnControlHintModeChanged.RemoveAll(this);
		}
		if (ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>())
		{
			Notebook->OnNotebookChanged.RemoveDynamic(this, &ThisClass::HandleNotebookChanged);
		}
	}

	CleanupGuide();
	Super::Deinitialize();
}

void ULCOObjectiveGuideSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	if (NewPlayerController)
	{
		TryStartForWorld(NewPlayerController->GetWorld());
	}
}

void ULCOObjectiveGuideSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (TutorialObjectiveWorld.Get() == World)
	{
		TutorialObjectiveWorld.Reset();
		TutorialObjectiveKey = NAME_None;
		TutorialMarker.Reset();
	}
	// 맵이 바뀌면 전부 사라짐
	if (ActiveWorld.Get() == World || (GuideWidget && GuideWidget->GetWorld() == World))
	{
		CleanupGuide();
	}
}

void ULCOObjectiveGuideSubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	TryStartForWorld(LoadedWorld);
}

void ULCOObjectiveGuideSubsystem::TryStartForWorld(UWorld* World)
{
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	// 같은 맵이면 다시 판정만 (PostLoadMap / PlayerControllerChanged가 둘 다 올 수 있음)
	if (ActiveWorld.Get() == World)
	{
		RefreshGuide();
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || !LocalPlayer->GetPlayerController(World))
	{
		return;
	}

	CleanupGuide();

	TArray<ALCOWaypointMarker*> Found;
	for (TActorIterator<ALCOWaypointMarker> It(World); It; ++It)
	{
		if (!It->HasAnyFlags(RF_Transient)) Found.Add(*It);
	}

	// Order 순 (같으면 이름 순으로 항상 같은 결과)
	Found.Sort([](const ALCOWaypointMarker& A, const ALCOWaypointMarker& B)
	{
		return A.GetOrder() != B.GetOrder() ? A.GetOrder() < B.GetOrder() : A.GetName() < B.GetName();
	});

	ActiveWorld = World;
	for (ALCOWaypointMarker* Marker : Found)
	{
		WorldMarkers.Add(Marker);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] %d marker(s) in %s"), WorldMarkers.Num(), *World->GetMapName());
	RefreshGuide();
}

FName ULCOObjectiveGuideSubsystem::GetMarkerObjectiveKey(const ALCOWaypointMarker* Marker)
{
	return Marker ? Marker->GetObjectiveTextKey() : NAME_None;
}

bool ULCOObjectiveGuideSubsystem::IsShowConditionMet(const ALCOWaypointMarker* Marker) const
{
	if (!Marker)
	{
		return false;
	}

	const FName RequiredFlag = Marker->GetRequiredStateFlag();
	if (!RequiredFlag.IsNone())
	{
		const UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
		const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
		if (!Story || !Story->HasStateFlag(RequiredFlag))
		{
			return false;
		}
	}

	const FName RequiredObjective = Marker->GetRequiredCompletedObjective();
	return RequiredObjective.IsNone() || IsGuideObjectiveCompleted(RequiredObjective);
}

bool ULCOObjectiveGuideSubsystem::IsCompleteConditionMet(const ALCOWaypointMarker* Marker, bool& bOutNeedsPawn) const
{
	bOutNeedsPawn = false;
	if (!Marker)
	{
		return false;
	}

	const FName Value = Marker->GetCompleteValue();
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;

	switch (Marker->GetCompleteCondition())
	{
	case ELCOWaypointCompleteCondition::HasItem:
	{
		const UWorld* World = ActiveWorld.Get();
		const APlayerController* PlayerController = (LocalPlayer && World) ? LocalPlayer->GetPlayerController(World) : nullptr;
		const APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
		if (!Pawn)
		{
			bOutNeedsPawn = true;
			return false;
		}
		const UInventoryComponent* Inventory = Pawn->FindComponentByClass<UInventoryComponent>();
		return Inventory && !Value.IsNone() && Inventory->HasItem(Value);
	}

	case ELCOWaypointCompleteCondition::NotebookEntry:
	{
		const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		return Notebook && !Value.IsNone() && Notebook->HasEntry(Value);
	}

	case ELCOWaypointCompleteCondition::FirstConversationCompleted:
	{
		const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		return Dialogue && !Value.IsNone() && Dialogue->GetCompletedFirstConversations().Contains(Value);
	}

	case ELCOWaypointCompleteCondition::StateFlag:
	{
		const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
		if (Story && !Value.IsNone() && Story->HasStateFlag(Value)) return true;

		// Saves that already obtained E01 have passed the new arrival conversation.
		if (Value == FName(TEXT("C1_BellboyArrivalTalked")))
		{
			const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
			return Notebook && Notebook->HasEntry(TEXT("E01"));
		}
		return false;
	}

	case ELCOWaypointCompleteCondition::DialogueEvent:
	{
		const ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
		return Notebook && Notebook->HasReceivedDialogueEvent(Value);
	}

	case ELCOWaypointCompleteCondition::PhotoSpotCaptured:
	{
		const ULCOPhotoQuestSubsystem* PhotoQuest = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOPhotoQuestSubsystem>() : nullptr;
		return PhotoQuest && PhotoQuest->IsSpotCaptured(Value);
	}

	case ELCOWaypointCompleteCondition::None:
	default:
		return false;
	}
}

void ULCOObjectiveGuideSubsystem::SetTutorialObjective(FName ObjectiveKey, ALCOWaypointMarker* Marker)
{
	TutorialObjectiveKey = ObjectiveKey;
	TutorialMarker = Marker;
	TutorialObjectiveWorld = !ObjectiveKey.IsNone() && GetLocalPlayer() ? GetLocalPlayer()->GetWorld() : nullptr;
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::RefreshGuide()
{
	UWorld* World = ActiveWorld.Get();
	if (!World) return;
	if (bRefreshing)
	{
		bRefreshPending = true;
		return;
	}
	bRefreshPending = false;
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	if (IsLoadingScreenActive()) { bWaitingForLoading = true; return; }
	bWaitingForLoading = false;
	if (!TutorialObjectiveKey.IsNone() && TutorialObjectiveWorld.Get() == World)
	{
		if (DisplayedObjectiveKey != TutorialObjectiveKey || ActiveMarker != TutorialMarker) RemoveGuideWidget();
		if (!GuideWidget) ShowMarker(TutorialMarker.Get(), TutorialObjectiveKey, false);
		return;
	}
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PC = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		if (!BoundInventory.IsValid() || BoundInventory->GetOwner() != Pawn) BindInventory(Pawn);
	const UGameInstance* GI = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	const int32 PreviousCompletedCount = CompletedGuideObjectives.Num();
	const FName PreviousTrackedKey = CurrentObjectiveKeys.FindRef(TrackedTrack);
	const bool bPastStartedNow = IsTrackStarted(ELCOObjectiveTrack::Past);
	const bool bNotifyPastStarted = bPastStartedNow && !bPastTrackStarted;
	bPastTrackStarted = bPastStartedNow;
	const bool bTierStateChanged = ReconcileTierObjectives();
	const bool bDefinitionStateChanged = ReconcileDefinitionObjectives();
	const bool bBasementObjectiveActive = IsObjectiveTrackingLocked();
	const ULCOStorySubsystem* Story = GI ? GI->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (Story && Story->HasStateFlag(LCOStoryIDs::BasementPowerObjectiveDone))
	{
		RecordObjectiveKey(LCOStoryIDs::RestoreBasementPowerObjective);
	}

	const bool bForceMainTrack = bBasementObjectiveActive && TrackedTrack != ELCOObjectiveTrack::Main;
	if (bForceMainTrack)
	{
		if (!TrackBeforeTrackingLock.IsSet()) TrackBeforeTrackingLock = TrackedTrack;
		TrackedTrack = ELCOObjectiveTrack::Main;
		bReturnToMainAfterCompletion = false;
		RemoveGuideWidget();
	}

	TMap<ELCOObjectiveTrack, TWeakObjectPtr<ALCOWaypointMarker>> SelectedMarkers;
	TSet<ELCOObjectiveTrack> DefinitionTracks;
	// Tier ITEM conditions also need a retry when possession finishes after map entry.
	bWaitingForPawn = PC && !PC->GetPawn()
		&& (IsTrackStarted(ELCOObjectiveTrack::Main) || IsTrackStarted(ELCOObjectiveTrack::Past));

	// Resolve each track independently. Completing an untracked objective has no HUD animation.
	for (ELCOObjectiveTrack Track : GetObjectiveTracks())
	{
		if (Track == ELCOObjectiveTrack::Main && bBasementObjectiveActive) continue;
		if (Track == ELCOObjectiveTrack::Past && !IsTrackStarted(Track)) continue;
		// A definition always owns its track; map markers only select a location.
		const bool bTierOwned = (Track == ELCOObjectiveTrack::Main || Track == ELCOObjectiveTrack::Past) && IsTrackStarted(Track);
		const bool bHasDefinitions = bTierOwned || HasObjectiveDefinitions(Track);
		FName SelectedKey = bHasDefinitions ? CurrentObjectiveKeys.FindRef(Track) : NAME_None;

		if (bHasDefinitions) DefinitionTracks.Add(Track);
		bool bHasMapMarkers = false;
		for (const TWeakObjectPtr<ALCOWaypointMarker>& Ptr : WorldMarkers)
		{
			ALCOWaypointMarker* Marker = Ptr.Get();
			if (!Marker || (!bTierOwned && Marker->Track != Track)) continue;
			bHasMapMarkers = true;
			const FName Key = GetMarkerObjectiveKey(Marker);
			KnownObjectiveTracks.Add(Key, Marker->Track);
			if (Key.IsNone()) continue;
			if (bTierOwned)
			{
				// Reuse the main hall phone marker for the second company report.
				const bool bReportPhone = SelectedKey == LCOStoryIDs::ReportAfterTrailObjective && Key == FName(TEXT("OBJECTIVE_C1_REPORT_COMPANY"));
				if ((Key == SelectedKey || bReportPhone) && !SelectedMarkers.Contains(Track)) SelectedMarkers.Add(Track, Marker);
				continue;
			}
			if (IsGuideObjectiveCompleted(Key) || !IsShowConditionMet(Marker)) continue;
			// Definitions own progression; matching map markers only supply a location.
			if (bHasDefinitions)
			{
				if (Key != SelectedKey) continue;
				bool bNeedsPawn = false;
				if (Marker->GetCompleteCondition() != ELCOWaypointCompleteCondition::None
					&& IsCompleteConditionMet(Marker, bNeedsPawn))
				{
					UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Ignored marker completion for definition objective (location only): %s"), *Key.ToString());
					continue;
				}
				if (bNeedsPawn) { bWaitingForPawn = true; break; }
				const ALCOWaypointMarker* Selected = SelectedMarkers.FindRef(Track).Get();
				if (!Selected || Marker->GetOrder() < Selected->GetOrder()) SelectedMarkers.Add(Track, Marker);
				continue;
			}
			bool bNeedsPawn = false;
			if (IsCompleteConditionMet(Marker, bNeedsPawn))
			{
				RecordObjectiveKey(Key);
				// The accident-site marker can transfer Main to the tier table immediately.
				if (Track == ELCOObjectiveTrack::Main && IsTrackStarted(Track)) { bRefreshPending = true; break; }
				continue;
			}
			if (bNeedsPawn) { bWaitingForPawn = true; break; }
			SelectedKey = Key;
			SelectedMarkers.Add(Track, Marker);
			break;
		}
		if (!SelectedKey.IsNone()) CurrentObjectiveKeys.Add(Track, SelectedKey);
		else if (bHasDefinitions || bHasMapMarkers || IsGuideObjectiveCompleted(CurrentObjectiveKeys.FindRef(Track))) CurrentObjectiveKeys.Remove(Track);
	}

	if (!bBasementObjectiveActive && !bTierStateChanged && IsTrackStarted(ELCOObjectiveTrack::Main) && !DefinitionTracks.Contains(ELCOObjectiveTrack::Main)) bRefreshPending = true;
	SyncNotebookObjectives();
	if (bNotifyPastStarted)
	{
		if (ULCONotificationSubsystem* Notifications = LocalPlayer->GetSubsystem<ULCONotificationSubsystem>())
		{
			FName Key = CurrentObjectiveKeys.FindRef(ELCOObjectiveTrack::Past);
			Notifications->ShowNotification(Key.IsNone() ? FName(TEXT("NOTEBOOK_OBJECTIVE_CAT_PAST")) : Key);
		}
	}
	if (bForceMainTrack) OnTrackedTrackChanged.Broadcast(TrackedTrack);
	if (bTierStateChanged || bDefinitionStateChanged || PreviousCompletedCount != CompletedGuideObjectives.Num())
	{
		if (ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr) Notebook->OnNotebookChanged.Broadcast();
	}
	if (!bBasementObjectiveActive && TrackBeforeTrackingLock.IsSet())
	{
		const ELCOObjectiveTrack TrackToRestore = TrackBeforeTrackingLock.GetValue();
		TrackBeforeTrackingLock.Reset();
		const FName ObjectiveToRestore = CurrentObjectiveKeys.FindRef(TrackToRestore);
		if (!ObjectiveToRestore.IsNone() && !IsGuideObjectiveCompleted(ObjectiveToRestore))
		{
			TrackedTrack = TrackToRestore;
			bReturnToMainAfterCompletion = false;
			RemoveGuideWidget();
			UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Restored tracked track after lock: %s"),
				*StaticEnum<ELCOObjectiveTrack>()->GetNameStringByValue(static_cast<int64>(TrackedTrack)));
			OnTrackedTrackChanged.Broadcast(TrackedTrack);
		}
	}
	const FName CurrentKey = CurrentObjectiveKeys.FindRef(TrackedTrack);
	const bool bTrackedTrackHasCompletedObjective = CompletedGuideObjectives.ContainsByPredicate([this](FName Key)
	{
		return ResolveObjectiveTrack(Key) == TrackedTrack;
	});
	if (GuideWidget && !bActiveCompleted && IsGuideObjectiveCompleted(DisplayedObjectiveKey))
	{
		bActiveCompleted = true;
		GuideWidget->CompleteObjective();
	}
	if (TrackedTrack != ELCOObjectiveTrack::Main && CurrentKey.IsNone() &&
		(bTrackedTrackHasCompletedObjective || IsGuideObjectiveCompleted(PreviousTrackedKey)))
	{
		if (bActiveCompleted) bReturnToMainAfterCompletion = true;
		else
		{
			TrackedTrack = ELCOObjectiveTrack::Main;
			RemoveGuideWidget();
			OnTrackedTrackChanged.Broadcast(TrackedTrack);
		}
	}
	if (bActiveCompleted) return;
	const FName KeyToShow = bBasementObjectiveActive ? LCOStoryIDs::RestoreBasementPowerObjective
		: CurrentObjectiveKeys.FindRef(TrackedTrack);
	ALCOWaypointMarker* MarkerToShow = SelectedMarkers.FindRef(TrackedTrack).Get();
	if (GuideWidget && DisplayedObjectiveKey == KeyToShow && ActiveMarker.Get() != MarkerToShow
		&& DefinitionTracks.Contains(TrackedTrack))
	{
		ActiveMarker = MarkerToShow;
		GuideWidget->SetMarkerTarget(MarkerToShow);
	}
	if (GuideWidget && (DisplayedObjectiveKey != KeyToShow || ActiveMarker.Get() != MarkerToShow)) RemoveGuideWidget();
	if (!GuideWidget && !KeyToShow.IsNone()) ShowMarker(MarkerToShow, KeyToShow);
}

void ULCOObjectiveGuideSubsystem::ShowMarker(ALCOWaypointMarker* Marker, FName ObjectiveKey, bool bSyncNotebook)
{
	UWorld* World = ActiveWorld.Get();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PlayerController = (World && LocalPlayer) ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (!PlayerController || GuideWidget || (ObjectiveKey.IsNone() && !Marker))
	{
		return;
	}

	TSubclassOf<ULCOObjectiveGuideWidget> WidgetClass = GuideWidgetClass.LoadSynchronous();
	if (!WidgetClass)
	{
		// WBP가 지정되지 않았으면 C++ 기본 구성으로라도 표시
		WidgetClass = ULCOObjectiveGuideWidget::StaticClass();
		UE_LOG(LogTemp, Warning, TEXT("[LCOObjectiveGuide] GuideWidgetClass is not set in DefaultGame.ini - using native class"));
	}

	GuideWidget = CreateWidget<ULCOObjectiveGuideWidget>(PlayerController, WidgetClass);
	if (!GuideWidget)
	{
		return;
	}

	ActiveMarker = Marker;
	DisplayedObjectiveKey = ObjectiveKey.IsNone() ? GetMarkerObjectiveKey(Marker) : ObjectiveKey;
	bActiveCompleted = false;

	GuideWidget->AddToViewport(ViewportZOrder);
	GuideWidget->SetSuppressed(IsGuideSuppressed());
	GuideWidget->StartGuide(Marker, /*bFirstInMap*/ !bShownGuideInActiveWorld, DisplayedObjectiveKey);
	bShownGuideInActiveWorld = true;

	// 화면에 표시되는 목표를 수첩 목표 탭에도 추가
	if (bSyncNotebook) SyncNotebookObjectives(Marker);

	UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Guide shown: %s (Order %d, %s)"),
		*DisplayedObjectiveKey.ToString(), Marker ? Marker->GetOrder() : -1, *World->GetMapName());
}

void ULCOObjectiveGuideSubsystem::RemoveGuideWidget()
{
	if (GuideWidget)
	{
		GuideWidget->RemoveFromParent();
		GuideWidget = nullptr;
	}
	ActiveMarker.Reset();
	DisplayedObjectiveKey = NAME_None;
	bActiveCompleted = false;
}

void ULCOObjectiveGuideSubsystem::CleanupGuide()
{
	UnbindInventory();
	RemoveGuideWidget();

	ActiveWorld.Reset();
	WorldMarkers.Reset();
	bRefreshPending = false;
	bReturnToMainAfterCompletion = false;
	bShownGuideInActiveWorld = false;
	bWaitingForLoading = false;
	bWaitingForPawn = false;
	bCaptionVisible = false;
	NextCaptionCheckTime = 0.0;
}

void ULCOObjectiveGuideSubsystem::HandleStateFlagChanged(FName FlagName, bool bIsSet)
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleLoadingFinished(bool bSuccess)
{
	// 이어하기: 수첩 복원이 끝난 뒤 달성한 목표 중 수첩에 없는 것 보충 (이 기능 이전 세이브 등)
	SyncNotebookObjectives();

	if (ActiveWorld.IsValid())
	{
		RefreshGuide();
		return;
	}

	// PostLoadMap 시점에 플레이어가 없었던 경우 대비
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
		{
			TryStartForWorld(PlayerController->GetWorld());
		}
	}
}

void ULCOObjectiveGuideSubsystem::HandleInventoryChanged()
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleNotebookChanged()
{
	RefreshGuide();
}

void ULCOObjectiveGuideSubsystem::HandleDialogueFinished(FName DialogueID, bool bCompletedNormally)
{
	// 첫 대화 완료 기록은 이 알림 전에 반영됨 (LCODialogueSubsystem::HandleDialogueClosed)
	RefreshGuide();
}

bool ULCOObjectiveGuideSubsystem::IsLoadingScreenActive() const
{
	const UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	const ULCOLoadingSubsystem* Loading = GameInstance ? GameInstance->GetSubsystem<ULCOLoadingSubsystem>() : nullptr;
	return Loading && Loading->IsLoading();
}

bool ULCOObjectiveGuideSubsystem::IsGuideSuppressed()
{
	if (IsLoadingScreenActive())
	{
		return true;
	}

	// 상호작용 문구와 같은 기준 (대화 / 인벤토리 / 캐비닛 / 일시정지 / 마우스 커서 표시 등)
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const ULCOInteractionPromptSubsystem* Prompt = LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>())
		{
			if (Prompt->IsHUDSuppressed())
			{
				return true;
			}
		}
	}

	// 카메라 모드(1번, 뷰파인더)가 켜져 있으면 이정표 전체를 숨김 (카메라 UI 쪽 상태를 읽기만 함)
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const ULCOCameraUISubsystem* CameraUI = LocalPlayer->GetSubsystem<ULCOCameraUISubsystem>())
		{
			const ULCOCameraUIWidget* CameraWidget = CameraUI->GetCameraUIWidget();
			if (CameraWidget && CameraWidget->IsCameraMode())
			{
				return true;
			}
		}
	}

	// 장소 자막 (BlockingWidget에 등록되지 않으므로 직접 확인)
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextCaptionCheckTime)
	{
		NextCaptionCheckTime = Now + CaptionCheckInterval;
		bCaptionVisible = false;

		if (UWorld* World = ActiveWorld.Get())
		{
			TArray<UUserWidget*> Captions;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Captions, ULCOLocationCaptionWidget::StaticClass(), true);
			for (const UUserWidget* Caption : Captions)
			{
				if (Caption && Caption->IsInViewport())
				{
					bCaptionVisible = true;
					break;
				}
			}
		}
	}

	return bCaptionVisible;
}

void ULCOObjectiveGuideSubsystem::Tick(float DeltaTime)
{
	if (bRefreshPending) RefreshGuide();
	if (bWaitingForPawn)
	{
		RefreshGuide();
		return;
	}

	if (!GuideWidget)
	{
		return;
	}

	// 달성 연출까지 끝났으면 제거하고 같은 맵의 다음 마커로
	if (GuideWidget->IsFinished())
	{
		RemoveGuideWidget();
		if (bReturnToMainAfterCompletion) SetTrackedTrack(ELCOObjectiveTrack::Main);
		RefreshGuide();
		return;
	}

	GuideWidget->SetSuppressed(IsGuideSuppressed());

	// 카메라 사진 팝업이 없어져서(수첩 기록 알림으로 대체) 조작키 패널을 가릴 일이 없음
	GuideWidget->SetControlsOccluded(false);
}

void ULCOObjectiveGuideSubsystem::BindInventory(APawn* Pawn)
{
	UnbindInventory();

	UInventoryComponent* Inventory = Pawn ? Pawn->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		return;
	}

	BoundInventory = Inventory;
	Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::HandleInventoryChanged);
}

void ULCOObjectiveGuideSubsystem::UnbindInventory()
{
	if (UInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::HandleInventoryChanged);
	}
	BoundInventory.Reset();
}

void ULCOObjectiveGuideSubsystem::RecordGuideObjectiveCompleted(const ALCOWaypointMarker* Marker)
{
	const FName ObjectiveKey = GetMarkerObjectiveKey(Marker);
	if (Marker && (HasObjectiveDefinitions(Marker->Track) || FindObjectiveDefinition(ObjectiveKey)
		|| ((Marker->Track == ELCOObjectiveTrack::Main || Marker->Track == ELCOObjectiveTrack::Past) && IsTrackStarted(Marker->Track))))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Ignored marker completion for definition objective: %s"), *ObjectiveKey.ToString());
		return;
	}
	if (ObjectiveKey.IsNone() || CompletedGuideObjectives.Contains(ObjectiveKey)) return;
	RecordObjectiveKey(ObjectiveKey);

	// 수첩 목표 탭 (처음 보는 목표면 여기서 추가, 이미 있으면 완료 판정만 바뀜)
	SyncNotebookObjectives();
}

void ULCOObjectiveGuideSubsystem::SyncNotebookObjectives(const ALCOWaypointMarker* ShownMarker)
{
	// Notebook mutations broadcast synchronously; defer recursive guide refreshes.
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	const bool bDefinitionStateChanged = ReconcileDefinitionObjectives();
	UGameInstance* GI = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	ULCONotebookSubsystem* Notebook = GI ? GI->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	if (Notebook)
	{
		for (const FLCOObjectiveDefinition& Def : ObjectiveDefinitions)
		{
			if (!IsDefinitionVisible(Def)) Notebook->RemoveEntry(Def.ObjectiveKey);
		}
	}
	for (const FName& ObjectiveKey : CompletedGuideObjectives)
	{
		AddNotebookObjective(ObjectiveKey, false);
	}

	for (const FLCOActiveObjective& Objective : GetActiveObjectives())
	{
		AddNotebookObjective(Objective.ObjectiveKey, true);
	}
	if (bDefinitionStateChanged && Notebook) Notebook->OnNotebookChanged.Broadcast();
}

void ULCOObjectiveGuideSubsystem::AddNotebookObjective(FName ObjectiveKey, bool bIsNew)
{
	UGameInstance* GameInstance = GetLocalPlayer() ? GetLocalPlayer()->GetGameInstance() : nullptr;
	ULCONotebookSubsystem* Notebook = GameInstance ? GameInstance->GetSubsystem<ULCONotebookSubsystem>() : nullptr;
	if (ObjectiveKey.IsNone() || !Notebook)
	{
		return;
	}

	const FLCOObjectiveDefinition* Definition = FindObjectiveDefinition(ObjectiveKey);
	if (Definition && !IsDefinitionVisible(*Definition)) return;

	FLCONotebookEntry Entry;
	if (Notebook->FindEntry(ObjectiveKey, Entry))
	{
		const ELCOObjectiveTrack Track = ResolveObjectiveTrack(ObjectiveKey);
		if (Entry.ObjectiveTrack != Track) { Entry.ObjectiveTrack = Track; Notebook->UpdateEntry(Entry); }
		return;
	}
	Entry.ObjectiveTrack = ResolveObjectiveTrack(ObjectiveKey);
	Entry.EntryID = ObjectiveKey;
	Entry.Category = ELCONotebookCategory::Objective;
	Entry.bIsNew = bIsNew;
	Entry.Title = FText::FromName(ObjectiveKey);
	Entry.Description = FText::GetEmpty();

	// 제목 / 설명은 Notebook.csv의 <키>_TITLE / <키>_DESC를 수첩이 언어별로 찾음. 아래는 CSV에 없을 때의 대체 문구
	if (const ULCOLocalizationSubsystem* Localization = GameInstance->GetSubsystem<ULCOLocalizationSubsystem>())
	{
		const FText UIText = Localization->GetUIText(ObjectiveKey);
		Entry.Title = UIText.ToString() == ObjectiveKey.ToString() ? FText::FromName(ObjectiveKey) : UIText;
	}

	Notebook->AddEntry(Entry);
}

void ULCOObjectiveGuideSubsystem::RestoreCompletedGuideObjectives(const TArray<FName>& InCompleted)
{
	bPastTrackStarted = IsTrackStarted(ELCOObjectiveTrack::Past);
	CompletedGuideObjectives.Reset();
	for (const FName& ObjectiveKey : InCompleted)
	{
		if (!ObjectiveKey.IsNone())
		{
			CompletedGuideObjectives.AddUnique(ObjectiveKey);
		}
	}
	// Old Main markers shared keys with tier rows but used different completion conditions.
	// Validate only on restore, retaining the order of every compatible historical record.
	for (const FLCOObjectiveTierRow& Row : ObjectiveTiers)
		if (Row.Tier != 0 && IsTrackStarted(Row.Track) && !IsTierRowComplete(Row))
			CompletedGuideObjectives.Remove(Row.ObjectiveKey);
	ReconcileTierObjectives();
	SyncNotebookObjectives();
	RestartCurrentWorld();
}

void ULCOObjectiveGuideSubsystem::ResetCompletedGuideObjectives()
{
	TrackBeforeTrackingLock.Reset();
	bPastTrackStarted = false;
	CurrentObjectiveKeys.Reset();
	KnownObjectiveTracks.Reset();
	TrackedTrack = ELCOObjectiveTrack::Main;
	bReturnToMainAfterCompletion = false;
	OnTrackedTrackChanged.Broadcast(TrackedTrack);
	CompletedGuideObjectives.Reset();
	RestartCurrentWorld();
}

void ULCOObjectiveGuideSubsystem::RestartCurrentWorld()
{
	// 기록이 바뀌기 전(새 게임 / 이어하기 적용 전, 이전 플레이의 기록)으로 판정한 결과를 버리고 처음부터 다시 판정
	UWorld* World = ActiveWorld.Get();
	if (!World)
	{
		return;
	}

	CleanupGuide();
	TryStartForWorld(World);
}

void ULCOObjectiveGuideSubsystem::NotifyLeavingMapByTransition()
{
	for (ELCOObjectiveTrack Track : GetObjectiveTracks())
	{
		const FName Key = CurrentObjectiveKeys.FindRef(Track);
		if (HasObjectiveDefinitions(Track) || ((Track == ELCOObjectiveTrack::Main || Track == ELCOObjectiveTrack::Past) && IsTrackStarted(Track)))
		{
			if (!Key.IsNone()) UE_LOG(LogTemp, Log, TEXT("[LCOObjectiveGuide] Ignored map-leave completion for definition objective: %s"), *Key.ToString());
			continue;
		}
		for (const auto& Ptr : WorldMarkers)
		{
			const ALCOWaypointMarker* Marker = Ptr.Get();
			if (Marker && Marker->Track == Track && GetMarkerObjectiveKey(Marker) == Key && Marker->ShouldCompleteOnLeaveMap())
			{ RecordGuideObjectiveCompleted(Marker); break; }
		}
	}
}

TStatId ULCOObjectiveGuideSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULCOObjectiveGuideSubsystem, STATGROUP_Tickables);
}

bool ULCOObjectiveGuideSubsystem::IsTickable() const
{
	return (GuideWidget != nullptr || bWaitingForPawn || bRefreshPending) && !IsTemplate();
}

void ULCOObjectiveGuideSubsystem::HandleLanguageChanged(FName NewLanguage)
{
	if (GuideWidget)
	{
		GuideWidget->RefreshTexts();
	}
}

void ULCOObjectiveGuideSubsystem::HandleKeyMappingChanged(FName MappingName, FName SwappedMappingName)
{
	RefreshControlHints();
}

void ULCOObjectiveGuideSubsystem::RefreshControlHints()
{
	if (GuideWidget)
	{
		GuideWidget->RefreshTexts();
	}
}

#if !UE_BUILD_SHIPPING
namespace
{
	ULCOObjectiveGuideSubsystem* GetObjectiveGuideForConsole(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		return LP ? LP->GetSubsystem<ULCOObjectiveGuideSubsystem>() : nullptr;
	}
	FAutoConsoleCommandWithWorldAndArgs GObjectiveTrackCommand(
		TEXT("LCO.Objective.Track"), TEXT("LCO.Objective.Track <Main|Past|Photo|Bartender>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULCOObjectiveGuideSubsystem* Guide = GetObjectiveGuideForConsole(World);
			if (!Guide || Args.Num() != 1) return;
			for (ELCOObjectiveTrack Track : {ELCOObjectiveTrack::Main, ELCOObjectiveTrack::Past, ELCOObjectiveTrack::Photo, ELCOObjectiveTrack::Bartender})
				if (Args[0].Equals(StaticEnum<ELCOObjectiveTrack>()->GetNameStringByValue(static_cast<int64>(Track)), ESearchCase::IgnoreCase))
				{ Guide->SetTrackedTrack(Track); return; }
			UE_LOG(LogTemp, Warning, TEXT("Usage: LCO.Objective.Track <Main|Past|Photo|Bartender>"));
		}));
	FAutoConsoleCommandWithWorld GObjectiveDumpCommand(
		TEXT("lco.Objective.Dump"), TEXT("Dump objective tier conditions and track state"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (const ULCOObjectiveGuideSubsystem* Guide = GetObjectiveGuideForConsole(World)) Guide->DumpObjectives();
		}));
	FAutoConsoleCommandWithWorld GObjectiveListCommand(
		TEXT("LCO.Objective.List"), TEXT("Log current objectives for every track"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const ULCOObjectiveGuideSubsystem* Guide = GetObjectiveGuideForConsole(World);
			if (!Guide) return;
			for (ELCOObjectiveTrack Track : {ELCOObjectiveTrack::Main, ELCOObjectiveTrack::Past, ELCOObjectiveTrack::Photo, ELCOObjectiveTrack::Bartender})
			{
				UE_LOG(LogTemp, Log, TEXT("[LCO.Objective] %s: %s%s"),
					*StaticEnum<ELCOObjectiveTrack>()->GetNameStringByValue(static_cast<int64>(Track)),
					*Guide->GetCurrentObjectiveKeys().FindRef(Track).ToString(), Guide->GetTrackedTrack() == Track ? TEXT(" [tracked]") : TEXT(""));
			}
		}));
}
#endif
