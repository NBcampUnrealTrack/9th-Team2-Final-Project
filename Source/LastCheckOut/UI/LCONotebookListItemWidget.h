#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Styling/SlateTypes.h"
#include "LCONotebookListItemWidget.generated.h"

class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class ULCONotebookListItemWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCONotebookListItemClicked, int32, ItemIndex);

// 항목 아래 태그 클릭 (TagKey = NotebookTags.csv의 TAG_ 키)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCONotebookListItemTagClicked, FName, TagKey);

/**
 * 태그 버튼 클릭 → 어떤 태그인지 전달용 (UButton::OnClicked에 인자가 없어서 태그마다 1개)
 */
UCLASS()
class LASTCHECKOUT_API ULCONotebookTagClickProxy : public UObject
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<ULCONotebookListItemWidget> Owner;
	FName TagKey;

	UFUNCTION()
	void HandleClicked();
};

/**
 * 태그 버튼 (키보드 포커스를 받지 않음: 방향키 이동이 항목 사이에서만 움직이게)
 */
UCLASS()
class LASTCHECKOUT_API ULCONotebookTagButton : public UButton
{
	GENERATED_BODY()

public:
	ULCONotebookTagButton(const FObjectInitializer& ObjectInitializer)
		: Super(ObjectInitializer)
	{
		InitIsFocusable(false);
	}
};

/**
 * 수첩 목록 한 줄 (WBP_NotebookListItem의 부모)
 * 왼쪽 페이지 항목 목록, 지도 탭 구역 버튼에 공용으로 사용
 *   Btn_Item     (필수) : 클릭 영역
 *   Txt_Title    (선택) : 항목 이름
 *   Img_NewMark  (선택) : 새 항목 표시 (빨간 점 등)
 *   Img_Selected (선택) : 선택된 줄 표시 (밑줄, 동그라미 표시 등)
 *   Panel_Tags   (선택) : 태그 표시 줄 (WrapBox 권장, Btn_Item 바깥 아래쪽)
 *                         SetTags를 호출한 항목만 보이고, 지도 버튼 등 태그가 없으면 접혀서 자리를 차지하지 않음
 *   Img_Focus    (선택) : 키보드 포커스 테두리 (1px. 포커스가 있고 마우스가 올라가 있지 않을 때만 보임)
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCONotebookListItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCONotebookListItemWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetItemData(int32 InItemIndex, const FText& InTitle, bool bInIsNew);
	void SetObjectiveStatus(bool bSubquest, bool bTracking);
	void AddCombinePracticePin(const FSlateBrush& PinBrush);
	// Only objective-tab instances opt into this fixed-pitch layout.
	void ConfigureObjectiveLine(float Pitch, const FSlateFontInfo& Font, const FSlateColor& Color);

	// 목표 탭 왼쪽 목록 모양: 형광펜 / 포커스 상자 대신 ▶ + 붉은 밑줄 (ConfigureObjectiveLine 다음에 호출)
	// StrokeBrush가 있으면 밑줄 대신 그 붓선 그림을 글자 아래에 깔음 ('목표' 제목 붓선과 같은 그림)
	void ConfigureArrowUnderlineStyle(const FLinearColor& AccentColor, const FSlateBrush* StrokeBrush = nullptr, const FLinearColor& StrokeColor = FLinearColor::White);

	// 줄 오른쪽 끝에 붉은 도장 (예: 추적 중). 빈 글자면 숨김 (ConfigureObjectiveLine 다음에 호출)
	void SetStamp(const FText& StampText, const FLinearColor& StampColor);

	// 목표 탭 왼쪽 목록: 인덱스 카드 모양 (제목 + 지금 할 일 한 줄). 선택되면 밝게 튀어나오고 왼쪽에 붉은 띠
	void ConfigureObjectiveCard(const FText& Subtitle, const FSlateFontInfo& TitleFont, const FSlateFontInfo& SubFont, const FSlateColor& Ink);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetSelected(bool bInSelected);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetIsNew(bool bInIsNew);

	// 쓰임이 끝난 항목 회색 표시 (클릭·선택은 그대로). 지도 버튼 등 호출하지 않으면 원래 모양 유지
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetDone(bool bInDone);

	UFUNCTION(BlueprintPure, Category = "LCO|Notebook")
	bool IsDone() const { return bIsDone; }

	// 제목 글자에 취소선 (수첩 목표 탭의 완료 항목에서만 호출). "(완료)" 같은 꼬리 글자에는 긋지 않음
	// 처음 켤 때만 Txt_Title을 겹침 패널로 감싸므로, 호출하지 않는 지도 버튼 등은 구조와 모양이 그대로
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetStrikethrough(bool bInStrikethrough);

	// 태그 표시 (TagKeys와 TagNames는 같은 순서. 비어 있으면 태그 줄을 접음)
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook|Tag")
	void SetTags(const TArray<FName>& TagKeys, const TArray<FText>& TagNames);

	UFUNCTION(BlueprintPure, Category = "LCO|Notebook")
	int32 GetItemIndex() const { return ItemIndex; }

	// 카드 사진 (Img_Thumb. 없으면 숨김)
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetThumbnail(UTexture2D* InTexture);

	// 비율을 유지한 채 이미지를 프레임에 넣는다 (늘어나 보이지 않게)
	// - 데이터 이미지(증거·아이템 아이콘 에셋, 정사각이 아니어도): 프레임 안에 전체가 보이게 맞춰 가운데 정렬, IconScale만큼 여백
	// - 카메라로 촬영한 사진(ULCOPhotoSubsystem 사진): 프레임을 꽉 채우고 넘치는 부분은 잘라냄
	// Image의 부모가 ScaleBox여야 비율 처리가 된다 (아니면 그냥 텍스처만 넣음)
	static void SetFittedTexture(UImage* Image, UTexture2D* Texture, float IconScale = 0.84f);

	// 사진이 없을 때 대신 보여줄 아이콘 (Img_ThumbIcon. nullptr이면 숨김, 사진이 있으면 항상 숨김)
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetPlaceholderIcon(UTexture2D* InIcon);

	// 작은 부제 (Txt_Sub, 예: 추리 "No.2". 비우면 숨김)
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetSubtitle(const FText& InSubtitle);

	// 체크박스 표시 (목표 탭만. 완료면 체크 표시)
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SetCheckboxVisible(bool bInVisible);

	UPROPERTY(BlueprintAssignable, Category = "LCO|Notebook")
	FOnLCONotebookListItemClicked OnItemClicked;

	UPROPERTY(BlueprintAssignable, Category = "LCO|Notebook|Tag")
	FOnLCONotebookListItemTagClicked OnTagClicked;

	// 방향키(WASD)로 이 항목에 포커스가 왔을 때만 (마우스 클릭·코드로 준 포커스는 제외)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Notebook")
	FOnLCONotebookListItemClicked OnItemFocused;

	// 키보드 포커스가 이 항목에서 떠났을 때 (원인 상관없음. 수첩의 읽음 대기 취소용)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Notebook")
	FOnLCONotebookListItemClicked OnItemUnfocused;

	// 키보드 포커스 주기 (Btn_Item. 없으면 항목 자체)
	void FocusItem();

	// 키보드 포커스가 이 항목(또는 안쪽)에 있는지
	bool IsItemFocused() const { return bFocused; }

	// ULCONotebookTagClickProxy에서 호출
	void NotifyTagClicked(FName TagKey);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// BP 연출용 (선택 시 글씨 색 변경 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook")
	void OnSelectedChanged(bool bInSelected);

	// BP 연출용 (회색 처리 추가 연출이 필요할 때)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook")
	void OnDoneChanged(bool bInDone);

	// ---------- 회색 처리 모양 (WBP 클래스 디폴트) ----------

	// 회색 항목 전체에 곱해지는 색 (RGB = 색, A = 투명도). 제목·태그·표시 이미지 모두에 적용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Done")
	FLinearColor DoneTint = FLinearColor(0.6f, 0.6f, 0.6f, 0.35f);

	// 회색 항목 제목 뒤에 붙는 글자 (UI.csv 키, 예: "(완료)". 비우면 붙이지 않음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Done")
	FName DoneSuffixTextKey = TEXT("NOTEBOOK_DONE_SUFFIX");

	// 취소선 색 (항목 전체 회색 처리 DoneTint가 함께 곱해짐) / 두께 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Done")
	FLinearColor StrikeColor = FLinearColor(0.2f, 0.15f, 0.1f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Done", meta = (ClampMin = "1.0"))
	float StrikeThickness = 2.f;

	// ---------- 태그 모양 (WBP 클래스 디폴트) ----------

	// 태그 앞에 붙는 글자 (예: "#" → #407호)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	FString TagPrefix = TEXT("#");

	// 태그 글꼴 (비워두면 Txt_Title 글꼴에 TagFontSize 크기를 적용)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	FSlateFontInfo TagFont;

	// TagFont를 비워뒀을 때의 글자 크기 (항목 제목보다 작게)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag", meta = (ClampMin = "1"))
	int32 TagFontSize = 10;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	FSlateColor TagColor = FSlateColor(FLinearColor(0.32f, 0.22f, 0.15f, 1.0f));

	// 태그 버튼 모양 (기본: 배경 없음, 마우스를 올리면 살짝 어두워짐)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	FButtonStyle TagButtonStyle;

	// 태그 사이 간격
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	FMargin TagPadding = FMargin(0.0f, 0.0f, 6.0f, 0.0f);

	// ---------- 바인딩 위젯 ----------

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Item;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Title;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_NewMark;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Selected;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_Tags;

	// 카드용 (선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Thumb;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Sub;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_ThumbIcon;

	// 목표 체크박스 (선택. Img_CheckBox = 빈 네모, Img_CheckMark = 체크)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CheckBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CheckMark;

	// 키보드 포커스 테두리 (선택. Hidden으로 두면 코드가 켜고 끔)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus;

private:
	UFUNCTION()
	void HandleItemClicked();

	int32 ItemIndex = INDEX_NONE;

	bool bIsDone = false;

	// 포커스 테두리 (Tick 없이 포커스·마우스 이벤트로만 갱신)
	bool bFocused = false;
	bool bHovered = false;
	void ApplyFocusVisual();
	bool bShowCheckbox = false;

	// ▶ + 밑줄 모양 (목표 탭 왼쪽 목록)
	bool bArrowUnderlineStyle = false;

	// 인덱스 카드 모양
	bool bObjectiveCardStyle = false;
	FLinearColor CardInk = FLinearColor::Black;
	UPROPERTY(Transient)
	TObjectPtr<class UBorder> CardBorder;
	UPROPERTY(Transient)
	TObjectPtr<UWidget> CardAccent;
	UPROPERTY(Transient)
	TObjectPtr<UWidget> CardRoot;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_CardSub;
	void ApplyObjectiveCardSelected(bool bSelected);
	FSlateColor ArrowStyleInkColor;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Arrow;
	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_Underline;
	UPROPERTY(Transient)
	TObjectPtr<UWidget> StampWidget;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_Stamp;
	bool bHasThumbnail = false;

	void UpdateCheckbox();

	// SetItemData로 받은 제목 (회색 처리 시 뒤에 "(완료)"를 붙였다 떼기 위해 보관)
	FText BaseTitle;
	bool bObjectiveSubquest = false;
	bool bObjectiveTracking = false;

	// 제목 + (회색이면) 완료 표시를 Txt_Title에 적용
	void ApplyTitleText();

	// 회색 처리 전 원래 색 (해제 시 복원)
	FLinearColor NormalColorAndOpacity = FLinearColor::White;

	bool bStrikethrough = false;

	// 처음 취소선을 켤 때 Txt_Title을 겹침 패널로 감싸고 그 위에 선을 얹음 (실패하면 false)
	bool EnsureStrikeLine();

	// 취소선 표시 / 길이(제목 글자 폭)를 현재 제목에 맞춤
	void UpdateStrikeLine();

	UPROPERTY(Transient)
	TObjectPtr<UImage> TitleStrikeLine;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookTagClickProxy>> TagClickProxies;
};
