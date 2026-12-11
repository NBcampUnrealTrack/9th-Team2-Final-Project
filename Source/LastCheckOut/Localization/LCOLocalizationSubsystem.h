#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Fonts/CompositeFont.h"
#include "LCOLocalizationSubsystem.generated.h"

class UFont;

struct FLCOLanguageOption
{
	const TCHAR* DisplayName;
	const TCHAR* LanguageCode;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOLanguageChanged, FName, NewLanguage);

struct FLCOLocalizedTextRow
{
	TMap<FName, FString> TextByLanguage;
};

// NotebookTags.csv 한 줄 (ID, Tags, DoneWhen)
struct FLCONotebookTagRow
{
	// TAG_ 키 목록 (표시 이름은 Notebook.csv의 같은 키)
	TArray<FName> Tags;

	// 회색 처리 조건 원문 (예: "K15", "ACT:2", "EVENT:DONE_K07", 빈 값)
	FString DoneWhen;
};

UCLASS()
class LASTCHECKOUT_API ULCOLocalizationSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetUIText(FName Key) const;

	// Resolve existing interaction literals (including BP overrides) through INTERACT_* rows.
	// Unrecognized custom text is preserved.
	FText GetInteractionText(const FText& Prompt) const;

	// Also resolves token-bearing literal/fallback text when it is displayed.
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText ResolvePlayerNameTokens(const FText& Text) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Localization")
	TArray<FName> GetUITextKeysWithPrefix(const FString& Prefix) const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetDialogueText(FName Key) const;

	// DialogueLog.csv (대화 로그 창 / 로그 버튼 문구)
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetDialogueLogText(FName Key) const;

	// 대화 CSV의 모든 화자 이름("<SpeakerID>_NAME" 키)을 현재 언어로 (대화 로그 이름 칸 너비 계산용)
	void GetAllSpeakerNames(TArray<FText>& OutNames) const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetItemText(FName ItemID) const;

	// Notebook.csv text (empty if the key is missing)
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetNotebookText(FName Key) const;

	// Notebook entry title / description: Notebook.csv "<EntryID>_TITLE" / "<EntryID>_DESC", Fallback (DataTable text) if missing
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetNotebookEntryTitle(FName EntryID, const FText& Fallback) const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetNotebookEntryDescription(FName EntryID, const FText& Fallback) const;

	// NotebookTags.csv: 항목의 태그 키 목록 (CSV에 없는 ID면 빈 배열)
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization|Notebook")
	TArray<FName> GetNotebookEntryTags(FName EntryID) const;

	// NotebookTags.csv: 항목의 DoneWhen 원문 (CSV에 없거나 비어 있으면 빈 문자열)
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization|Notebook")
	FString GetNotebookEntryDoneWhen(FName EntryID) const;

	// 태그 표시 이름 (Notebook.csv에서 TAG_ 키를 현재 언어로 조회, 없으면 빈 텍스트)
	UFUNCTION(BlueprintCallable, Category = "LCO|Localization|Notebook")
	FText GetNotebookTagText(FName TagKey) const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	void SetLanguage(FName LanguageCode);

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FName GetLanguage() const { return CurrentLanguage; }

	static TConstArrayView<FLCOLanguageOption> GetLanguageOptions();
	bool HasSavedLanguage() const { return bHasSavedLanguage; }

	UPROPERTY(BlueprintAssignable, Category = "LCO|Localization")
	FOnLCOLanguageChanged OnLanguageChanged;

private:
	static const FName KoreanLanguage;
	static const FName EnglishLanguage;
	static const FName JapaneseLanguage;
	static const FName SimplifiedChineseLanguage;
	static const FName TraditionalChineseLanguage;
	static const FName SpanishLanguage;
	static const FName FrenchLanguage;
	static const FName GermanLanguage;
	static const FName BrazilianPortugueseLanguage;
	static const FName FinnishLanguage;

	void LoadLocalizationFiles();
	void LoadDialogueCsvFiles();
	void LoadNotebookTagsCsv(const FString& RelativePath);
	void LoadCsvFile(const FString& RelativePath, TMap<FName, FLCOLocalizedTextRow>& OutRows);
	void LoadCsvFileByFullPath(const FString& FullPath, TMap<FName, FLCOLocalizedTextRow>& OutRows, TMap<FName, FString>* LoadedKeySources = nullptr);
	FText GetLocalizedText(const TMap<FName, FLCOLocalizedTextRow>& Rows, FName Key) const;
	FText GetLocalizedText(const TMap<FName, FLCOLocalizedTextRow>& Rows, FName Key, bool bFallbackToKey) const;
	bool IsSupportedLanguage(FName LanguageCode) const;
	bool LoadUtf8FileToString(const FString& FullPath, FString& OutContent) const;

	// 언어별 글꼴 (글꼴 에셋의 글꼴 구성만 메모리에서 바꾸고, 종료하면 원래대로 되돌림)
	// - 한국어: 나눔 계열 그대로 (악센트 라틴 문자만 Noto Serif)
	// - 라틴 문자 언어(en, es, fr, de, pt-BR, fi): 명조 계열의 라틴 문자를 Noto Serif로 (한글은 나눔명조)
	// - 일본어 / 중국어: 엔진 기본 글꼴
	// - 나눔펜(손글씨)은 아직 라틴 대응 글꼴이 없어 예전 방식 (한국어·영어 나눔펜, 나머지 엔진 글꼴)
	void ApplyFontForLanguage();
	void RestoreProjectFonts();

	UPROPERTY(Transient)
	TMap<TObjectPtr<UFont>, FCompositeFont> OriginalProjectFonts;

	UPROPERTY()
	FName CurrentLanguage = TEXT("ko");

	bool bHasSavedLanguage = false;

	TMap<FName, FLCOLocalizedTextRow> UITextRows;
	TMap<FName, FLCOLocalizedTextRow> DialogueTextRows;
	TMap<FName, FLCOLocalizedTextRow> DialogueLogTextRows;
	TMap<FName, FLCOLocalizedTextRow> ItemTextRows;
	TMap<FName, FLCOLocalizedTextRow> NotebookTextRows;
	TMap<FName, FLCONotebookTagRow> NotebookTagRows;
};
