#include "Core/LCOPlayerNameSubsystem.h"

#include "Engine/GameInstance.h"
#include "Internationalization/BreakIterator.h"
#include "Internationalization/TextChar.h"
#include "Localization/LCOLocalizationSubsystem.h"

FText ULCOPlayerNameSubsystem::GetDisplayName() const
{
	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!bNameDecided) return Localization ? Localization->GetUIText(TEXT("PLAYER_UNNAMED")) : FText::GetEmpty();
	if (!CustomName.IsEmpty()) return FText::FromString(CustomName);
	return Localization ? Localization->GetUIText(TEXT("PLAYER_DEFAULT_NAME")) : FText::GetEmpty();
}

FText ULCOPlayerNameSubsystem::GetCallName() const
{
	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (!bNameDecided) return Localization ? Localization->GetUIText(TEXT("PLAYER_UNNAMED")) : FText::GetEmpty();
	if (!CustomName.IsEmpty()) return FText::FromString(CustomName);
	return Localization ? Localization->GetUIText(TEXT("PLAYER_DEFAULT_CALLNAME")) : FText::GetEmpty();
}

void ULCOPlayerNameSubsystem::SetCustomName(const FString& InName)
{
	CustomName = SanitizeName(InName);
	const ULCOLocalizationSubsystem* Localization = GetGameInstance()->GetSubsystem<ULCOLocalizationSubsystem>();
	if (CustomName.IsEmpty() || !Localization) return;
	auto ComparableName = [](const FString& Name)
	{
		FString Result;
		for (TCHAR Ch : Name)
		{
			if (!FTextChar::IsWhitespace(Ch)) Result.AppendChar(static_cast<TCHAR>(FTextChar::ToLower(Ch)));
		}
		return Result;
	};
	const FString Comparable = ComparableName(CustomName);
	if (Comparable == ComparableName(Localization->GetUIText(TEXT("PLAYER_DEFAULT_NAME")).ToString())
		|| Comparable == ComparableName(Localization->GetUIText(TEXT("PLAYER_DEFAULT_CALLNAME")).ToString()))
	{
		CustomName.Empty();
	}
}

FString ULCOPlayerNameSubsystem::SanitizeName(const FString& InName, bool bTrim)
{
	FString Result;
	bool bPreviousSpace = false;
	for (TCHAR Ch : InName)
	{
		// Reject UTF-16 surrogate code units and Unicode controls (including format characters).
		if ((Ch >= 0xD800 && Ch <= 0xDFFF) || FTextChar::IsControl(Ch)) continue;
		if (FTextChar::IsWhitespace(Ch))
		{
			if (!bPreviousSpace) Result.AppendChar(TEXT(' '));
			bPreviousSpace = true;
		}
		else if (FTextChar::IsAlnum(Ch) || Ch == TEXT('.') || Ch == TEXT('-') || Ch == TEXT('\'') || Ch == 0x00B7)
		{
			Result.AppendChar(Ch);
			bPreviousSpace = false;
		}
	}
	if (bTrim) Result.TrimStartAndEndInline();
	const TSharedRef<IBreakIterator> Boundaries = FBreakIterator::CreateCharacterBoundaryIterator();
	Boundaries->SetString(Result);
	Boundaries->ResetToBeginning();
	int32 End = 0;
	for (int32 Count = 0; Count < MaxNameCharacters; ++Count)
	{
		const int32 Next = Boundaries->MoveToNext();
		if (Next == INDEX_NONE) break;
		End = Next;
	}
	Result.LeftInline(End);
	if (bTrim) Result.TrimStartAndEndInline();
	// Keep punctuation while editing, but punctuation alone is not a submitted name.
	if (bTrim)
	{
		bool bHasLetterOrDigit = false;
		for (TCHAR Ch : Result) bHasLetterOrDigit |= FTextChar::IsAlnum(Ch);
		if (!bHasLetterOrDigit) Result.Empty();
	}
	return Result;
}

FText ULCOPlayerNameSubsystem::ResolveTokens(const FText& Text) const
{
	const FString Source = Text.ToString();
	if (!Source.Contains(TEXT("{PlayerName}")) && !Source.Contains(TEXT("{PlayerCallName}"))) return Text;
	FString Result;
	int32 Cursor = 0;
	while (Cursor < Source.Len())
	{
		const int32 NameAt = Source.Find(TEXT("{PlayerName}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Cursor);
		const int32 CallAt = Source.Find(TEXT("{PlayerCallName}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Cursor);
		const bool bCall = CallAt != INDEX_NONE && (NameAt == INDEX_NONE || CallAt < NameAt);
		const int32 At = bCall ? CallAt : NameAt;
		if (At == INDEX_NONE)
		{
			Result += Source.Mid(Cursor);
			break;
		}
		Result += Source.Mid(Cursor, At - Cursor);
		const FString Name = (bCall ? GetCallName() : GetDisplayName()).ToString();
		Result += Name;
		Cursor = At + (bCall ? 16 : 12); // Token lengths, including braces.
		const uint32 Last = Name.IsEmpty() ? 0 : static_cast<uint32>(Name[Name.Len() - 1]);
		const int32 Final = Last >= 0xAC00 && Last <= 0xD7A3 ? (Last - 0xAC00) % 28 : 0;
		struct FParticle { const TCHAR* Token; const TCHAR* WithFinal; const TCHAR* WithoutFinal; bool bRieulException; };
		const FParticle Particles[] =
		{
			{ TEXT("{\uC774}"), TEXT("\uC774"), TEXT(""), false },
			{ TEXT("{\uC774/\uAC00}"), TEXT("\uC774"), TEXT("\uAC00"), false },
			{ TEXT("{\uC740/\uB294}"), TEXT("\uC740"), TEXT("\uB294"), false },
			{ TEXT("{\uC744/\uB97C}"), TEXT("\uC744"), TEXT("\uB97C"), false },
			{ TEXT("{\uACFC/\uC640}"), TEXT("\uACFC"), TEXT("\uC640"), false },
			{ TEXT("{\uC73C\uB85C/\uB85C}"), TEXT("\uC73C\uB85C"), TEXT("\uB85C"), true }
		};
		for (const FParticle& Particle : Particles)
		{
			if (Source.Mid(Cursor).StartsWith(Particle.Token, ESearchCase::CaseSensitive))
			{
				const bool bUseFinal = Final != 0 && !(Particle.bRieulException && Final == 8);
				Result += bUseFinal ? Particle.WithFinal : Particle.WithoutFinal;
				Cursor += FCString::Strlen(Particle.Token);
				break;
			}
		}
	}
	return FText::FromString(Result);
}
