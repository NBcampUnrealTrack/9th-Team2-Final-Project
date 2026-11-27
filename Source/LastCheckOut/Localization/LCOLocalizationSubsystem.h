#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Fonts/CompositeFont.h"
#include "LCOLocalizationSubsystem.generated.h"

class UFont;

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

	UFUNCTION(BlueprintCallable, Category = "LCO|Localization")
	FText GetDialogueText(FName Key) const;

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

	// 한국어 / 영어 외 언어는 프로젝트 글꼴(나눔 계열)에 글자가 없어 깨지므로 엔진 기본 글꼴로 바꿔 씀
	// 글꼴 에셋의 글꼴 구성만 메모리에서 바꾸고, 종료 / 한국어·영어로 돌아오면 원래대로 되돌림
	void ApplyFontForLanguage();
	void RestoreProjectFonts();

	UPROPERTY(Transient)
	TMap<TObjectPtr<UFont>, FCompositeFont> OriginalProjectFonts;

	UPROPERTY()
	FName CurrentLanguage = TEXT("ko");

	TMap<FName, FLCOLocalizedTextRow> UITextRows;
	TMap<FName, FLCOLocalizedTextRow> DialogueTextRows;
	TMap<FName, FLCOLocalizedTextRow> ItemTextRows;
	TMap<FName, FLCOLocalizedTextRow> NotebookTextRows;
	TMap<FName, FLCONotebookTagRow> NotebookTagRows;
};
