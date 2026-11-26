#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LCOQuickSlotWidget.generated.h"

class ULCOQuickSlotComponent;
class ULCOQuickSlotEntryWidget;
class ULCOQuickSlotWheelRing;
class UTextBlock;

/**
 * Q 휠 위젯 (WBP_QuickSlotWheel의 부모) - 화면 중앙 원형 휠 8칸 (Q 꾹)
 *
 * 디자이너 위젯 이름
 *   Slot_1 ~ Slot_5  (필수) : 소비 아이템 칸 (WBP_QuickSlotEntry). 얻은 순서대로 자동 등록
 *   Slot_BareHand    (선택) : 맨손 칸 (위쪽 가운데, 아이콘 대신 "맨손" 글자)
 *   Slot_Camera      (선택) : 카메라 칸 (위쪽 왼쪽)
 *   Slot_Flashlight  (선택) : 손전등 칸 (위쪽 오른쪽, 마우스 휠로 일반 / UV)
 *   WheelRing        (선택) : 원판 그리기 (LCOQuickSlotWheelRing). 칸들보다 위(먼저)에 배치해야 칸 아래에 그려짐
 *   Txt_SelectedName (선택) : 가운데 - 선택한 칸 이름 (선택 없음이면 숨김)
 *   Txt_SelectedDesc (선택) : 가운데 - 선택한 칸 설명 (Items.csv <ID>_DESC)
 *   Txt_Guide        (선택) : 가운데 조작 안내 (선택 없음이면 "마우스로 방향 선택")
 *
 * 칸들을 가운데 정렬로 두면 C++이 각도에 맞춰 원형으로 배치함 (EntryRadius)
 * 표시/숨김은 ShowQuickSlot / HideQuickSlot - BP에서 오버라이드하면 페이드 애니메이션 가능
 */
UCLASS(Abstract)
class LASTCHECKOUT_API ULCOQuickSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 컴포넌트 정보로 칸 갱신
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void RefreshSlots(ULCOQuickSlotComponent* QuickSlot);

	// 휠 선택 표시 (휠 인덱스: 0 카메라 / 1 손전등 / 2~6 소비 1~5, -1 = 선택 없음)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetSelectedIndex(int32 NewIndex);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	int32 GetSelectedIndex() const { return SelectedIndex; }

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "LCO|QuickSlot")
	void ShowQuickSlot();

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "LCO|QuickSlot")
	void HideQuickSlot();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// BP 연출용 (선택 바뀔 때 틱 사운드 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|QuickSlot")
	void OnSelectedIndexChanged(int32 NewIndex);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_1;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_2;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_3;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_4;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_5;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_Camera;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_Flashlight;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<ULCOQuickSlotEntryWidget> Slot_BareHand;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<ULCOQuickSlotWheelRing> WheelRing;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_SelectedName;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_SelectedDesc;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Guide;

	// 휠 중심에서 칸 중심까지 거리 (휠 모드)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Wheel")
	float EntryRadius = 118.f;

	// 선택한 칸 확대 배율 (휠 모드)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Wheel")
	float SelectedEntryScale = 1.15f;

	// 맨손 칸 이름 / 설명 (UI.csv 키)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName BareHandTextKey = TEXT("QUICKSLOT_BARE_HAND");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName BareHandDescTextKey = TEXT("QUICKSLOT_BARE_HAND_DESC");

	// 아무 칸도 안 골랐을 때 가운데 안내 (가운데에서 떼면 그냥 닫힘)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName GuideSelectTextKey = TEXT("QUICKSLOT_GUIDE_SELECT");

	// 카메라 칸 이름 (Items.csv에 Camera 행이 없을 때 쓰는 UI.csv 키)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName CameraNameTextKey = TEXT("QUICKSLOT_CAMERA");

	// 손전등 칸 모드 글자 (일반 / UV)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName LightNormalTextKey = TEXT("QUICKSLOT_LIGHT_NORMAL");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName LightUVTextKey = TEXT("QUICKSLOT_LIGHT_UV");

	// 조작 안내 (기본 "Q를 떼면 사용", 손전등 칸 선택 + UV 라이트 보유 시 마우스 휠 안내)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName GuideReleaseTextKey = TEXT("QUICKSLOT_GUIDE_RELEASE");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Text")
	FName GuideUVTextKey = TEXT("QUICKSLOT_GUIDE_UV");

private:
	// 휠 인덱스 → 칸 위젯
	ULCOQuickSlotEntryWidget* GetWheelEntry(int32 WheelIndex) const;
	ULCOQuickSlotEntryWidget* GetSlotEntry(int32 SlotIndex) const;

	FText GetUIText(FName Key) const;
	FText ResolveItemName(FName ItemID, const FText& FallbackName) const;
	FText ResolveItemDesc(FName ItemID, const FText& FallbackDesc) const;

	void RefreshWheelOnlyEntries(ULCOQuickSlotComponent* QuickSlot);
	void LayoutWheelEntries();
	void UpdateEntryTransforms();
	void UpdateCenterTexts();
	void UpdateRingState();

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);
	void BindLocalizationEvents();
	void UnbindLocalizationEvents();

	TWeakObjectPtr<ULCOQuickSlotComponent> CachedQuickSlot;
	int32 SelectedIndex = INDEX_NONE;

	// 휠 칸별 설명 (선택 시 가운데 표시)
	TArray<FText> EntryDescriptions;

	bool bHasBothLights = false;

};

/**
 * Q 휠 원판 (WBP_QuickSlotWheel 안 WheelRing) - 텍스처 없이 선으로 그림
 *   어두운 원판 6칸 + 칸 사이 가는 구분선, 선택 칸은 밝은 회색 + 바깥 흰 호
 *   바깥 가는 테두리 + 촘촘한 눈금, 가운데 이중 원 (글자는 WBP 텍스트가 위에 올라감)
 *   카메라 칸 아이콘 둘레 원 (들고 있으면 흰색, 촬영 대기 중이면 남은 시간 빨간 호)
 *   빈 소비 칸은 점선 원
 * 위젯 가운데가 휠 중심. 위젯이 OuterRadius보다 작으면 맞춰 줄임
 */
UCLASS()
class LASTCHECKOUT_API ULCOQuickSlotWheelRing : public UUserWidget
{
	GENERATED_BODY()

public:
	// 상태 반영 (ULCOQuickSlotWidget이 호출). InEntryRadius = 칸 아이콘 중심 거리
	void SetWheelState(int32 InSelectedIndex, const TArray<bool>& InHasItem, bool bInCameraActive, float InEntryRadius);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	// 원판 바깥 / 안쪽 반지름 (안쪽 = 가운데 원 바깥 테두리)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float OuterRadius = 165.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float InnerRadius = 68.f;

	// 가운데 원 (흰 테두리) 반지름 - 안쪽 반지름과의 틈이 이중 원처럼 보임
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float CenterRadius = 62.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor WedgeColor = FLinearColor(0.004f, 0.004f, 0.004f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor SelectedWedgeColor = FLinearColor(0.025f, 0.025f, 0.025f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor CenterColor = FLinearColor(0.f, 0.f, 0.f, 0.94f);

	// 가운데 원과 칸 사이 틈
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor GapColor = FLinearColor(0.f, 0.f, 0.f, 0.75f);

	// 칸 구분선 / 바깥 테두리 / 안쪽 테두리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor LineColor = FLinearColor(1.f, 1.f, 1.f, 0.28f);

	// 선택 칸 바깥 호 / 가운데 원 테두리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor HighlightColor = FLinearColor(1.f, 1.f, 1.f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float HighlightThickness = 3.f;

	// 바깥 눈금
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor TickColor = FLinearColor(1.f, 1.f, 1.f, 0.35f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring", meta = (ClampMin = "1.0"))
	float TickStepDeg = 3.f;

	// 원판 바깥에서 눈금 띠까지 거리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float TickGap = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float TickLength = 6.f;

	// 칸 경계마다 긴 눈금
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float MajorTickLength = 11.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor MajorTickColor = FLinearColor(1.f, 1.f, 1.f, 0.6f);

	// 카메라 칸 아이콘 둘레 원
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float IconCircleRadius = 19.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor IconCircleColor = FLinearColor(1.f, 1.f, 1.f, 0.4f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor ActiveIconCircleColor = FLinearColor(1.f, 1.f, 1.f, 0.95f);

	// 카메라 촬영 대기 남은 시간 호 (카메라 원 위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor CooldownColor = FLinearColor(0.85f, 0.3f, 0.25f, 0.9f);

	// 빈 소비 칸 점선 원
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	float EmptyCircleRadius = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring")
	FLinearColor EmptyCircleColor = FLinearColor(1.f, 1.f, 1.f, 0.35f);

	// 가운데 장식: 얇은 안쪽 원 / 칸 방향 눈금 색, 안쪽 원 간격
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring|Center")
	FLinearColor CenterAccentColor = FLinearColor(1.f, 1.f, 1.f, 0.22f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring|Center")
	float CenterInnerRingGap = 12.f;

	// 선택한 칸 방향으로 퍼지는 은은한 빛
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring|Center")
	FLinearColor CenterGlowColor = FLinearColor(1.f, 0.9f, 0.7f, 0.07f);

	// 선택 방향 화살표 크기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot|Ring|Center")
	float PointerSize = 9.f;

private:
	// 중심 Center, 반지름 Radius 호 (위쪽 0도, 시계 방향)
	void DrawArc(FPaintContext& Context, const FVector2D& Center, float Radius, float StartDeg, float EndDeg,
		const FLinearColor& Color, float Thickness) const;

	float GetCameraCooldownRatio() const;

	int32 SelectedIndex = INDEX_NONE;
	TArray<bool> HasItem;
	bool bCameraActive = false;
	float EntryRadius = 118.f;
};
