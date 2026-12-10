#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCONotebookUISubsystem.generated.h"

class ULCONotebookWidget;
class ULCODialogueSubsystem;
class UButton;
class ULCOLocalizationSubsystem;
class UTextBlock;
class UWidget;
class UWorld;

/**
 * 수첩 위젯 자동 생성 (LCOPauseMenuSubsystem과 같은 방식)
 * 게임 맵마다 WBP_Notebook을 한 번 만들어 두면, 위젯이 J 키에 스스로 바인딩됨
 * 설정: Config/DefaultGame.ini
 *   [/Script/LastCheckOut.LCONotebookUISubsystem]
 *   NotebookWidgetClass=/Game/.../WBP_Notebook.WBP_Notebook_C
 *   +ExcludedMapNames=MainMenu_Test
 */
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCONotebookUISubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	UFUNCTION(BlueprintPure, Category = "LCO|Notebook")
	ULCONotebookWidget* GetNotebookWidget() const { return NotebookWidget; }

private:
	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	// 대화 이벤트 → 수첩에 기록 (회색 처리 EVENT: 조건)
	UFUNCTION()
	void HandleDialogueEvent(FName DialogueID, FName NodeID, FName EventID);

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);

	void TryCreateNotebook(APlayerController* PlayerController);
	void CleanupNotebook();
	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void RefreshNotebookLocalizedTexts() const;
	void SetNotebookButtonText(FName ButtonName, FName TextKey) const;
	void SetNotebookTextBlockText(FName TextBlockName, FName TextKey) const;
	UTextBlock* FindTextBlock(UWidget* Widget) const;
	ULCOLocalizationSubsystem* GetLocalizationSubsystem() const;
	bool ShouldCreateNotebookForWorld(const UWorld* World) const;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notebook")
	TSoftClassPtr<ULCONotebookWidget> NotebookWidgetClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Notebook")
	TArray<FName> ExcludedMapNames;

	UPROPERTY(Transient)
	TObjectPtr<ULCONotebookWidget> NotebookWidget;

	// OnDialogueEvent 구독 대상 (Deinitialize에서 해제)
	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogueSubsystem;
};
