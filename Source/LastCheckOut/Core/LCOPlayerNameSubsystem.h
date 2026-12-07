#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LCOPlayerNameSubsystem.generated.h"

UCLASS()
class LASTCHECKOUT_API ULCOPlayerNameSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "LCO|PlayerName")
	FText GetDisplayName() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PlayerName")
	FText GetCallName() const;

	UFUNCTION(BlueprintPure, Category = "LCO|PlayerName")
	FString GetCustomName() const { return CustomName; }

	UFUNCTION(BlueprintCallable, Category = "LCO|PlayerName")
	void SetCustomName(const FString& InName);

	UFUNCTION(BlueprintPure, Category = "LCO|PlayerName")
	bool IsNameDecided() const { return bNameDecided; }

	void SetNameDecided(bool bInNameDecided) { bNameDecided = bInNameDecided; }

	// Unicode letters/digits, spaces and . - ' middle dot; a submitted name needs a letter/digit.
	// Grapheme-aware limit; editing preserves a trailing space until submission.
	static FString SanitizeName(const FString& InName, bool bTrim = true);
	FText ResolveTokens(const FText& Text) const;
	static constexpr int32 MaxNameCharacters = 12;

private:
	// Empty means use the current language's default name.
	UPROPERTY(Transient)
	FString CustomName;

	UPROPERTY(Transient)
	bool bNameDecided = false;
};
