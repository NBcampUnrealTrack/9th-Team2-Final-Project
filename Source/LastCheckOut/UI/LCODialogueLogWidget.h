#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "LCODialogueLogWidget.generated.h"

class APlayerController;
class UButton;
class UCanvasPanel;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
struct FLCODialogueLogEntry;

/**
 * 대화 로그 창 (L 키 / 대화 중 왼쪽 아래 버튼으로 열기)
 * - 위젯 트리는 C++에서 구성 (블루프린트 없이 동작. 필요하면 이 클래스를 부모로 WBP를 만들어 스타일만 바꿔도 됨)
 * - 열려 있는 동안 게임 일시정지 + UI 모드 → 대화 진행(F / 클릭 / Enter / 선택지 / Ctrl), 글자 효과, 자동 넘김, 대사 효과음,
 *   캐릭터 이동·시점이 모두 멈춤 (대화 위젯의 일시정지 차단과 일시정지 메뉴의 차단 방식을 그대로 재사용)
 * - 닫기: X 버튼 / L / ESC (ESC는 로그 창만 닫고 일시정지 메뉴는 열지 않음)
 * - 닫으면 진행 중인 대화가 있을 때 ULCODialogueWidget::ReapplyDialogueInputAfterMenu로 대화 입력 복구
 * - 화면 순서 25: 대화창(20)·로그 버튼(22) 위, 일시정지 메뉴(30) 아래
 */
UCLASS()
class LASTCHECKOUT_API ULCODialogueLogWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCODialogueLogWidget(const FObjectInitializer& ObjectInitializer);

	static constexpr int32 ViewportZOrder = 25;

	// 지금 로그를 열 수 있는지 (다른 창·퍼즐·일시정지·로딩·휴대폰 보고 중이면 false)
	static bool CanOpenFor(APlayerController* PlayerController);

	void OpenLog();
	void CloseLog();
	bool IsLogOpen() const { return IsInViewport(); }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// ----- 스타일 (WBP 자식에서 바꿀 수 있음) -----
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FVector2D WindowSize = FVector2D(1200.f, 720.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor WindowColor = FLinearColor(0.03f, 0.03f, 0.04f, 0.88f);

	// 왼쪽 화자 이름 칸 최대 너비. 실제 너비는 현재 언어의 화자 이름 중 가장 긴 이름의 글꼴 너비 (언어를 바꾸면 다시 계산)
	// 최대 너비보다 긴 이름은 칸 안에서 줄바꿈 (예: 핀란드어 "Vastaanottovirkailija", 프랑스어 "Responsable de l'entretien")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	float NameColumnMaxWidth = 240.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	float NameColumnMinWidth = 60.f;

	// 이름 칸과 대사 사이 간격
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	float NameColumnGap = 16.f;

	// Additional space between entries; does not change text line spacing.
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog", meta = (ClampMin = "0.0"))
	float EntrySpacing = 10.f;

	// 로그 창 뒤 화면 전체를 덮는 반투명 배경
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor BackdropColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor SpeakerNameColor = FLinearColor(0.88f, 0.76f, 0.52f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor LineTextColor = FLinearColor(0.93f, 0.92f, 0.90f, 1.f);

	// 고른 선택지 ("▶ 문장")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor ChoiceTextColor = FLinearColor(0.72f, 0.82f, 0.94f, 1.f);

	// 나레이션 / 독백 (대사보다 흐린 회색. 이 글꼴(나눔명조)은 기울임 글꼴이 없어 색으로만 구분)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	FLinearColor NarrationTextColor = FLinearColor(0.62f, 0.62f, 0.62f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	TSoftObjectPtr<UObject> BodyFontObject;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	TSoftObjectPtr<UObject> BoldFontObject;

	// 방향키 한 번에 움직이는 스크롤 양
	UPROPERTY(EditDefaultsOnly, Category = "LCO|DialogueLog")
	float KeyboardScrollStep = 80.f;

private:
	void BuildWidgetTree();
	void RebuildEntries();
	void AddEntryRow(const FLCODialogueLogEntry& Entry);
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FLinearColor& Color, bool bWrap);
	void ScrollBy(float Delta);
	void RecalculateNameColumnWidth();
	void RefreshStaticTexts();
	void SetDialogueHidden(bool bHidden);
	void RestoreInputAfterClose();

	void HandleLogChanged();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> LogScrollBox;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> EntryBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EmptyText;

	FSlateFontInfo BodyFont;
	FSlateFontInfo NameFont;
	FSlateFontInfo TitleFont;

	// 현재 언어 기준으로 계산한 이름 칸 너비
	float NameColumnWidth = 120.f;

	// 열자마자는 레이아웃이 안 잡혀서 몇 프레임 동안 맨 아래로 스크롤 (일시정지 중에도 위젯 Tick은 돎)
	int32 PendingScrollToEndFrames = 0;

	FDelegateHandle LogChangedHandle;
};
