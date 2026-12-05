#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCODialogueLogSubsystem.generated.h"

// 대화 로그 한 줄의 종류
UENUM()
enum class ELCODialogueLogEntryType : uint8
{
	Line,       // 대화창 대사 (NPC / 택시 / 전화 / 휴대폰 보고 / 조사 지점 / 공포 연출 / 나레이션)
	Choice,     // 고른 선택지 ("▶ 문장")
	Monologue   // 독백 (화면 아래 독백 위젯)
};

// 텍스트를 어디서 찾는지 (열 때마다 현재 언어로 다시 변환하기 위해 키로 저장)
UENUM()
enum class ELCODialogueLogTextSource : uint8
{
	DialogueKey,  // ULCOLocalizationSubsystem::GetDialogueText
	UIKey,        // ULCOLocalizationSubsystem::GetUIText
	Literal       // 키 없이 들어온 문장 (기록 당시 문장 그대로)
};

USTRUCT()
struct FLCODialogueLogEntry
{
	GENERATED_BODY()

	UPROPERTY()
	ELCODialogueLogEntryType Type = ELCODialogueLogEntryType::Line;

	UPROPERTY()
	ELCODialogueLogTextSource Source = ELCODialogueLogTextSource::DialogueKey;

	UPROPERTY()
	FName SpeakerID;

	UPROPERTY()
	FName TextKey;

	UPROPERTY()
	FText LiteralText;
};

/**
 * 대화 로그 데이터 (게임 인스턴스 단위)
 * - 세이브에는 저장하지 않음. 맵 / 챕터가 바뀌어도 유지
 * - 새 게임 시작(ALCOGameMode::StartNewGameProgress)과 메인 메뉴 진입(ALCOMainMenuPlayerController::BeginPlay)에서 비움
 * - 최근 MaxEntries줄만 유지, 같은 대화를 다시 봐도 시간순으로 다시 기록
 * - 튜토리얼 / 알림은 기록하지 않음 (대화 위젯의 Line 노드, 선택지, 독백만)
 */
UCLASS()
class LASTCHECKOUT_API ULCODialogueLogSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxEntries = 200;

	static ULCODialogueLogSubsystem* Get(const UObject* WorldContextObject);

	void AddDialogueLine(FName SpeakerID, FName TextKey);
	void AddChoice(FName ChoiceTextKey);
	void AddMonologue(FName UITextKey, const FText& LiteralText);
	void Clear();

	const TArray<FLCODialogueLogEntry>& GetEntries() const { return Entries; }

	// 현재 언어 기준 대사 문장 (대화창과 같은 키 치환 포함)
	FText ResolveEntryText(const FLCODialogueLogEntry& Entry) const;

	// 대화창과 같은 방식의 화자 이름. 나레이션 / 시스템 / 독백 / 선택지는 빈 문자열
	FText ResolveSpeakerName(const FLCODialogueLogEntry& Entry) const;

	// 로그가 바뀔 때 (열려 있는 로그 창 갱신용)
	DECLARE_MULTICAST_DELEGATE(FOnLCODialogueLogChanged);
	FOnLCODialogueLogChanged OnLogChanged;

private:
	void AddEntry(FLCODialogueLogEntry&& Entry);

	TArray<FLCODialogueLogEntry> Entries;
};
