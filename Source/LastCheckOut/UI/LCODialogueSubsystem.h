#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LCODialogueSubsystem.generated.h"

class ALCONPCBase;
class APawn;
class APlayerController;
class ULCOInteractComponent;
class ULCODialogueWidget;
class ULCOPlayerInteractionComponent;
class UWorld;
class ULCOStorySubsystem;

enum class ELCOPassiveDialogueInputLock : uint8
{
	None,
	Movement,
	Gameplay
};

// 대화창이 닫힐 때 (NPC / NPC 없는 대화 공통). bCompletedNormally: 끝까지 진행했는지 (ESC 등 중단이면 false)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCODialogueFinished, FName, DialogueID, bool, bCompletedNormally);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCODialogueNodeEvent, FName, DialogueID, FName, NodeID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLCODialogueEvent, FName, DialogueID, FName, NodeID, FName, EventID);

USTRUCT()
struct FLCODialogueProgressTransaction
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	FName DialogueID = NAME_None;

	UPROPERTY(Transient)
	bool bStartedFirstConversation = false;

	UPROPERTY(Transient)
	bool bStartedActOneRepeatConversation = false;

	// 첫 대화 완료 기록에 쓸 이름 (1막: NPCId, 2막 이후: NPCId_Chapter2). 비어 있으면 DialogueID 사용
	UPROPERTY(Transient)
	FName ProgressKey = NAME_None;

	void Reset()
	{
		DialogueID = NAME_None;
		bStartedFirstConversation = false;
		bStartedActOneRepeatConversation = false;
		ProgressKey = NAME_None;
	}
};

UCLASS(Config = Game)
class LASTCHECKOUT_API ULCODialogueSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	ULCODialogueSubsystem();

	// Close gameplay menus immediately; pause/options menus retain ownership of their input.
	static void CloseMenusForDialogue(APlayerController* PlayerController);
	static void ReapplyActiveDialogueInput(APlayerController* PlayerController);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	// NPC 없이 대화 시작 (전화기 등). DialogueFlow_<DialogueID>.csv를 StartNodeID부터 재생
	// WorkSenior는 첫 대화 완료 기록으로 FIRST_001 / SECOND_001을 선택한다.
	// REPORT_001 명시 요청은 첫 통화 완료 후 별도로 재생하며 완료 기록을 변경하지 않는다.
	// 그 외 NPC 없는 대화는 진행 기록을 사용하지 않는다. 이미 대화 중이거나 열기에 실패하면 false
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	bool StartDialogue(FName DialogueID, FName StartNodeID, AActor* Interactor);

	// 잠금 없는 대화 시작 (추격 중 대사 등). 이동 / 시점을 잠그지 않고 LineSeconds마다 자동 진행
	// 대사 줄만 지원. 다른 대화 중이면 false. 일반 대화가 시작되면 자동으로 닫힘
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	bool StartPassiveDialogue(FName DialogueID, FName StartNodeID, float LineSeconds = 2.5f);
	bool StartPassiveDialogueWithInputLock(FName DialogueID, FName StartNodeID, float LineSeconds, ELCOPassiveDialogueInputLock InputLock);

	// 잠금 없는 대화가 떠 있으면 닫음 (중단으로 처리)
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	void StopPassiveDialogue();

	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue")
	bool IsPassiveDialogueActive() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue")
	bool HasCompletedWorkSeniorCall() const { return CompletedFirstConversationNPCIds.Contains(FName(TEXT("WorkSenior"))); }

	TArray<FName> GetCompletedFirstConversations() const
	{
		TArray<FName> Result = CompletedFirstConversationNPCIds.Array();
		// Namespaced UI state travels through the existing dialogue save field.
		for (FName State : SeniorCleanerStates)
		{
			// Story owns notebook persistence; retain legacy storage only if Story is unavailable.
			if (GetStorySubsystem() && (State == FName(TEXT("NOTEBOOK_CONFISCATED")) || State == FName(TEXT("C2_NotebookConfiscated")))) continue;
			Result.Add(FName(*(TEXT("__LCO_SC_STATE__") + State.ToString())));
		}
		return Result;
	}

	void RestoreCompletedFirstConversations(const TArray<FName>& InIds)
	{
		CompletedFirstConversationNPCIds.Empty();
		SeniorCleanerStates.Empty();
		for (FName ID : InIds)
		{
			const FString Value = ID.ToString();
			const FString Prefix(TEXT("__LCO_SC_STATE__"));
			if (Value.StartsWith(Prefix))
			{
				const FName State(*Value.RightChop(Prefix.Len()));
				// SaveManager restores Story first. Old UI mirrors must not re-confiscate a returned notebook.
				if (GetStorySubsystem() && (State == FName(TEXT("NOTEBOOK_CONFISCATED")) || State == FName(TEXT("C2_NotebookConfiscated")))) continue;
				SetSeniorCleanerState(State, true);
			}
			else CompletedFirstConversationNPCIds.Add(ID);
		}
		HandleStoryStateFlagChanged(TEXT("C2_NotebookConfiscated"), IsNotebookConfiscated());
	}

	TArray<FName> GetCompletedActOneRepeatConversations() const { return CompletedActOneRepeatConversationNPCIds.Array(); }
	void RestoreCompletedActOneRepeatConversations(const TArray<FName>& InIds)
	{
		CompletedActOneRepeatConversationNPCIds.Reset();
		CompletedActOneRepeatConversationNPCIds.Append(InIds);
	}

	void ResetDialogueProgress()
	{
		CompletedFirstConversationNPCIds.Empty();
		CompletedActOneRepeatConversationNPCIds.Reset();
		SeniorCleanerStates.Empty();
		ReadDialogueLines.Empty();
	}

	bool HasReadDialogueLine(FName DialogueID, FName NodeID, FName TextKey) const;
	void RecordReadDialogueLine(FName DialogueID, FName NodeID, FName TextKey);
	TArray<FString> GetReadDialogueLines() const { return ReadDialogueLines.Array(); }
	void RestoreReadDialogueLines(const TArray<FString>& Lines);

	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue|SeniorCleaner")
	bool HasSeniorCleanerState(FName State) const
	{
		if (State == FName(TEXT("NOTEBOOK_CONFISCATED")) || State == FName(TEXT("C2_NotebookConfiscated")))
			return IsNotebookConfiscated();
		return SeniorCleanerStates.Contains(State);
	}

	// The three SC_* states plus the legacy/canonical notebook state names are accepted.
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue|SeniorCleaner")
	void SetSeniorCleanerState(FName State, bool bEnabled);

	// Story's C2_NotebookConfiscated is authoritative, including after load without change events.
	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue")
	bool IsNotebookConfiscated() const;

	// 대화창이 열려서 대화가 진행 중인지 (알림을 대화 후로 미룰 때 사용)
	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue")
	bool IsDialogueActive() const;
	bool WaitForExternalInput(UObject* Owner, FName DialogueID, FName NodeID);
	void ResumeExternalInput(UObject* Owner, bool bCancelDialogue = false);
	bool IsWaitingForExternalInput() const;

	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	void SetNotebookConfiscated(bool bConfiscated);

	// 대화창이 닫힐 때 호출 (NPC 대화 포함)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueFinished OnDialogueFinished;

	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueNodeEvent OnDialogueNodeEntered;

	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueNodeEvent OnDialogueNodeConfirmed;

	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueEvent OnDialogueEvent;

private:
	ULCOStorySubsystem* GetStorySubsystem() const;

	UFUNCTION()
	void HandleStoryStateFlagChanged(FName FlagName, bool bIsSet);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UFUNCTION()
	void HandleFocusChanged(ULCOInteractComponent* NewFocus);

	UFUNCTION()
	void HandleFocusedInteraction(ULCOInteractComponent* Component, AActor* Interactor);

	UFUNCTION()
	void HandleNPCConversationEnded();

	UFUNCTION()
	void HandleDialogueClosed(ALCONPCBase* NPC, FName DialogueID, bool bCompletedNormally, bool bCompletedFirstConversation);

	UFUNCTION()
	void HandleDialogueNodeEntered(FName DialogueID, FName NodeID);

	UFUNCTION()
	void HandleDialogueNodeConfirmed(FName DialogueID, FName NodeID);

	UFUNCTION()
	void HandleDialogueEvent(FName DialogueID, FName NodeID, FName EventID);

	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandlePostLoadMapWithWorld(UWorld* LoadedWorld);
	void TryCreateDialogue(APlayerController* PlayerController);
	void CleanupDialogue();
	void BeginDialogueProgressTransaction(FName DialogueID, bool bStartedFirstConversation, FName ProgressKey = NAME_None,
		bool bStartedActOneRepeatConversation = false);

	// 현재 챕터에 맞는 NPC 대화 시작 노드 앞글자(OutNodePrefix)와 첫 대화 기록 이름(OutProgressKey)을 구함
	// 2막 이후라도 CSV에 해당 챕터 노드(C2_FIRST_01)가 없으면 1막 대화를 그대로 사용
	void GetChapterDialogueSettings(FName NPCId, FString& OutNodePrefix, FName& OutProgressKey) const;

	static bool HasDialogueFlowNode(FName DialogueID, FName NodeID);
	void CommitDialogueProgressTransaction(FName DialogueID, bool bCompletedNormally, bool bCompletedFirstConversation);
	void DiscardDialogueProgressTransaction(FName DialogueID);
	void BindToPlayerController(APlayerController* PlayerController);
	void UnbindFromPlayerController();
	void BindToPawn(APawn* Pawn);
	void UnbindFromInteractionComponent();
	void BindToFocusedInteractComponent(ULCOInteractComponent* InteractComponent);
	void UnbindFromFocusedInteractComponent();
	void TryStartDialogueForInteraction(ULCOInteractComponent* Component, AActor* Interactor);
	bool ShouldCreateDialogueForWorld(const UWorld* World) const;

	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|Dialogue")
	TSoftClassPtr<ULCODialogueWidget> DialogueWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<ULCODialogueWidget> DialogueWidget;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> BoundPlayerController;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOPlayerInteractionComponent> BoundInteractionComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOInteractComponent> BoundFocusedInteractComponent;

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCONPCBase> ActiveNPC;

	UPROPERTY(Transient)
	TSet<FName> CompletedFirstConversationNPCIds;

	UPROPERTY(Transient)
	TSet<FName> CompletedActOneRepeatConversationNPCIds;

	UPROPERTY(Transient)
	TSet<FString> ReadDialogueLines;

	UPROPERTY(Transient)
	TSet<FName> SeniorCleanerStates;

	UPROPERTY(Transient)
	FLCODialogueProgressTransaction PendingProgressTransaction;

	UPROPERTY(Transient)
	TWeakObjectPtr<ULCOStorySubsystem> BoundStorySubsystem;
};
