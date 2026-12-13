#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/LCOScareTypes.h"
#include "Interaction/LCOInteractionReceiver.h"
#include "Save/LCOSaveableActor.h"
#include "LCOInspectSpot.generated.h"

class ULCOInteractComponent;
class ULCOViewFocusComponent;
class ULCODialogueSubsystem;
class ALCOPowerOutageEvent;

// 보이지 않는 박스로 소품 조사 영역을 지정하고 대화창 대사를 재생한다.
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOInspectSpot : public AActor, public ILCOInteractionReceiver, public ILCOSaveableActor
{
	GENERATED_BODY()

public:
	ALCOInspectSpot();
	void SetInspectionAvailable(bool bAvailable);
	bool CanRevealWithSense() const;
	const TArray<TObjectPtr<AActor>>& GetSenseHighlightActors() const { return HighlightActors; }

	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	UFUNCTION()
	TArray<FName> GetDialogueIDOptions() const;

	UFUNCTION()
	TArray<FName> GetStartNodeOptions() const;

	UFUNCTION()
	TArray<FName> GetPromptKeyOptions() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Inspect")
	FName GetPromptKey() const { return PromptKey; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 메시가 이 박스 하나이므로 ViewFocus의 액터 바운드 중심도 InspectBox의 중심이다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Inspect")
	TObjectPtr<ULCOInteractComponent> InspectBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|Inspect")
	TObjectPtr<ULCOViewFocusComponent> ViewFocus;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect", meta = (GetOptions = "GetDialogueIDOptions"))
	FName DialogueID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect", meta = (GetOptions = "GetStartNodeOptions"))
	FName StartNodeID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect", meta = (GetOptions = "GetPromptKeyOptions"))
	FName PromptKey = TEXT("INTERACT_LOOK");

	// 0이면 대화 종료까지 유지한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect", meta = (ClampMin = "0.0", Units = "s"))
	float FocusDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect")
	bool bOnlyOnce = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect|Sense", meta = (DisplayName = "Detect with Instinct"))
	bool bSenseDetectable = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect")
	FLCOScareCondition Condition;

	// 박스를 바라볼 때 강조할 레벨 소품. 비우면 외곽선을 표시하지 않는다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Inspect")
	TArray<TObjectPtr<AActor>> HighlightActors;

	// 정전 연동 (비우면 사용 안 함). 정전 / 복구 상태에 따라 대사가 바뀌고, 대사마다 따로 한 번씩 조사 가능
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "LCO|Inspect|PowerOutage")
	TObjectPtr<ALCOPowerOutageEvent> PowerOutage;

	// 정전 중 대사 (정전 전에 조사하지 않았을 때). 비우면 정전 중에도 기본 대사
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect|PowerOutage", meta = (GetOptions = "GetStartNodeOptions"))
	FName OutageStartNodeID;

	// 정전 중 대사 (정전 전에 조사했을 때). 비우면 OutageStartNodeID
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect|PowerOutage", meta = (GetOptions = "GetStartNodeOptions"))
	FName OutageSeenStartNodeID;

	// 복구 후 대사 (정전 전에 조사했을 때). 정전 전에 조사하지 않았으면 기본 대사. 비우면 복구 후 더 조사 불가
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|Inspect|PowerOutage", meta = (GetOptions = "GetStartNodeOptions"))
	FName RestoredSeenStartNodeID;

private:
	ULCODialogueSubsystem* GetDialogueSubsystem() const;
	void ReleaseInspection();
	void ApplyInspectedState();

	// 지금 재생할 대사 종류
	enum class EInspectMode : uint8 { Base, Outage, RestoredSeen };
	EInspectMode GetCurrentMode() const;
	FName GetStartNodeForMode(EInspectMode Mode) const;
	bool HasInspectedMode(EInspectMode Mode) const;
	bool IsCurrentModeDone() const;
	void HandleOutageStateChanged();

	UFUNCTION()
	void HandleDialogueFinished(FName FinishedDialogueID, bool bCompletedNormally);

	TWeakObjectPtr<ULCODialogueSubsystem> BoundDialogueSubsystem;
	FName ActiveDialogueID;
	bool bInspectionAvailable = true;
	bool bInspectionActive = false;
	bool bHasInspected = false;

	// 정전 연동 조사 기록
	EInspectMode ActiveMode = EInspectMode::Base;
	bool bInspectedBeforeOutage = false;
	bool bInspectedDuringOutage = false;
	bool bInspectedRestoredSeen = false;
	FDelegateHandle OutageChangedHandle;
};
