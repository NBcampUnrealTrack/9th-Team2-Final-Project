#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Fonts/SlateFontInfo.h"
#include "LCOMapScreenWidget.generated.h"

class APlayerController;
class UBorder;
class UButton;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class ULCOMapScreenWidget;
class ULCONotebookListItemWidget;
class ULCONotebookMapData;
struct FLCONotebookMapArea;
struct FLCONotebookMapFloor;
struct FLCOMapRoomLabel;

UCLASS()
class ULCOMapRoomButton : public UButton
{
	GENERATED_BODY()

public:
	explicit ULCOMapRoomButton(const FObjectInitializer& ObjectInitializer);
	void SetRoom(ULCOMapScreenWidget* InMap, int32 InIndex);

private:
	UFUNCTION()
	void HandleHovered();

	UFUNCTION()
	void HandleUnhovered();

	TWeakObjectPtr<ULCOMapScreenWidget> Map;
	int32 Index = INDEX_NONE;
};

/**
 * M 키 지도 화면 (전체 화면, 1920x1080 기준으로 만들고 화면 크기에 맞춰 늘이고 줄임)
 * - 위젯 트리는 C++에서 구성 (대화 로그 창과 같은 방식, 블루프린트 없이 동작)
 * - 왼쪽: 청사진 종이 + 층 지도(DA_NotebookMap) + 방 이름(층의 RoomLabels) + 현재 위치 마커
 * - 오른쪽: 수첩 종이 카드 (제목, 구역 탭, 층 탭, 현재 위치, 범례, 키 안내)
 * - 열기: M / 패드 십자키 위 (ALCOPlayerController::InputKey)
 * - 열려 있는 동안 게임 일시정지 + UI 모드. 닫기: X 버튼 / M / 패드 십자키 위 / ESC / 취소 키 / 오른쪽 클릭
 * - 층 이동: ← → / A D / ↑ ↓ / 패드 십자키 좌우 / 왼쪽 스틱, 구역 이동: Tab / Shift+Tab / 패드 LB RB
 * - 열 수 없는 상태: 일시정지, 다른 UI 창, 퍼즐, 휴대폰, 컨테이너, 퀵슬롯 휠, 로딩, 대화 중, 연출 중(행동 제한)
 * - 수첩 압수 구간(C2_NotebookConfiscated)에도 열림. 막으려면 bOpenWhileNotebookConfiscated = false
 *   (DefaultGame.ini [/Script/LastCheckOut.LCOMapScreenWidget] 또는 이 클래스를 부모로 한 WBP의 클래스 디폴트)
 * - 화면 순서 24: 대화 로그(25)·일시정지 메뉴(30) 아래
 */
UCLASS(Config = Game)
class LASTCHECKOUT_API ULCOMapScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCOMapScreenWidget(const FObjectInitializer& ObjectInitializer);

	static constexpr int32 ViewportZOrder = 24;

	// 지금 지도를 열 수 있는지 (WidgetClass: 실제로 여는 지도 클래스, 수첩 압수 구간 설정을 그 클래스 디폴트에서 읽음)
	static bool CanOpenFor(APlayerController* PlayerController, TSubclassOf<ULCOMapScreenWidget> WidgetClass = nullptr);

	void OpenMap();
	void CloseMap();
	bool IsMapOpen() const { return IsInViewport(); }
	bool HandleGamepadFloorDirection(int32 Direction);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// ----- 설정 -----

	// 수첩 압수 구간에도 지도를 열 수 있는지 (false로 바꾸면 압수 구간에는 M을 눌러도 열리지 않음)
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|MapScreen")
	bool bOpenWhileNotebookConfiscated = true;

	// Game.ini의 LCOMapScreenWidget 섹션에서 이전 청사진 화면으로 복원할 수 있음.
	UPROPERTY(Config, EditDefaultsOnly, Category = "LCO|MapScreen")
	bool bUseLegacyMap = false;

	// 지도 데이터 (구역 / 층 / 지도 이미지 / 월드 범위 / 방 이름)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	TSoftObjectPtr<ULCONotebookMapData> MapData;

	// 구역 / 층 탭 버튼 (손글씨 층 표시, 수첩 지도 탭에서 쓰던 위젯)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	TSoftClassPtr<ULCONotebookListItemWidget> TabItemWidgetClass;

	// 지도 높이 (1920x1080 기준 px). 너비는 이미지 비율대로, MaxMapWidth를 넘으면 줄임
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	float MapHeight = 940.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	float MaxMapWidth = 1210.f;

	// 방 이름 기본 글자 크기 / 최소 글자 크기 (UMG 글자 크기, 1080p에서 px = 크기 x 4/3)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen|Rooms", meta = (ClampMin = "1.0"))
	float DefaultRoomFontSize = 28.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen|Rooms", meta = (ClampMin = "1.0"))
	float MinRoomFontSize = 18.f;

	// 방 이름 글자색 / 뒤 바탕색 (벽선 위에서도 읽히게 반투명 청사진색)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen|Rooms")
	FLinearColor RoomTextColor;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen|Rooms")
	FLinearColor RoomChipColor;

	// 지시선 색
	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen|Rooms")
	FLinearColor LeaderColor;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	FLinearColor BackdropColor = FLinearColor(0.f, 0.f, 0.f, 0.72f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|MapScreen")
	FText PlanTitleDefaultFormat = FText::FromString(TEXT("HOTEL HOSTIA — {0} PLAN"));

private:
	friend class ULCOMapRoomButton;

	// ----- 구성 -----
	void BuildWidgetTree();
	void BuildBlueprintSheet();
	void BuildSidePanel();
	void BuildDarkMap();
	void OpenLocalMap();
	void RefreshFloorArrows();
	void SetFloorControlsFocused(bool bFocused);
	int32 FindAdjacentFloor(int32 Direction) const;
	FText GetFloorDisplayName(const FLCONotebookMapFloor& Floor) const;
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FLinearColor& Color);
	UImage* AddImage(UCanvasPanel* Canvas, UTexture2D* Texture, const FVector2D& Position, const FVector2D& Size, float Angle = 0.f);
	UImage* AddSolid(UCanvasPanel* Canvas, const FLinearColor& Color, const FVector2D& Position, const FVector2D& Size);

	// ----- 구역 / 층 -----
	void RebuildAreaTabs();
	void RebuildFloorTabs();
	void SelectArea(int32 AreaIndex, int32 PreferredFloorIndex = INDEX_NONE);
	void SelectFloor(int32 FloorIndex);
	void StepFloor(int32 Direction);
	void StepArea(int32 Direction);
	bool IsAreaUnlocked(int32 AreaIndex) const;
	const FLCONotebookMapArea* GetSelectedArea() const;
	const FLCONotebookMapFloor* GetSelectedFloor() const;
	static int32 FindDefaultFloor(const FLCONotebookMapArea& Area);

	// ----- 지도 / 방 이름 / 마커 -----
	void ShowMapImage(UTexture2D* Texture);
	void ShowDarkMapImage(UTexture2D* LegacyTexture);
	FVector2D PlanUVToMapPixel(const FVector2D& UV) const;
	void RebuildRoomLabels();
	void AddTransportMarkers(const FLCONotebookMapFloor& Floor);
	void AddRoomLabel(const FLCONotebookMapFloor& Floor, const FLCOMapRoomLabel& Label, FName Language);
	void AddIndexedRoom(FName Key, const FText& Name, const FBox2D& Region);
	void NavigateRoomIndex(int32 Direction);
	void RefreshRoomHighlight();
	FBox2D GetRoomRegion(FName Key, bool bSecondFloor, const FVector2D& Center) const;
	FBox2D ArtboardRegionToMap(const FBox2D& Region) const;
	FVector2D WorldToMapPixel(const FLCONotebookMapFloor& Floor, const FVector2D& World) const;
	void UpdatePlayerMarker();
	bool RefreshPlayerLocation();
	bool GetPlayerView(FVector& OutLocation, float& OutYaw) const;

	// ----- 문구 -----
	void RefreshTexts();
	FText GetUITextOrDefault(FName Key, const FText& Default) const;
	FText GetAreaDisplayName(const FText& AreaName) const;
	void UpdatePlanTitle();
	void UpdateLocationText();

	void RestoreInputAfterClose();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleFloorUp();

	UFUNCTION()
	void HandleFloorDown();

	UFUNCTION()
	void HandleAreaClicked(int32 ItemIndex);

	UFUNCTION()
	void HandleFloorClicked(int32 ItemIndex);

	UFUNCTION()
	void HandleLanguageChanged(FName NewLanguage);

	UPROPERTY(Transient)
	TObjectPtr<ULCONotebookMapData> LoadedMapData;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	// 1920x1080 기준 화면 (ScaleBox 안)
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> ScreenCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> SheetCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UImage> SheetShadow;

	UPROPERTY(Transient)
	TObjectPtr<UImage> SheetImage;

	UPROPERTY(Transient)
	TObjectPtr<UImage> SheetGrid;

	UPROPERTY(Transient)
	TObjectPtr<UImage> MapImage;

	// 지도 위 방 이름 / 지시선 / 마커 (지도와 같은 크기, 지도 왼쪽 위 = 0,0)
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> LabelCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UImage> PlayerMarker;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RoomHighlightCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> RoomIndexBox;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCOMapRoomButton>> RoomButtons;

	TArray<FName> RoomKeys;
	TArray<TArray<FBox2D>> RoomRegions;
	int32 HoveredRoomIndex = INDEX_NONE;
	int32 NavigatedRoomIndex = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlanTitleText;

	UPROPERTY(Transient)
	TObjectPtr<UImage> TapeLeft;

	UPROPERTY(Transient)
	TObjectPtr<UImage> TapeRight;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Stamp;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AreaHeaderText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FloorHeaderText;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> AreaTabBox;

	UPROPERTY(Transient)
	TObjectPtr<UPanelWidget> FloorTabBox;

	UPROPERTY(Transient)
	TObjectPtr<UImage> LowerFloorImage;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DarkPlanLineMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DarkMainFloorMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DarkLowerFloorMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> DarkPlayerPositionMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MainFirstFloorMask;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MainSecondFloorMask;

	UPROPERTY(Transient)
	TObjectPtr<UButton> FloorUpButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> FloorDownButton;

	UPROPERTY(Transient)
	TObjectPtr<UImage> FloorFocusFrame;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BrowsedFloorText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NoMapText;

	UPROPERTY(Transient)
	TObjectPtr<UImage> BasementUnknownPanel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ClosePrimaryKey;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> CloseSecondaryCap;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CloseSecondaryKey;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LocationText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LegendTitleText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> LegendTexts;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CloseHintText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> AreaItems;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> FloorItems;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LegendSourceTexture;

	FSlateFontInfo PenFont;
	FSlateFontInfo PlanTitleFont;

	// 지금 그려진 지도 크기 (1920x1080 기준 px)
	FVector2D MapDrawSize = FVector2D::ZeroVector;
	bool bDarkMap = false;
	bool bShowingMainFloorMask = false;

	int32 SelectedAreaIndex = INDEX_NONE;
	int32 SelectedFloorIndex = INDEX_NONE;
	int32 PlayerAreaIndex = INDEX_NONE;
	int32 PlayerFloorIndex = INDEX_NONE;
};
