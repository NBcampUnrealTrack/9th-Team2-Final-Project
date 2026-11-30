#include "Localization/LCOLocalizationSubsystem.h"

#include "Containers/StringConv.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Engine/Font.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

const FName ULCOLocalizationSubsystem::KoreanLanguage = TEXT("ko");
const FName ULCOLocalizationSubsystem::EnglishLanguage = TEXT("en");
const FName ULCOLocalizationSubsystem::JapaneseLanguage = TEXT("ja");
const FName ULCOLocalizationSubsystem::SimplifiedChineseLanguage = TEXT("zh-CN");
const FName ULCOLocalizationSubsystem::TraditionalChineseLanguage = TEXT("zh-TW");
const FName ULCOLocalizationSubsystem::SpanishLanguage = TEXT("es");
const FName ULCOLocalizationSubsystem::FrenchLanguage = TEXT("fr");
const FName ULCOLocalizationSubsystem::GermanLanguage = TEXT("de");
const FName ULCOLocalizationSubsystem::BrazilianPortugueseLanguage = TEXT("pt-BR");
const FName ULCOLocalizationSubsystem::FinnishLanguage = TEXT("fi");

void ULCOLocalizationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentLanguage = KoreanLanguage;
	LoadLocalizationFiles();

	// 한국어로 시작해도 설정 화면의 언어 이름(日本語, Español 등)이 깨지지 않게 대체 글꼴을 붙여 둠
	ApplyFontForLanguage();
}

void ULCOLocalizationSubsystem::Deinitialize()
{
	// 에디터에서 글꼴 에셋이 바뀐 채로 남지 않게 원래 구성으로 되돌림
	RestoreProjectFonts();
	Super::Deinitialize();
}

namespace
{
	// 나눔 계열 프로젝트 글꼴 (한국어 / 영어 전용). Scale = 엔진 기본 글꼴로 바꿀 때 크기 보정 (나눔펜은 글자가 작아 많이 줄임)
	struct FLCOProjectFontInfo
	{
		const TCHAR* Path;
		float Scale;
		bool bBold;
	};
	const FLCOProjectFontInfo LCOProjectFonts[] =
	{
		{ TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"),         0.9f,  false },
		{ TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"), 0.9f,  true },
		{ TEXT("/Game/UI/Common/Fonts/NanumPen_Font.NanumPen_Font"),                   0.75f, false },
	};

	void FlushFontsAndRedraw()
	{
		if (FSlateApplication::IsInitialized())
		{
			if (FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer())
			{
				Renderer->FlushFontCache(TEXT("LCO language font swap"));
			}
			FSlateApplication::Get().InvalidateAllWidgets(false);
		}
	}

	// 엔진 Roboto 글꼴 묶음 (굵게 쓰는 글꼴이면 Bold를 맨 앞에: 이름이 안 맞을 때 첫 글꼴이 쓰임)
	FTypeface MakeEngineTypeface(const FCompositeFont& EngineComposite, bool bBold)
	{
		FTypeface Typeface = EngineComposite.DefaultTypeface;
		const FName Wanted = bBold ? FName(TEXT("Bold")) : FName(TEXT("Regular"));
		const int32 Index = Typeface.Fonts.IndexOfByPredicate([Wanted](const FTypefaceEntry& Entry) { return Entry.Name == Wanted; });
		if (Index > 0)
		{
			const FTypefaceEntry Entry = Typeface.Fonts[Index];
			Typeface.Fonts.RemoveAt(Index);
			Typeface.Fonts.Insert(Entry, 0);
		}
		return Typeface;
	}
}

void ULCOLocalizationSubsystem::ApplyFontForLanguage()
{
	const UFont* EngineFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	if (!EngineFont)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Engine default font not found; keeping project fonts"));
		return;
	}
	const FCompositeFont& EngineComposite = EngineFont->GetInternalCompositeFont();
	const bool bUseProjectFonts = (CurrentLanguage == KoreanLanguage || CurrentLanguage == EnglishLanguage);

	for (const FLCOProjectFontInfo& Info : LCOProjectFonts)
	{
		UFont* Font = LoadObject<UFont>(nullptr, Info.Path);
		if (!Font)
		{
			continue;
		}
		if (!OriginalProjectFonts.Contains(Font))
		{
			OriginalProjectFonts.Add(Font, Font->GetInternalCompositeFont());
		}
		const FCompositeFont& Original = OriginalProjectFonts[Font];
		const FTypeface EngineTypeface = MakeEngineTypeface(EngineComposite, Info.bBold);

		FCompositeFont Composite;
		if (bUseProjectFonts)
		{
			// 한국어 / 영어: 나눔 글꼴 그대로. 나눔에 없는 글자(설정의 언어 이름 등)만 엔진 글꼴로
			// - 악센트 라틴 문자(é, ñ, ü ...) → Roboto
			// - 그 밖(일본어 / 중국어 등) → 엔진 대체 글꼴
			Composite = Original;
			FCompositeSubFont LatinSubFont;
			LatinSubFont.Typeface = EngineTypeface;
			LatinSubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x00C0, 0x024F));
			LatinSubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x1E00, 0x1EFF));
			LatinSubFont.ScalingFactor = Info.Scale;
			Composite.SubTypefaces.Add(LatinSubFont);
			Composite.FallbackTypeface.Typeface = EngineComposite.FallbackTypeface.Typeface;
			Composite.FallbackTypeface.ScalingFactor = Info.Scale;
		}
		else
		{
			// 그 밖의 언어: 전부 엔진 글꼴 (크기는 나눔 글꼴과 비슷하게 줄임)
			// 모든 글자를 Roboto 서브 글꼴로 보내고, Roboto에 없는 글자(한자 / 가나 등)는 대체 글꼴로
			Composite = EngineComposite;
			Composite.DefaultTypeface = EngineTypeface;
			FCompositeSubFont AllSubFont;
			AllSubFont.Typeface = EngineTypeface;
			AllSubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x0000, 0x10FFFF));
			AllSubFont.ScalingFactor = Info.Scale;
			Composite.SubTypefaces.Reset();
			Composite.SubTypefaces.Add(AllSubFont);
			Composite.FallbackTypeface.ScalingFactor = Info.Scale;
		}
		Font->GetMutableInternalCompositeFont() = Composite;
	}
	FlushFontsAndRedraw();
}

void ULCOLocalizationSubsystem::RestoreProjectFonts()
{
	if (OriginalProjectFonts.IsEmpty())
	{
		return;
	}

	for (const TPair<TObjectPtr<UFont>, FCompositeFont>& Pair : OriginalProjectFonts)
	{
		if (UFont* Font = Pair.Key.Get())
		{
			Font->GetMutableInternalCompositeFont() = Pair.Value;
		}
	}
	OriginalProjectFonts.Empty();
	FlushFontsAndRedraw();
}

FText ULCOLocalizationSubsystem::GetUIText(FName Key) const
{
	return GetLocalizedText(UITextRows, Key);
}

FText ULCOLocalizationSubsystem::GetDialogueText(FName Key) const
{
	return GetLocalizedText(DialogueTextRows, Key);
}

FText ULCOLocalizationSubsystem::GetItemText(FName ItemID) const
{
	return GetLocalizedText(ItemTextRows, ItemID, false);
}

FText ULCOLocalizationSubsystem::GetNotebookText(FName Key) const
{
	return GetLocalizedText(NotebookTextRows, Key, false);
}

FText ULCOLocalizationSubsystem::GetNotebookEntryTitle(FName EntryID, const FText& Fallback) const
{
	if (EntryID.IsNone())
	{
		return Fallback;
	}

	const FText Text = GetNotebookText(FName(*(EntryID.ToString() + TEXT("_TITLE"))));
	return Text.IsEmpty() ? Fallback : Text;
}

FText ULCOLocalizationSubsystem::GetNotebookEntryDescription(FName EntryID, const FText& Fallback) const
{
	if (EntryID.IsNone())
	{
		return Fallback;
	}

	const FText Text = GetNotebookText(FName(*(EntryID.ToString() + TEXT("_DESC"))));
	return Text.IsEmpty() ? Fallback : Text;
}

void ULCOLocalizationSubsystem::SetLanguage(FName LanguageCode)
{
	if (!IsSupportedLanguage(LanguageCode))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Unsupported language: %s"), *LanguageCode.ToString());
		return;
	}

	if (CurrentLanguage == LanguageCode)
	{
		return;
	}

	CurrentLanguage = LanguageCode;
	ApplyFontForLanguage();
	OnLanguageChanged.Broadcast(CurrentLanguage);
}

void ULCOLocalizationSubsystem::LoadLocalizationFiles()
{
	UITextRows.Empty();
	DialogueTextRows.Empty();
	ItemTextRows.Empty();

	LoadCsvFile(TEXT("Localization/UI.csv"), UITextRows);
	LoadDialogueCsvFiles();
	LoadCsvFile(TEXT("Localization/Items.csv"), ItemTextRows);
	LoadCsvFile(TEXT("Localization/Notebook.csv"), NotebookTextRows);
	LoadNotebookTagsCsv(TEXT("Localization/NotebookTags.csv"));
}

void ULCOLocalizationSubsystem::LoadNotebookTagsCsv(const FString& RelativePath)
{
	NotebookTagRows.Empty();

	const FString FullPath = FPaths::Combine(FPaths::ProjectDir(), RelativePath);
	FString CsvContent;
	if (!LoadUtf8FileToString(FullPath, CsvContent))   // BOM이 있으면 제거됨
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Failed to load CSV: %s"), *FullPath);
		return;
	}

	FCsvParser CsvParser(CsvContent);
	const FCsvParser::FRows& Rows = CsvParser.GetRows();
	if (Rows.Num() <= 1)
	{
		return;
	}

	TMap<FString, int32> ColumnIndices;
	for (int32 ColumnIndex = 0; ColumnIndex < Rows[0].Num(); ++ColumnIndex)
	{
		ColumnIndices.Add(FString(Rows[0][ColumnIndex]).TrimStartAndEnd(), ColumnIndex);
	}

	const int32* IDColumn = ColumnIndices.Find(TEXT("ID"));
	const int32* TagsColumn = ColumnIndices.Find(TEXT("Tags"));
	const int32* DoneWhenColumn = ColumnIndices.Find(TEXT("DoneWhen"));
	if (!IDColumn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] CSV has no ID column: %s"), *FullPath);
		return;
	}

	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<const TCHAR*>& CsvRow = Rows[RowIndex];
		if (!CsvRow.IsValidIndex(*IDColumn))
		{
			continue;
		}

		const FString IDString = FString(CsvRow[*IDColumn]).TrimStartAndEnd();
		if (IDString.IsEmpty())
		{
			continue;
		}

		FLCONotebookTagRow TagRow;

		if (TagsColumn && CsvRow.IsValidIndex(*TagsColumn))
		{
			TArray<FString> TagStrings;
			FString(CsvRow[*TagsColumn]).ParseIntoArray(TagStrings, TEXT(";"), true);
			for (const FString& TagString : TagStrings)
			{
				const FString TrimmedTag = TagString.TrimStartAndEnd();
				if (!TrimmedTag.IsEmpty())
				{
					TagRow.Tags.AddUnique(FName(*TrimmedTag));
				}
			}
		}

		if (DoneWhenColumn && CsvRow.IsValidIndex(*DoneWhenColumn))
		{
			TagRow.DoneWhen = FString(CsvRow[*DoneWhenColumn]).TrimStartAndEnd();
		}

		NotebookTagRows.Add(FName(*IDString), MoveTemp(TagRow));
	}
}

TArray<FName> ULCOLocalizationSubsystem::GetNotebookEntryTags(FName EntryID) const
{
	const FLCONotebookTagRow* Row = NotebookTagRows.Find(EntryID);
	return Row ? Row->Tags : TArray<FName>();
}

FString ULCOLocalizationSubsystem::GetNotebookEntryDoneWhen(FName EntryID) const
{
	const FLCONotebookTagRow* Row = NotebookTagRows.Find(EntryID);
	return Row ? Row->DoneWhen : FString();
}

FText ULCOLocalizationSubsystem::GetNotebookTagText(FName TagKey) const
{
	return GetNotebookText(TagKey);
}

void ULCOLocalizationSubsystem::LoadDialogueCsvFiles()
{
	TMap<FName, FString> LoadedKeySources;

	const FString LocalizationDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Localization"));
	const FString LegacyDialogueCsvPath = FPaths::Combine(LocalizationDir, TEXT("Dialogue.csv"));
	if (IFileManager::Get().FileExists(*LegacyDialogueCsvPath))
	{
		LoadCsvFileByFullPath(LegacyDialogueCsvPath, DialogueTextRows, &LoadedKeySources);
	}

	TArray<FString> DialogueCsvFiles;
	IFileManager::Get().FindFiles(DialogueCsvFiles, *FPaths::Combine(LocalizationDir, TEXT("Dialogue_*.csv")), true, false);
	DialogueCsvFiles.Sort();

	for (const FString& DialogueCsvFile : DialogueCsvFiles)
	{
		const FString DialogueCsvPath = FPaths::IsRelative(DialogueCsvFile)
			? FPaths::Combine(LocalizationDir, DialogueCsvFile)
			: DialogueCsvFile;
		LoadCsvFileByFullPath(DialogueCsvPath, DialogueTextRows, &LoadedKeySources);
	}
}

void ULCOLocalizationSubsystem::LoadCsvFile(const FString& RelativePath, TMap<FName, FLCOLocalizedTextRow>& OutRows)
{
	const FString FullPath = FPaths::Combine(FPaths::ProjectDir(), RelativePath);
	LoadCsvFileByFullPath(FullPath, OutRows);
}

void ULCOLocalizationSubsystem::LoadCsvFileByFullPath(const FString& FullPath, TMap<FName, FLCOLocalizedTextRow>& OutRows, TMap<FName, FString>* LoadedKeySources)
{
	FString CsvContent;
	if (!LoadUtf8FileToString(FullPath, CsvContent))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Failed to load CSV: %s"), *FullPath);
		return;
	}

	FCsvParser CsvParser(CsvContent);
	const FCsvParser::FRows& Rows = CsvParser.GetRows();
	if (Rows.Num() <= 1)
	{
		return;
	}

	TMap<FString, int32> ColumnIndices;
	for (int32 ColumnIndex = 0; ColumnIndex < Rows[0].Num(); ++ColumnIndex)
	{
		ColumnIndices.Add(FString(Rows[0][ColumnIndex]).TrimStartAndEnd(), ColumnIndex);
	}

	const int32* KeyColumn = ColumnIndices.Find(TEXT("Key"));
	if (!KeyColumn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] CSV has no Key column: %s"), *FullPath);
		return;
	}

	const FName SupportedLanguages[] =
	{
		KoreanLanguage,
		EnglishLanguage,
		JapaneseLanguage,
		SimplifiedChineseLanguage,
		TraditionalChineseLanguage,
		SpanishLanguage,
		FrenchLanguage,
		GermanLanguage,
		BrazilianPortugueseLanguage,
		FinnishLanguage
	};

	for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<const TCHAR*>& CsvRow = Rows[RowIndex];
		if (!CsvRow.IsValidIndex(*KeyColumn))
		{
			continue;
		}

		const FString KeyString = FString(CsvRow[*KeyColumn]).TrimStartAndEnd();
		if (KeyString.IsEmpty())
		{
			continue;
		}

		FLCOLocalizedTextRow LocalizedRow;
		for (const FName Language : SupportedLanguages)
		{
			const int32* LanguageColumn = ColumnIndices.Find(Language.ToString());
			if (LanguageColumn && CsvRow.IsValidIndex(*LanguageColumn))
			{
				LocalizedRow.TextByLanguage.Add(Language, FString(CsvRow[*LanguageColumn]));
			}
		}

		const FName KeyName(*KeyString);
		if (FLCOLocalizedTextRow* ExistingRow = OutRows.Find(KeyName))
		{
			if (LoadedKeySources)
			{
				const FString* ExistingSource = LoadedKeySources->Find(KeyName);
				UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Duplicate dialogue key '%s' in CSV: %s (previous: %s). Keeping the first value."),
					*KeyString,
					*FullPath,
					ExistingSource ? **ExistingSource : TEXT("unknown"));
				continue;
			}

			*ExistingRow = MoveTemp(LocalizedRow);
			continue;
		}

		OutRows.Add(KeyName, MoveTemp(LocalizedRow));
		if (LoadedKeySources)
		{
			LoadedKeySources->Add(KeyName, FullPath);
		}
	}
}

FText ULCOLocalizationSubsystem::GetLocalizedText(const TMap<FName, FLCOLocalizedTextRow>& Rows, FName Key) const
{
	return GetLocalizedText(Rows, Key, true);
}

FText ULCOLocalizationSubsystem::GetLocalizedText(const TMap<FName, FLCOLocalizedTextRow>& Rows, FName Key, bool bFallbackToKey) const
{
	if (Key.IsNone())
	{
		return FText::GetEmpty();
	}

	const FLCOLocalizedTextRow* Row = Rows.Find(Key);
	if (!Row)
	{
		return bFallbackToKey ? FText::FromName(Key) : FText::GetEmpty();
	}

	const FString* LocalizedString = Row->TextByLanguage.Find(CurrentLanguage);
	if (LocalizedString && !LocalizedString->IsEmpty())
	{
		return FText::FromString(*LocalizedString);
	}

	const FString* FallbackString = Row->TextByLanguage.Find(KoreanLanguage);
	if (FallbackString && !FallbackString->IsEmpty())
	{
		return FText::FromString(*FallbackString);
	}

	return bFallbackToKey ? FText::FromName(Key) : FText::GetEmpty();
}

bool ULCOLocalizationSubsystem::IsSupportedLanguage(FName LanguageCode) const
{
	return LanguageCode == KoreanLanguage
		|| LanguageCode == EnglishLanguage
		|| LanguageCode == JapaneseLanguage
		|| LanguageCode == SimplifiedChineseLanguage
		|| LanguageCode == TraditionalChineseLanguage
		|| LanguageCode == SpanishLanguage
		|| LanguageCode == FrenchLanguage
		|| LanguageCode == GermanLanguage
		|| LanguageCode == BrazilianPortugueseLanguage
		|| LanguageCode == FinnishLanguage;
}

bool ULCOLocalizationSubsystem::LoadUtf8FileToString(const FString& FullPath, FString& OutContent) const
{
	TArray<uint8> FileData;
	if (!FFileHelper::LoadFileToArray(FileData, *FullPath))
	{
		return false;
	}

	if (FileData.Num() >= 3 && FileData[0] == 0xEF && FileData[1] == 0xBB && FileData[2] == 0xBF)
	{
		FileData.RemoveAt(0, 3, EAllowShrinking::No);
	}

	FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(FileData.GetData()), FileData.Num());
	OutContent = FString(Converter.Length(), Converter.Get());
	return true;
}
