#include "UI/LCODialogueLogSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UI/LCODialogueWidget.h"

namespace
{
	// ULCODialogueWidget과 같은 화자 ID
	const FName LogSystemSpeakerID(TEXT("System"));
	const FName LogNarratorSpeakerID(TEXT("Narrator"));
}

ULCODialogueLogSubsystem* ULCODialogueLogSubsystem::Get(const UObject* WorldContextObject)
{
	const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	return GameInstance ? GameInstance->GetSubsystem<ULCODialogueLogSubsystem>() : nullptr;
}

void ULCODialogueLogSubsystem::AddDialogueLine(FName SpeakerID, FName TextKey)
{
	if (TextKey.IsNone())
	{
		return;
	}

	FLCODialogueLogEntry Entry;
	Entry.Type = ELCODialogueLogEntryType::Line;
	Entry.Source = ELCODialogueLogTextSource::DialogueKey;
	Entry.SpeakerID = SpeakerID;
	Entry.TextKey = TextKey;
	AddEntry(MoveTemp(Entry));
}

void ULCODialogueLogSubsystem::AddChoice(FName ChoiceTextKey)
{
	if (ChoiceTextKey.IsNone())
	{
		return;
	}

	FLCODialogueLogEntry Entry;
	Entry.Type = ELCODialogueLogEntryType::Choice;
	Entry.Source = ELCODialogueLogTextSource::DialogueKey;
	Entry.TextKey = ChoiceTextKey;
	AddEntry(MoveTemp(Entry));
}

void ULCODialogueLogSubsystem::AddMonologue(FName UITextKey, const FText& LiteralText)
{
	FLCODialogueLogEntry Entry;
	Entry.Type = ELCODialogueLogEntryType::Monologue;
	if (!UITextKey.IsNone())
	{
		Entry.Source = ELCODialogueLogTextSource::UIKey;
		Entry.TextKey = UITextKey;
	}
	else
	{
		if (LiteralText.IsEmpty())
		{
			return;
		}
		Entry.Source = ELCODialogueLogTextSource::Literal;
		Entry.LiteralText = LiteralText;
	}
	AddEntry(MoveTemp(Entry));
}

void ULCODialogueLogSubsystem::Clear()
{
	if (Entries.Num() == 0)
	{
		return;
	}

	Entries.Reset();
	UE_LOG(LogTemp, Log, TEXT("[LCODialogueLog] Cleared"));
	OnLogChanged.Broadcast();
}

void ULCODialogueLogSubsystem::AddEntry(FLCODialogueLogEntry&& Entry)
{
	Entries.Add(MoveTemp(Entry));
	if (Entries.Num() > MaxEntries)
	{
		Entries.RemoveAt(0, Entries.Num() - MaxEntries);
	}
	OnLogChanged.Broadcast();
}

FText ULCODialogueLogSubsystem::ResolveEntryText(const FLCODialogueLogEntry& Entry) const
{
	const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	if (Entry.Source == ELCODialogueLogTextSource::Literal)
	{
		return Localization ? Localization->ResolvePlayerNameTokens(Entry.LiteralText) : Entry.LiteralText;
	}

	if (!Localization)
	{
		return FText::FromName(Entry.TextKey);
	}

	if (Entry.Source == ELCODialogueLogTextSource::UIKey)
	{
		return Localization->GetUIText(Entry.TextKey);
	}

	// 대화창과 같은 {퀵슬롯키} 등 치환
	return ULCODialogueWidget::ReplaceDialogueKeyPlaceholders(Localization->GetDialogueText(Entry.TextKey));
}

FText ULCODialogueLogSubsystem::ResolveSpeakerName(const FLCODialogueLogEntry& Entry) const
{
	// 나레이션 / 시스템 / 독백 / 선택지는 이름 없이 문장만
	if (Entry.Type != ELCODialogueLogEntryType::Line
		|| Entry.SpeakerID.IsNone()
		|| Entry.SpeakerID == LogNarratorSpeakerID
		|| Entry.SpeakerID == LogSystemSpeakerID)
	{
		return FText::GetEmpty();
	}

	// ULCODialogueWidget::ResolveSpeakerName과 같은 규칙: "<SpeakerID>_NAME" 키, 없으면 "NPC"
	const FName SpeakerNameKey(*(Entry.SpeakerID.ToString() + TEXT("_NAME")));
	if (const ULCOLocalizationSubsystem* Localization = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr)
	{
		const FText LocalizedName = Localization->GetDialogueText(SpeakerNameKey);
		if (!LocalizedName.IsEmpty() && LocalizedName.ToString() != SpeakerNameKey.ToString())
		{
			return LocalizedName;
		}
	}
	return NSLOCTEXT("LCODialogue", "FallbackSpeakerName", "NPC");
}
