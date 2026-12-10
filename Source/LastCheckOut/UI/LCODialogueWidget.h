#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCODialogueWidget.generated.h"

class ALCONPCBase;
class APlayerController;
class UBorder;
class UImage;
class UPanelWidget;
class URichTextBlock;
class USoundBase;
class UTextBlock;
class UTexture2D;
class ULCODialogueChoiceWidget;
class ULCOPhoneOverlayWidget;
class ULCODialogueLogButtonWidget;
enum class ELCOPassiveDialogueInputLock : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLCODialogueWidgetClosed, ALCONPCBase*, NPC, FName, DialogueID, bool, bCompletedNormally, bool, bCompletedFirstConversation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCODialogueWidgetNodeEvent, FName, DialogueID, FName, NodeID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLCODialogueWidgetEvent, FName, DialogueID, FName, NodeID, FName, EventID);

USTRUCT(BlueprintType)
struct LASTCHECKOUT_API FLCODialogueVoiceSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice", meta = (ClampMin = "0.0"))
	float BasePitch = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice", meta = (ClampMin = "0.0"))
	float PitchRandomMin = 0.92f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice", meta = (ClampMin = "0.0"))
	float PitchRandomMax = 1.08f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice", meta = (ClampMin = "0.0"))
	float MinPlaybackInterval = 0.06f;
};

struct FLCODialogueChoiceRow
{
	FName ChoiceID = NAME_None;
	FName ChoiceTextKey = NAME_None;
	FName ChoiceTargetNodeID = NAME_None;
	FName Condition = NAME_None;
	// Optional alternate destination; evaluated on selection using the same single-ID condition policy.
	FName AlternateCondition = NAME_None;
	FName AlternateTargetNodeID = NAME_None;
	bool bEndConversation = false;
};

struct FLCODialogueNode
{
	FName NodeID = NAME_None;
	FName RowType = NAME_None;
	FName SpeakerID = NAME_None;
	FName TextKey = NAME_None;
	FName NextNodeID = NAME_None;
	FName AlternateCondition = NAME_None;
	FName AlternateTargetNodeID = NAME_None;
	bool bEndConversation = false;
	// 이 대사가 나올 때 획득하는 증언 / 키워드 (CSV의 UnlockFlag 열, 예: T04). 비어 있으면 없음
	FName UnlockFlag = NAME_None;
	// Optional CSV event, dispatched once per node activation when the line is shown.
	FName EventID = NAME_None;
	// Optional CSV action on normal completion. Only Manager K05 is connected.
	FName ReportKeyword = NAME_None;
	// 선택 CSV 열. 0이면 기존 수동 진행, 양수이면 입력 없이 지정 시간 후 진행한다.
	float AutoAdvanceSeconds = 0.f;
	TArray<FLCODialogueChoiceRow> Choices;
};

struct FLCODialogueFlow
{
	FString SourcePath;
	TMap<FName, FLCODialogueNode> Nodes;
};

UCLASS(Abstract)
class LASTCHECKOUT_API ULCODialogueWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCODialogueWidget(const FObjectInitializer& ObjectInitializer);

	// NodePrefix: 챕터별 대화 시작 노드 앞글자 (예: "C2_" → C2_FIRST_01 / C2_DEFAULT_01). 비우면 FIRST_01 / DEFAULT_01
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	bool OpenDialogue(ALCONPCBase* InNPC, AActor* InInteractor, bool bPlayFirstConversation, const FString& NodePrefix = TEXT(""));

	// NPC 없이 대화 열기 (전화기 등). DialogueFlow_<DialogueID>.csv를 StartNodeID부터 재생
	// 이미 대화 중이거나 CSV / 노드가 없으면 false
	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	bool OpenDialogueByID(FName DialogueID, FName StartNodeID, AActor* InInteractor, bool bPlayFirstConversation = false);

	// 잠금 없는 대화 (추격 중 대사 등): 이동 / 시점 / 입력 모드를 건드리지 않고 LineSeconds마다 자동으로 다음 줄
	// - 대사 줄만 지원 (선택지 X). 이미 대화 중이면 false
	// - 일반 대화를 열려고 하면 먼저 닫힘
	bool OpenPassiveDialogueByID(FName DialogueID, FName StartNodeID, float LineSeconds, ELCOPassiveDialogueInputLock InputLock);

	bool IsPassiveDialogue() const { return bPassiveMode && IsDialogueActive(); }

	// Shared NPC replacement; no NPC CSV or first-conversation progress is used.
	bool OpenNotebookConfiscatedDialogue(ALCONPCBase* InNPC, AActor* InInteractor);

	UFUNCTION(BlueprintPure, Category = "LCO|Dialogue")
	bool IsDialogueActive() const { return !ActiveDialogueID.IsNone(); }

	// 일시정지 메뉴를 닫은 뒤 호출: 진행 중인 대화가 있으면 입력 모드 / 포커스 / 커서 / 이동·시점 차단을 다시 적용
	void ReapplyDialogueInputAfterMenu();

	// 대화 로그 창이 열려 있는 동안 대화창("[F] 다음" 안내 포함)과 로그 버튼을 숨김. 닫으면 원래대로
	// 진행 상태(글자 효과 위치 등)는 건드리지 않음 → 로그를 닫으면 멈춘 위치에서 이어짐 (로그 창이 게임을 일시정지)
	void SetHiddenByDialogueLog(bool bHidden);

	// 대화창 문장의 {퀵슬롯키} {능력키} {수첩키}를 실제 키 이름으로 치환 (대화 로그도 같이 사용)
	static FText ReplaceDialogueKeyPlaceholders(const FText& LocalizedText);
	static FString ResolveDialogueKeyBinding(FName BindingName);

	void RefreshSeniorCleanerChoices();
	void RefreshNotebookConfiscationState();

	UFUNCTION(BlueprintCallable, Category = "LCO|Dialogue")
	void CloseDialogue(bool bEndNPCConversation = true);

	void UnbindFromOptionsInput();

	bool WaitForExternalInput(UObject* Owner, FName DialogueID, FName NodeID);
	void ResumeExternalInput(UObject* Owner);
	bool IsWaitingForExternalInput() const { return bWaitingForExternalInput; }

	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueWidgetClosed OnDialogueWidgetClosed;

	// Once per actual node entry, before presenting the node.
	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueWidgetNodeEvent OnDialogueNodeEntered;

	// Player acknowledgement only: not typewriter completion, refresh, or automatic advance.
	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueWidgetNodeEvent OnDialogueNodeConfirmed;

	// Deferred GIVE_/FLAG_/TAKE_ effects are committed only after normal completion.
	UPROPERTY(BlueprintAssignable, Category = "LCO|Dialogue")
	FOnLCODialogueWidgetEvent OnDialogueEvent;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Phone", meta = (ClampMin = "0.01"))
	float PhoneReportFadeSeconds = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Phone", meta = (ClampMin = "0.01"))
	float TutorialHoldSeconds = 0.7f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue", meta = (ClampMin = "0.01"))
	float FastForwardInterval = 0.05f;

	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue")
	TSoftClassPtr<ULCODialogueChoiceWidget> ChoiceWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue")
	int32 ViewportZOrder = 20;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue")
	bool bRestoreGameInputOnClose = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue")
	FText FallbackSpeakerName;

	// CSV의 SpeakerID를 키로 사용한다. DialogueID와는 별개다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Portrait")
	TMap<FName, TObjectPtr<UTexture2D>> SpeakerPortraitsBySpeakerID;

	// 미등록/빈 초상화는 이 이미지로 대체한다. 지정하지 않으면 초상화 영역을 숨긴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Portrait")
	TObjectPtr<UTexture2D> DefaultSpeakerPortrait;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Typewriter", meta = (ClampMin = "0.0"))
	float TypewriterInterval = 0.035f;

	// 대사 한 줄의 최대 폭 (px). 이보다 긴 문장은 이 폭에서 줄바꿈된다. (자막식 가운데 정렬)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Typewriter", meta = (ClampMin = "100.0"))
	float MaxDialogueLineWidth = 900.f;

	// ---------- 대사 넘기기 안내 (Text_ContinueHint, "[F] 다음 ▶") ----------
	// 대사가 다 출력된 뒤에만 표시. 타이핑 중 / 선택지 / 자동 진행 / 전화 연출 중에는 숨김 (표시만 담당, 진행 로직과 무관)

	// 넘기기 키 글자. 대사 넘기기는 F 고정(NativeOnKeyDown)이라 키 설정과 연동하지 않음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint")
	FString ContinueHintKeyLabel = TEXT("F");

	// "다음" 글자 (UI.csv 키)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint")
	FName ContinueHintTextKey = TEXT("DIALOGUE_HINT_NEXT");

	// 끝에 붙는 표시 (비우면 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint")
	FString ContinueHintArrow = TEXT("▶");

	// 끄면 WBP_Dialogue에 지정한 글꼴 크기 / 색을 그대로 사용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint")
	bool bOverrideContinueHintStyle = true;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint", meta = (EditCondition = "bOverrideContinueHintStyle", ClampMin = "6"))
	int32 ContinueHintFontSize = 14;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint", meta = (EditCondition = "bOverrideContinueHintStyle"))
	FLinearColor ContinueHintColor = FLinearColor(0.86f, 0.83f, 0.76f, 0.85f);

	// 은은하게 깜빡이는 속도 (초당 왕복 횟수). 0이면 깜빡이지 않음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint", meta = (ClampMin = "0.0"))
	float ContinueHintPulseSpeed = 0.8f;

	// 깜빡일 때 가장 흐린 투명도
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ContinueHintMinOpacity = 0.45f;

	// 위아래로 움직이는 폭 (px). 0이면 움직이지 않음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Dialogue|ContinueHint", meta = (ClampMin = "0.0"))
	float ContinueHintBobAmplitude = 2.f;

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Dialogue|Typewriter")
	void OnDialogueCharacterRevealed(const FString& RevealedCharacter);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice")
	TMap<FName, FLCODialogueVoiceSettings> VoiceSettingsByDialogueID;

	// General dialogue: SpeakerID override. An entry with no Sound intentionally stays silent.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice")
	TMap<FName, FLCODialogueVoiceSettings> VoiceSettingsBySpeakerID;

	// WorkSenior phone dialogue only: keys are CSV SpeakerIDs (WorkSenior / Protagonist).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LCO|Dialogue|Voice")
	TMap<FName, FLCODialogueVoiceSettings> WorkSeniorVoiceSettingsBySpeakerID;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Choices;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> ChoicesPanel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Dialogue;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_SpeakerName;

	// WBP_Dialogue의 Image_75를 이 이름으로 변경하면 자동 연결된다.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_SpeakerPortrait;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_Dialogue;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ContinueHint;

private:
	// 대사 넘기기 안내 표시 / 깜빡임 (매 프레임, 표시만)
	void ApplyContinueHintStyle();
	void UpdateContinueHint(float DeltaSeconds);
	bool bContinueHintShown = false;
	bool bContinueHintUsesGamepad = false;
	float ContinueHintElapsed = 0.f;

	TArray<FKey, TInlineAllocator<6>> GetAdvanceKeys() const;
	bool CanAdvanceFromInput() const;
	bool BeginAdvanceHold(const FKey& Key);
	bool ReleaseAdvanceHold(const FKey& Key);
	void StopFastForward();
	void AdvanceFromInput();
	void TickFastForward(float DeltaSeconds);
	bool CanFastForwardCurrentLine() const;
	void RecordCurrentLineAsRead();
	// Snapshot taken on node entry; finishing a new line cannot make that activation skippable.
	bool bActiveLineWasRead = false;
	FKey HeldAdvanceKey;
	FKey CapturedAdvanceMouseKey;
	bool bAdvanceHoldTriggered = false;
	static constexpr float SkipHoldSeconds = 0.40f;
	float FastForwardElapsed = 0.f;

	UFUNCTION()
	void HandlePhoneNodeEntered(FName DialogueID, FName NodeID);
	UFUNCTION()
	void HandlePhoneNodeConfirmed(FName DialogueID, FName NodeID);
	bool IsPhoneProgressBlocked() const;
	void ResetPhonePresentation();
	void ReleaseTutorialInput();
	UPROPERTY(Transient)
	TObjectPtr<ULCOPhoneOverlayWidget> PhoneOverlay;
	bool bTutorialOpen = false;
	bool bTutorialClosing = false;
	bool bPhoneFDown = false;
	bool bTutorialAwaitRelease = false;
	bool bTutorialHolding = false;
	bool bTutorialNeedsFreshPress = false;
	bool bTutorialAdvancePending = false;
	float TutorialHeldSeconds = 0.f;
	bool bPhoneReport = false;
	bool bPhoneFadeActive = false;
	bool bPhoneFadeIn = false;
	float PhoneFadeElapsed = 0.f;

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UFUNCTION()
	void HandleOptionsRequested();

	UFUNCTION()
	void HandleChoiceSelected(FName ChoiceID);

	// bCheckNPCEntryNodes: NPC 대화일 때만 FIRST_01 / DEFAULT_01 누락 경고 (연출 · 조사 대사는 시작 노드를 직접 지정하므로 검사 안 함)
	bool LoadFlowForDialogueID(FName DialogueID, bool bCheckNPCEntryNodes = false);
	void StartNode(FName NodeID);
	void ShowCurrentLine();
	// Temporary UI adapter; keep inventory delivery here so it can move to gameplay later.
	void HandleDefaultDialogueEvent(FName EventID);
	void AdvanceDialogue(bool bPlayerConfirmed = true);
	FName ResolveLineNextNodeID(const FLCODialogueNode& Node) const;
	bool ConfirmActiveNode();
	void HandleAutoAdvance();
	void ClearAutoAdvanceTimer();
	void CompleteActiveConversation();
	void EndActiveConversation();
	// 자막식 대사: Text_Dialogue를 런타임에 RichTextBlock으로 교체한다.
	// 문장 전체를 먼저 깔아 두고(아직 안 나온 글자는 투명) 한 글자씩 보이게 해서
	// 줄마다 가운데 정렬을 유지하면서도 왼쪽부터 타이핑된다.
	void SetupSubtitleText();
	void SetDialogueDisplayString(const FString& FullString, int32 VisibleLength);

	UPROPERTY(Transient)
	TObjectPtr<URichTextBlock> RichText_Dialogue;

	void StartTypewriter(const FText& FullText);
	void RevealNextTypewriterCharacter();
	void FinishTypewriter();
	void HandleTypewriterCompleted();
	void ClearTypewriterTimer();
	int32 GetNextTypewriterIndex() const;
	void RefreshChoices();
	bool HasAvailableQuestions(const FLCODialogueNode& ChoiceNode) const;
	bool IsExitChoice(const FLCODialogueChoiceRow& Choice) const;
	bool IsChoiceAvailable(const FLCODialogueChoiceRow& Choice) const;
	void TryCancelChoice();
	bool TryStartNoQuestionsDialogue(const FLCODialogueNode& Node);
	bool IsNotebookConfiscated() const;
	bool TryStartNotebookConfiscatedDialogue(const FLCODialogueNode& Node);
	void RefreshVisibleText();
	void RefreshSpeakerPresentation(FName SpeakerID);
	void SetChoicesVisible(bool bVisible);
	// 선택지가 떠 있고 고를 수 있는 상태인지 (키 입력 허용 판단)
	bool AreChoicesVisible() const;
	// 선택지 키보드 이동(위아래 끝에서 순환) + 첫 선택지 포커스 (다음 프레임에 한 번 더)
	void SetupChoiceNavigation();
	// 선택지에 있던 포커스를 대화 위젯으로 되돌림 (선택지가 사라져도 F로 대사 넘기기 유지)
	void ReclaimFocusFromChoices();
	bool IsEndNode(FName NodeID) const;
	bool IsConditionMet(FName Condition) const;
	bool IsSingleConditionMet(FName Condition) const;
	bool UsesActOneNotebookConditions() const;
	bool ValidateDialogueTextKey(FName TextKey, const FString& Context) const;
	bool ValidateSpeakerNameKey(FName SpeakerID, const FString& Context) const;
	void PlayDialogueCharacterSound(const FString& RevealedCharacter);
	bool ShouldPlayDialogueCharacterSound(const FString& RevealedCharacter) const;
	const FLCODialogueVoiceSettings* GetActiveVoiceSettings() const;
	void BindLocalizationEvents();
	void UnbindLocalizationEvents();
	void ApplyDialogueInputMode();
	void RestoreGameInputMode();
	bool ShouldRestoreGameOnlyInputMode(APlayerController* PC) const;
	bool HasEvidenceToken(FName EvidenceID) const;
	FText ResolveDialogueText(FName Key) const;
	FText ResolveSpeakerName(FName SpeakerID) const;

	// 대화 로그 버튼 (대화 중에만 화면 왼쪽 아래에 표시)
	void ShowDialogueLogButton();
	void HideDialogueLogButton();

	UPROPERTY(Transient)
	TObjectPtr<ULCODialogueLogButtonWidget> DialogueLogButton;

	bool bHiddenByDialogueLog = false;
	ESlateVisibility VisibilityBeforeDialogueLog = ESlateVisibility::SelfHitTestInvisible;

	// OpenDialogue / OpenDialogueByID 공통 처리. InNPC는 NPC 없는 대화면 nullptr
	bool OpenDialogueInternal(ALCONPCBase* InNPC, AActor* InInteractor, FName DialogueID, FName InitialNodeID, bool bPlayFirstConversation);

	UPROPERTY(Transient)
	TWeakObjectPtr<ALCONPCBase> ActiveNPC;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Interactor;

	UPROPERTY(Transient)
	FName ActiveDialogueID = NAME_None;

	UPROPERTY(Transient)
	FName ActiveNodeID = NAME_None;

	UPROPERTY(Transient)
	FName LastLineSpeakerID = NAME_None;

	UPROPERTY(Transient)
	FString FullTypewriterString;

	UPROPERTY(Transient)
	int32 TypewriterVisibleLength = 0;

	UPROPERTY(Transient)
	bool bIsTypewriting = false;

	UPROPERTY(Transient)
	float LastVoicePlaybackTime = -FLT_MAX;

	FTimerHandle TypewriterTimerHandle;
	FTimerHandle AutoAdvanceTimerHandle;
	bool bAutoAdvanceActive = false;

	// 잠금 없는 대화 중 / 줄당 표시 시간
	bool bPassiveMode = false;
	float PassiveLineSeconds = 2.5f;

	// 잠금 없는 대화가 떠 있으면 닫음 (일반 대화가 열리기 전에 호출)
	void ClosePassiveDialogueForNormal();

	FLCODialogueFlow ActiveFlow;

	UPROPERTY(Transient)
	TMap<FName, FName> VisibleChoiceTargets;

	UPROPERTY(Transient)
	bool bDialogueInputModeApplied = false;

	UPROPERTY(Transient)
	bool bPreviousShowMouseCursor = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> InputModePlayerController;

	UPROPERTY(Transient)
	bool bMoveInputBlockedByThisWidget = false;

	UPROPERTY(Transient)
	bool bLookInputBlockedByThisWidget = false;

	bool bActionInputBlockedByThisWidget = false;

	UPROPERTY(Transient)
	bool bClosingFromOptionsRequest = false;

	UPROPERTY(Transient)
	bool bIsClosingDialogue = false;

	UPROPERTY(Transient)
	bool bActiveDialogueStartedAsFirstConversation = false;

	UPROPERTY(Transient)
	bool bActiveDialogueCompletedNormally = false;
	bool bActiveDialogueIsPostT15 = false;
	bool bActiveDialogueConfirms407 = false;
	bool bActiveNodeConfirmed = false;
	bool bWaitingForExternalInput = false;
	TWeakObjectPtr<UObject> ExternalInputOwner;
	uint64 ExternalInputNodeSerial = 0;
	bool bActiveNodeEventDispatched = false;

	// GIVE_/FLAG_/TAKE_ 이벤트를 순서대로 보류. 정상 완료 후 처리하고 중간에 닫히면 폐기.
	TArray<FName> PendingDeferredEvents;
	// Also invalidates in-flight event callbacks when they close or replace the dialogue.
	uint64 NodeActivationSerial = 0;
};
