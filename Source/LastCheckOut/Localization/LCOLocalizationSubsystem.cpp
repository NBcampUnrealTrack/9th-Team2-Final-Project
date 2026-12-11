#include "Localization/LCOLocalizationSubsystem.h"
#include "Core/LCOPlayerNameSubsystem.h"
#include "Engine/GameInstance.h"

#include "Containers/StringConv.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Engine/Font.h"
#include "Fonts/FontCache.h"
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

namespace
{
	const TCHAR* const LanguageSettingsSection = TEXT("LCO.Accessibility");
	const TCHAR* const LanguageSettingsKey = TEXT("Language");

	const FLCOLanguageOption LanguageOptions[] =
	{
		{ TEXT("한국어"), TEXT("ko") },
		{ TEXT("English"), TEXT("en") },
		{ TEXT("日本語"), TEXT("ja") },
		{ TEXT("简体中文"), TEXT("zh-CN") },
		{ TEXT("繁體中文"), TEXT("zh-TW") },
		{ TEXT("Español"), TEXT("es") },
		{ TEXT("Français"), TEXT("fr") },
		{ TEXT("Deutsch"), TEXT("de") },
		{ TEXT("Português (Brasil)"), TEXT("pt-BR") },
		{ TEXT("Suomi"), TEXT("fi") }
	};
}

TConstArrayView<FLCOLanguageOption> ULCOLocalizationSubsystem::GetLanguageOptions()
{
	return MakeArrayView(LanguageOptions);
}

void ULCOLocalizationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentLanguage = KoreanLanguage;
	FString SavedLanguage;
	if (GConfig && GConfig->GetString(LanguageSettingsSection, LanguageSettingsKey, SavedLanguage, GGameUserSettingsIni)
		&& IsSupportedLanguage(FName(*SavedLanguage)))
	{
		CurrentLanguage = FName(*SavedLanguage);
		bHasSavedLanguage = true;
	}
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
	// 나눔 계열 프로젝트 글꼴
	// - Scale = 엔진 기본 글꼴(Roboto)로 바꿀 때 크기 보정 (나눔펜은 글자가 작아 많이 줄임)
	// - LatinFolder / LatinFile = 라틴 문자를 바꿀 글꼴 (프로젝트 폴더의 TTF)
	//   명조 계열 → Noto Serif, 나눔펜(손글씨) → Patrick Hand. 둘 다 SIL Open Font License 1.1 (폴더 안 OFL.txt)
	// - LatinScale = 그 글꼴로 바꿀 때 크기 보정 (소문자 높이를 나눔 글꼴과 비슷하게, 글줄 너비는 지금과 비슷하게)
	struct FLCOProjectFontInfo
	{
		const TCHAR* Path;
		float Scale;
		float LatinScale;
		bool bBold;
		const TCHAR* LatinFolder;
		const TCHAR* LatinFile;
	};
	const FLCOProjectFontInfo LCOProjectFonts[] =
	{
		{ TEXT("/Game/UI/Common/Fonts/NanumMyeongjo_Font.NanumMyeongjo_Font"),         0.9f,  0.85f, false, TEXT("Fonts/NotoSerif"),   TEXT("NotoSerif-Regular.ttf") },
		{ TEXT("/Game/UI/Common/Fonts/NanumMyeongjoBold_Font.NanumMyeongjoBold_Font"), 0.9f,  0.82f, true,  TEXT("Fonts/NotoSerif"),   TEXT("NotoSerif-Bold.ttf") },
		{ TEXT("/Game/UI/Common/Fonts/NanumPen_Font.NanumPen_Font"),                   0.75f, 0.9f,  false, TEXT("Fonts/PatrickHand"), TEXT("PatrickHand-Regular.ttf") },
	};

	// 라틴 문자 글꼴: 에셋이 아니라 프로젝트 폴더의 TTF를 직접 읽음 (패키지에는 LastCheckOut.Build.cs의 RuntimeDependencies로 같이 들어감)
	// 파일이 없으면 false (그때는 예전처럼 Roboto 사용)
	bool MakeLatinTypeface(const FLCOProjectFontInfo& Info, FTypeface& OutTypeface)
	{
		if (!Info.LatinFolder || !Info.LatinFile)
		{
			return false;
		}
		const FString FileName = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), Info.LatinFolder, Info.LatinFile));
		if (!IFileManager::Get().FileExists(*FileName))
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Latin font not found: %s (falling back to engine font)"), *FileName);
			return false;
		}
		const bool bBold = Info.bBold;
		OutTypeface = FTypeface();
		OutTypeface.Fonts.Add(FTypefaceEntry(bBold ? FName(TEXT("Bold")) : FName(TEXT("Regular")), FileName, EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad));
		return true;
	}

	// 라틴 문자 범위 (기본 라틴 ~ 라틴 확장 B, IPA·발음 구별 기호, 라틴 확장 추가, 일반 문장부호, 통화 기호, ™)
	void AddFullLatinRanges(FCompositeSubFont& SubFont)
	{
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x0000, 0x024F));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x0250, 0x036F));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x1E00, 0x1EFF));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x2000, 0x206F));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x20A0, 0x20CF));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x2122, 0x2122));
	}

	// 악센트가 있는 라틴 문자만 (é, ñ, ü ...)
	void AddAccentLatinRanges(FCompositeSubFont& SubFont)
	{
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x00C0, 0x024F));
		SubFont.CharacterRanges.Add(FInt32Range::Inclusive(0x1E00, 0x1EFF));
	}

	FSlateRenderer* WaitForSlateRendering()
	{
		FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
		if (Renderer) Renderer->FlushCommands();
		return Renderer;
	}

	void ReplaceCompositeFont(UFont& Font, const FCompositeFont& Replacement, const FSlateRenderer* Renderer)
	{
		FCompositeFont& Current = Font.GetMutableInternalCompositeFont();
		if (Renderer)
		{
			const TSharedRef<FSlateFontServices> FontServices = Renderer->GetFontServices();
			const TSharedRef<FSlateFontCache> GameCache = FontServices->GetGameThreadFontCache();
			const TSharedRef<FSlateFontCache> RenderCache = FontServices->GetRenderThreadFontCache();
			// Composite caches store pointers into the typeface arrays. Evict them before replacing those arrays.
			GameCache->FlushCompositeFont(Current);
			if (RenderCache != GameCache) RenderCache->FlushCompositeFont(Current);
		}

#if WITH_EDITORONLY_DATA
		const int32 PreviousRevision = Current.HistoryRevision;
#endif
		Current = Replacement;
#if WITH_EDITORONLY_DATA
		Current.HistoryRevision = PreviousRevision;
		Current.MakeDirty();
#endif
	}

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
	const bool bKorean = (CurrentLanguage == KoreanLanguage);
	const bool bEnglish = (CurrentLanguage == EnglishLanguage);
	// 라틴 문자 언어: 영어도 포함 (악센트 글자만 다른 글꼴로 섞이지 않게 라틴 문자 전체를 Noto Serif / Patrick Hand로)
	const bool bLatinLanguage = bEnglish
		|| CurrentLanguage == SpanishLanguage
		|| CurrentLanguage == FrenchLanguage
		|| CurrentLanguage == GermanLanguage
		|| CurrentLanguage == BrazilianPortugueseLanguage
		|| CurrentLanguage == FinnishLanguage;

	const FSlateRenderer* Renderer = WaitForSlateRendering();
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

		FTypeface LatinTypeface;
		const bool bUseLatinFont = (bKorean || bLatinLanguage) && MakeLatinTypeface(Info, LatinTypeface);
		// 라틴 글꼴 파일이 없을 때: 예전 방식 (한국어 / 영어만 나눔 유지, 나머지 언어는 엔진 글꼴)
		const bool bUseProjectFonts = bKorean || bEnglish;

		FCompositeFont Composite;
		if (bUseLatinFont)
		{
			// 한국어 / 라틴 문자 언어: 기본 글꼴은 나눔 글꼴 그대로 (한글, 줄 높이, 글자 기준선은 나눔 글꼴 기준 유지)
			// - 라틴 문자 언어(en, es, fr, de, pt-BR, fi): 라틴 문자 전체를 Noto Serif(명조) / Patrick Hand(나눔펜)로
			// - 한국어: 악센트 라틴 문자(설정의 언어 이름 Español 등)만 바꿈 (영문·숫자는 나눔 글꼴 유지)
			// - 그 밖(일본어 / 중국어 언어 이름 등) → 엔진 대체 글꼴
			Composite = Original;
			FCompositeSubFont LatinFontSubFont;
			LatinFontSubFont.Typeface = LatinTypeface;
			if (bLatinLanguage)
			{
				AddFullLatinRanges(LatinFontSubFont);
			}
			else
			{
				AddAccentLatinRanges(LatinFontSubFont);
			}
			LatinFontSubFont.ScalingFactor = Info.LatinScale;
			Composite.SubTypefaces.Add(LatinFontSubFont);
			Composite.FallbackTypeface.Typeface = EngineComposite.FallbackTypeface.Typeface;
			Composite.FallbackTypeface.ScalingFactor = Info.Scale;
		}
		else if (bUseProjectFonts)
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
			// 일본어 / 중국어 (그리고 라틴 글꼴 파일이 없을 때 한국어·영어 외 언어): 전부 엔진 글꼴 (크기는 나눔 글꼴과 비슷하게 줄임)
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
		ReplaceCompositeFont(*Font, Composite, Renderer);
	}
	FlushFontsAndRedraw();
}

void ULCOLocalizationSubsystem::RestoreProjectFonts()
{
	if (OriginalProjectFonts.IsEmpty())
	{
		return;
	}

	const FSlateRenderer* Renderer = WaitForSlateRendering();
	for (const TPair<TObjectPtr<UFont>, FCompositeFont>& Pair : OriginalProjectFonts)
	{
		if (UFont* Font = Pair.Key.Get())
		{
			ReplaceCompositeFont(*Font, Pair.Value, Renderer);
		}
	}
	OriginalProjectFonts.Empty();
	FlushFontsAndRedraw();
}

FText ULCOLocalizationSubsystem::ResolvePlayerNameTokens(const FText& Text) const
{
	const ULCOPlayerNameSubsystem* Names = GetGameInstance()->GetSubsystem<ULCOPlayerNameSubsystem>();
	return Names ? Names->ResolveTokens(Text) : Text;
}

FText ULCOLocalizationSubsystem::GetUIText(FName Key) const
{
	return GetLocalizedText(UITextRows, Key);
}

FText ULCOLocalizationSubsystem::GetInteractionText(const FText& Prompt) const
{
	if (Prompt.IsEmpty())
	{
		return Prompt;
	}

	const FString PromptString = Prompt.ToString();
	for (const TPair<FName, FLCOLocalizedTextRow>& Row : UITextRows)
	{
		const FString KeyString = Row.Key.ToString();
		if (!KeyString.StartsWith(TEXT("INTERACT_")))
		{
			continue;
		}

		const FString* SourceText = Row.Value.TextByLanguage.Find(KoreanLanguage);
		if (PromptString == KeyString || (SourceText && PromptString == *SourceText))
		{
			return GetUIText(Row.Key);
		}
	}

	return Prompt;
}

TArray<FName> ULCOLocalizationSubsystem::GetUITextKeysWithPrefix(const FString& Prefix) const
{
	TArray<FName> Keys;
	for (const TPair<FName, FLCOLocalizedTextRow>& Row : UITextRows)
	{
		if (Row.Key.ToString().StartsWith(Prefix, ESearchCase::CaseSensitive))
		{
			Keys.Add(Row.Key);
		}
	}
	Keys.Sort([](const FName& A, const FName& B)
	{
		return A.ToString() < B.ToString();
	});
	return Keys;
}

FText ULCOLocalizationSubsystem::GetDialogueText(FName Key) const
{
	return GetLocalizedText(DialogueTextRows, Key);
}

FText ULCOLocalizationSubsystem::GetDialogueLogText(FName Key) const
{
	return GetLocalizedText(DialogueLogTextRows, Key);
}

void ULCOLocalizationSubsystem::GetAllSpeakerNames(TArray<FText>& OutNames) const
{
	OutNames.Reset();
	for (const TPair<FName, FLCOLocalizedTextRow>& Row : DialogueTextRows)
	{
		if (Row.Key.ToString().EndsWith(TEXT("_NAME"), ESearchCase::CaseSensitive))
		{
			const FText Name = GetLocalizedText(DialogueTextRows, Row.Key, false);
			if (!Name.IsEmpty())
			{
				OutNames.Add(Name);
			}
		}
	}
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
		return ResolvePlayerNameTokens(Fallback);
	}

	const FText Text = GetNotebookText(FName(*(EntryID.ToString() + TEXT("_TITLE"))));
	return Text.IsEmpty() ? ResolvePlayerNameTokens(Fallback) : Text;
}

FText ULCOLocalizationSubsystem::GetNotebookEntryDescription(FName EntryID, const FText& Fallback) const
{
	if (EntryID.IsNone())
	{
		return ResolvePlayerNameTokens(Fallback);
	}

	const FText Text = GetNotebookText(FName(*(EntryID.ToString() + TEXT("_DESC"))));
	return Text.IsEmpty() ? ResolvePlayerNameTokens(Fallback) : Text;
}

void ULCOLocalizationSubsystem::SetLanguage(FName LanguageCode)
{
	if (!IsSupportedLanguage(LanguageCode))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOLocalization] Unsupported language: %s"), *LanguageCode.ToString());
		return;
	}

	if (!bHasSavedLanguage || CurrentLanguage != LanguageCode)
	{
		if (GConfig)
		{
			GConfig->SetString(LanguageSettingsSection, LanguageSettingsKey, *LanguageCode.ToString(), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		bHasSavedLanguage = true;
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
	DialogueLogTextRows.Empty();
	ItemTextRows.Empty();

	LoadCsvFile(TEXT("Localization/UI.csv"), UITextRows);
	LoadDialogueCsvFiles();
	// 대화 로그 문구 전용 (이름이 Dialogue_*.csv 패턴이 아니라 대사 표에 자동으로 섞이지 않음 → 여기서 직접 등록)
	LoadCsvFile(TEXT("Localization/DialogueLog.csv"), DialogueLogTextRows);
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

	// Default name rows must remain raw to avoid recursively resolving themselves.
	const bool bDefaultName = Key == TEXT("PLAYER_DEFAULT_NAME") || Key == TEXT("PLAYER_DEFAULT_CALLNAME");
	const FString* LocalizedString = Row->TextByLanguage.Find(CurrentLanguage);
	if (LocalizedString && !LocalizedString->IsEmpty())
	{
		const FText Text = FText::FromString(*LocalizedString);
		return bDefaultName ? Text : ResolvePlayerNameTokens(Text);
	}

	const FString* FallbackString = Row->TextByLanguage.Find(KoreanLanguage);
	if (FallbackString && !FallbackString->IsEmpty())
	{
		const FText Text = FText::FromString(*FallbackString);
		return bDefaultName ? Text : ResolvePlayerNameTokens(Text);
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
