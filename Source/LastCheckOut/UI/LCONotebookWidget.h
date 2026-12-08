#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Notebook/LCONotebookTypes.h"
#include "Story/LCOStoryTypes.h"
#include "LCONotebookWidget.generated.h"

class UButton;
class UEditableTextBox;
class UImage;
class UPanelWidget;
class UScrollBox;
class UTextBlock;
class UWidgetSwitcher;
class UHorizontalBox;
class UCanvasPanel;
class USizeBox;
class ULCONotebookListItemWidget;
class ULCONotebookSubsystem;
class USoundBase;
class UTexture2D;
class UWidget;
class UWrapBox;
class UVerticalBox;
enum class ELCOObjectiveTrack : uint8;

UENUM(BlueprintType)
enum class ELCONotebookTab : uint8
{
	Objective  UMETA(DisplayName = "목표"),
	Clue       UMETA(DisplayName = "단서·증거"),
	Testimony  UMETA(DisplayName = "증언"),
	Photo      UMETA(DisplayName = "사진·도면"),
	Map        UMETA(DisplayName = "지도"),
	Deduction  UMETA(DisplayName = "추리"),     // 추리 기록 목록 (조합 성공 독백)
	Combine    UMETA(DisplayName = "조합")      // 단서 2개 연결 (예전 추리 탭 기능)
};

/**
 * 수첩 위젯 베이스 (WBP_Notebook의 부모)
 * - J 키(LCOPlayerController::OnNotebookRequested)로 열기/닫기
 * - 기본은 시간 정지 없음 (bPauseGameWhileOpen으로 변경 가능), 이동/시점만 막힘
 * - 위젯 생성은 ULCONotebookUISubsystem이 자동 처리 (DefaultGame.ini에 클래스 지정)
 *
 * [디자이너 배치 - 이름 그대로]
 * 탭(필수)    : Btn_Tab_Objective / Btn_Tab_Clue / Btn_Tab_Testimony / Btn_Tab_Photo / Btn_Tab_Map
 * 페이지(필수) : Switcher_Pages  (0번 = 목록/상세, 1번 = 지도)
 * 목록/상세   : Panel_EntryList(필수, ScrollBox 권장), Txt_DetailTitle, Txt_DetailDescription, Img_DetailImage
 *              Txt_EmptyList(선택), Txt_PageTitle(선택)
 * 지도        : Panel_MapAreaList(필수), Img_Map(필수), Txt_MapAreaName(선택)
 * 기타        : Btn_Close(선택)
 *
 * [추리 탭 - 전부 선택 사항, 없으면 추리 탭만 동작 안 함]
 * 탭          : Btn_Tab_Deduction
 * 페이지      : Switcher_Pages의 2번 (DeductionPageIndex로 변경 가능)
 * 후보 목록   : Panel_DeductionCandidates (ScrollBox 권장, 단서·증언·추리 항목이 나옴. 클릭 = 슬롯에 넣기/빼기)
 * 슬롯        : Txt_DeductionSlot1~2 (고른 항목 이름), Btn_DeductionSlot1~2 (클릭 시 해당 칸 비우기)
 * 버튼        : Btn_DeductionCombine (연결하기), Btn_DeductionClear (비우기)
 * 결과        : Txt_DeductionResult (클릭한 항목 설명 / 조합 결과 독백)
 *              Txt_DeductionResultTitle (선택, 결과 제목), Scroll_DeductionResult (선택, 결과 스크롤)
 * 후보 머리말  : 분류별 머리말(증거 / 사진 / 증언 / 추리)을 코드에서 자동 생성 (글꼴·색은 Class Defaults)
 *
 * [태그 / 태그 검색 - 전부 선택 사항]
 * 검색창      : Input_EntrySearch (목록 탭 공용, Panel_EntryList 위), Input_DeductionSearch (추리 탭 후보 목록 위)
 * - 항목 태그 = Localization/NotebookTags.csv, 표시 이름 = Notebook.csv의 TAG_ 키 (현재 언어)
 * - 검색어를 태그 표시 이름과 부분 일치로 비교 (대소문자 무시, 제목·본문은 대상 아님)
 * - 검색어는 두 검색창이 공유하고 탭을 바꿔도 유지, 수첩을 닫으면 비움
 * - 목표 탭은 태그가 없어 검색창을 숨기고 검색을 적용하지 않음
 * - 항목 아래 태그를 클릭하면 그 태그 이름으로 바로 검색
 *
 * [단서·증언 탭 묶음 머리말]
 * - 항목의 GroupID(증언 = 말한 사람, 증거 = 발견 장소)별로 Panel_EntryList 안에 머리말 자동 생성
 * - 머리말 문구: UI.csv "NOTEBOOK_GROUP_<GroupID>", 순서: EntryGroupOrder, 모양: 추리 탭 머리말 설정 공용
 */
UCLASS(Abstract, Config = Game)
class LASTCHECKOUT_API ULCONotebookWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void OpenNotebook();

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void CloseNotebook();

	// 플레이어가 직접 닫을 때 (토글 키, Btn_Close, 일시정지 쪽 Esc). CloseNotebook + 닫는 소리
	void CloseNotebookByPlayer();

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void ToggleNotebook();

	UFUNCTION(BlueprintPure, Category = "LCO|Notebook")
	bool IsNotebookOpen() const { return IsInViewport(); }

	// 화면에 열린 수첩이 하나라도 있는지 (인벤토리 / 독백 등에서 사용)
	static bool IsAnyNotebookOpen(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "LCO|Notebook")
	void SelectTab(ELCONotebookTab NewTab);

	UFUNCTION(BlueprintPure, Category = "LCO|Notebook")
	ELCONotebookTab GetCurrentTab() const { return CurrentTab; }

	void UnbindFromNotebookInput();

	// 언어 변경 시 열려 있는 수첩 내용을 다시 그림 (LCONotebookUISubsystem에서 호출)
	void RefreshLocalizedEntries();

	// 위젯에 직접 적힌 고정 문구(탭 이름, 조합 안내, 이전/다음 등)를 현재 언어로 다시 씀
	void RefreshStaticLabels();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ---------- 키보드 ----------
	// Tab / Shift+Tab 큰 탭 전환, 지도 탭 ←→(A/D) 층 전환, 검색창 Enter/Esc 나가기, 여닫는 연출 중 입력 무시
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	// 검색창에 포커스가 있을 때 검색창이 안 쓴 키(J, O, I 등)를 게임 입력으로 넘기지 않음
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	// 빈 곳을 클릭해도 키보드 포커스가 게임 화면으로 빠지지 않게
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	// 버튼 포커스 테두리 (Img_Focus_*) 갱신 (포커스가 바뀔 때만 불림, Tick 없음)
	virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;

	// ---------- BP 연출용 이벤트 ----------

	// 책장 넘기는 소리 등
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook")
	void OnTabChanged(ELCONotebookTab NewTab);

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook")
	void OnNotebookOpened();

	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook")
	void OnNotebookClosed();

	// 조합 결과 연출 (성공 효과음, 실패 시 흔들림 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "LCO|Notebook|Deduction")
	void OnDeductionResult(ELCODeductionResult Result);

	// ---------- 설정 (WBP 클래스 디폴트) ----------

	// 목록 한 줄 위젯 (WBP_NotebookListItem)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	TSubclassOf<ULCONotebookListItemWidget> ListItemWidgetClass;

	// 지도 층 버튼 위젯 (손글씨 층 표시). 비우면 ListItemWidgetClass 사용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	TSoftClassPtr<ULCONotebookListItemWidget> FloorItemWidgetClass = TSoftClassPtr<ULCONotebookListItemWidget>(FSoftObjectPath(TEXT("/Game/UI/NoteBook/WBP_NotebookFloorItem.WBP_NotebookFloorItem_C")));

	// 지도 탭 데이터 (DA_NotebookMap)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	TObjectPtr<ULCONotebookMapData> MapData;
	
	// 지도 이미지 최대 크기 (SizeBox_Map이 있을 때 이미지 비율을 유지하며 맞춤)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FVector2D MaxMapSize = FVector2D(500.f, 340.f);
 
	// 현재 위치 문구 (UI.csv 키, {0} = 구역, {1} = 층. 키가 없으면 "현재 위치: {0} {1}")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FName MapCurrentLocationTextKey = TEXT("NOTEBOOK_MAP_CURRENT_LOCATION");
 
	// 위치를 알 수 없을 때 문구 (UI.csv 키. 키가 없으면 "현재 위치: 확인 불가")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FName MapUnknownLocationTextKey = TEXT("NOTEBOOK_MAP_LOCATION_UNKNOWN");

	// 지도 구역 이름 번역 키 접두사 (UI.csv의 "<접두사><구역 이름>", 없으면 데이터 이름 그대로)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FString MapAreaNameKeyPrefix = TEXT("NOTEBOOK_MAP_AREA_");

	// 지도 도면 제목 키 접두사 (UI.csv의 "<접두사><구역 이름>", {0} = 층 이름. 예: "HOTEL HOSTIA — {0} PLAN")
	// 구역별 키가 없으면 MapPlanTitleDefaultFormat 사용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FString MapPlanTitleKeyPrefix = TEXT("NOTEBOOK_MAP_PLAN_TITLE_");

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Map")
	FText MapPlanTitleDefaultFormat = FText::FromString(TEXT("HOTEL HOSTIA — {0} PLAN"));

	// 탭별 페이지 제목 (Txt_PageTitle에 표시, 비우면 표시 안 함)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	TMap<ELCONotebookTab, FText> TabTitles;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	int32 ViewportZOrder = 6;

	// 수첩을 여는 동안 게임 일시정지 여부 (false = 시간이 계속 흐름, 관리인 접근 가능)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook")
	bool bPauseGameWhileOpen = false;

	// 수첩 여는 소리 (열기에 성공했을 때만, 비워두면 소리 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Sound")
	TSoftObjectPtr<USoundBase> NotebookOpenSound;

	// 수첩 닫는 소리 (플레이어가 직접 닫을 때만: 토글 키, Btn_Close. ESC 메뉴 / 압수 / 정리로 닫힐 때는 소리 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Sound")
	TSoftObjectPtr<USoundBase> NotebookCloseSound;

	// 여닫는 소리를 마지막 재생 후 이 시간(초) 안에는 다시 재생하지 않음 (빠르게 여닫을 때 겹침 방지, 0 = 제한 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Sound", meta = (ClampMin = "0.0"))
	float NotebookSoundMinInterval = 0.15f;

	// 탭을 직접 눌러 바꿀 때 소리 (비우면 수첩 여는 소리 사용, 같은 탭 다시 누르면 소리 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Sound")
	TSoftObjectPtr<USoundBase> TabChangeSound;

	// 탭 바꿀 때 소리 크기
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Sound", meta = (ClampMin = "0.0"))
	float TabChangeSoundVolume = 0.8f;

	// 처음 열 때 테스트 항목을 수첩에 넣음 (데이터 연결 전 UI 확인용, 다 되면 끄기)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Debug")
	bool bAddDebugEntries = false;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Debug", meta = (EditCondition = "bAddDebugEntries"))
	TArray<FLCONotebookEntry> DebugEntries;

	// ---------- 태그 검색 문구 (UI.csv 키) ----------

	// 검색창 안내 문구 (Input_EntrySearch / Input_DeductionSearch 공용)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Search")
	FName SearchHintTextKey = TEXT("NOTEBOOK_SEARCH_HINT");

	// 검색어가 있는데 결과가 0개일 때 (목록 탭 = Txt_EmptyList, 추리 탭 = 후보 목록 안에 한 줄)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Search")
	FName SearchNoResultTextKey = TEXT("NOTEBOOK_SEARCH_NO_RESULT");

	// 검색어 없이 항목이 0개일 때 (기존 문구)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Search")
	FName EmptyListTextKey = TEXT("NOTEBOOK_EMPTY");

	// ---------- 단서·증언 탭 묶음 머리말 ----------

	// GroupID별로 묶어서 머리말을 붙일 분류 (목표·사진은 묶지 않음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Group")
	TArray<ELCONotebookCategory> GroupedCategories = { ELCONotebookCategory::Clue, ELCONotebookCategory::Testimony };

	// 묶음 표시 순서 (여기 없는 GroupID는 그 뒤에 먼저 얻은 순서대로, GroupID 없는 항목은 맨 아래)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Group")
	TArray<FName> EntryGroupOrder;

	// 머리말 UI.csv 키 앞부분 (키 = 앞부분 + GroupID, 예: NOTEBOOK_GROUP_Professor)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Group")
	FString EntryGroupHeaderKeyPrefix = TEXT("NOTEBOOK_GROUP_");

	// ---------- 추리 탭 설정 ----------

	// Switcher_Pages에서 추리 페이지 번호
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	int32 DeductionPageIndex = 2;

	// 후보 목록에 나올 분류 (위에서부터 순서대로)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	TArray<ELCONotebookCategory> DeductionCandidateCategories = { ELCONotebookCategory::Clue, ELCONotebookCategory::Photo, ELCONotebookCategory::Testimony, ELCONotebookCategory::Deduction };

	// 한 번에 고를 수 있는 개수 (조합 규칙은 모두 재료 2개, 슬롯 위젯 Slot1~2와 맞춤)
	static constexpr int32 MaxDeductionSlots = 2;

	// 실패 독백 (UI.csv 키, 무작위 1개). 독백 UI로 표시 (독백 UI를 못 쓰면 결과 칸에 표시)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	TArray<FName> DeductionFailTextKeys = { TEXT("NOTEBOOK_DEDUCTION_FAIL_01"), TEXT("NOTEBOOK_DEDUCTION_FAIL_02"), TEXT("NOTEBOOK_DEDUCTION_FAIL_03") };

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	FName DeductionNotEnoughTextKey = TEXT("NOTEBOOK_DEDUCTION_NOT_ENOUGH");

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	FName DeductionAlreadyKnownTextKey = TEXT("NOTEBOOK_DEDUCTION_ALREADY");

	// 빈 슬롯 표시 (UI.csv 키)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	FName DeductionEmptySlotTextKey = TEXT("NOTEBOOK_DEDUCTION_EMPTY_SLOT");

	// 조합 성공 시 결과 제목 (UI.csv 키, {0} = 새 추리 제목. 키가 없으면 "새로운 추리 — {0}")
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	FName DeductionSuccessTitleTextKey = TEXT("NOTEBOOK_DEDUCTION_SUCCESS_TITLE");

	// 조합 성공 시 독백 UI로 띄우는 주인공 대사 (UI.csv 키, 무작위 1개). 결과 칸 표시와 별개
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	TArray<FName> DeductionSuccessMonologueKeys = { TEXT("NOTEBOOK_DEDUCTION_SUCCESS_01"), TEXT("NOTEBOOK_DEDUCTION_SUCCESS_02"), TEXT("NOTEBOOK_DEDUCTION_SUCCESS_03") };

	// 조합 결과 효과음 (Success = 성공음, NoMatch = 실패음, 이미 앎 / 항목 부족은 소리 없음)
	// 수첩이 열리면 게임이 일시정지되므로 UI 사운드로 재생
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Sound")
	TSoftObjectPtr<USoundBase> DeductionSuccessSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/SFX/Deduction/SFX_Deduction_Success.SFX_Deduction_Success")));

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Sound")
	TSoftObjectPtr<USoundBase> DeductionFailSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/SFX/Deduction/SFX_Deduction_Fail.SFX_Deduction_Fail")));

	// 수첩 / 추리 탭을 열었을 때 지금 조합 가능한 추리가 있으면 독백 UI로 띄우는 문구 (UI.csv 키, 없으면 기본 문구)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction")
	FName DeductionHintTextKey = TEXT("NOTEBOOK_DEDUCTION_HINT");

	// ---------- 추리 후보 목록 분류 머리말 ----------

	// 분류별 머리말 (UI.csv 키. 키가 없으면 증거 / 사진 / 증언 / 추리로 표시)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Header")
	TMap<ELCONotebookCategory, FName> DeductionHeaderTextKeys = {
		{ ELCONotebookCategory::Clue,      FName(TEXT("NOTEBOOK_DEDUCTION_HEADER_CLUE")) },
		{ ELCONotebookCategory::Photo,     FName(TEXT("NOTEBOOK_DEDUCTION_HEADER_PHOTO")) },
		{ ELCONotebookCategory::Testimony, FName(TEXT("NOTEBOOK_DEDUCTION_HEADER_TESTIMONY")) },
		{ ELCONotebookCategory::Deduction, FName(TEXT("NOTEBOOK_DEDUCTION_HEADER_DEDUCTION")) }
	};

	// 머리말 글꼴 (비워두면 기본 글꼴)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Header")
	FSlateFontInfo DeductionHeaderFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Header")
	FSlateColor DeductionHeaderColor = FSlateColor(FLinearColor(0.32f, 0.22f, 0.15f, 1.0f));

	// 머리말 여백 (위쪽을 넓게 줘서 분류 사이를 띄움)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Deduction|Header")
	FMargin DeductionHeaderPadding = FMargin(4.0f, 12.0f, 4.0f, 4.0f);

	// ---------- 탭 외형 (텍스처 탭) ----------

	// 선택 안 된 탭 이미지 (비우면 WBP에 지정한 버튼 스타일 그대로 사용)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tab")
	TObjectPtr<UTexture2D> TabNormalTexture;

	// 선택된 탭 이미지 (빨간 끝 탭)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tab")
	TObjectPtr<UTexture2D> TabSelectedTexture;

	// 선택된 탭을 바깥(왼쪽)으로 더 빼는 거리 (음수 = 왼쪽)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tab")
	float SelectedTabOffsetX = -24.f;

	// ---------- 카드형 목록 (증거·사진·추리 탭) ----------

	// 카드 한 장 위젯 (WBP_NotebookCardItem, 비우면 카드 대신 한 줄 목록)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Card")
	TSubclassOf<ULCONotebookListItemWidget> CardItemWidgetClass;

	// 카드로 보여줄 분류
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Card")
	TArray<ELCONotebookCategory> CardCategories = { ELCONotebookCategory::Clue, ELCONotebookCategory::Photo, ELCONotebookCategory::Deduction };

	// 카드 사이 간격
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Card")
	FMargin CardPadding = FMargin(0.f, 0.f, 14.f, 14.f);

	// 사진 없는 항목에 대신 띄울 분류 아이콘 (카드 / 조합 슬롯 공용)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Card")
	TMap<ELCONotebookCategory, TObjectPtr<UTexture2D>> CategoryIcons;

	// 목록 항목 아래 태그 줄 표시 (끄면 태그는 상세 페이지 Txt_DetailMeta에 표시)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Tag")
	bool bShowTagsInList = false;

	// 머리말 오른쪽 점선 (비우면 글자만)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Group")
	FSlateBrush ListHeaderLineBrush;

	// ---------- 상세 본문 페이지 넘김 (스크롤 대신) ----------

	// 수첩 줄 간격 (Txt_DetailDescription 줄 높이와 맞춤)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|DetailPage")
	float DetailLineHeight = 37.87f;

	// 레이아웃 크기를 아직 모를 때 쓰는 한 페이지 줄 수
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|DetailPage", meta = (ClampMin = "1"))
	int32 DetailLinesPerPageFallback = 9;

	// 종이 줄을 본문 글자 기준선(baseline)에서 얼마나 아래로 그을지 (px, 위로 올리려면 음수)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|DetailPage")
	float PaperLineBaselineNudge = 4.f;

	// ---------- 열기 / 닫기 연출 (표지 넘김) ----------

	// 여는 연출 길이 (초, 0 = 연출 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim", meta = (ClampMin = "0.0"))
	float OpenAnimDuration = 0.8f;

	// 닫는 연출 길이 (초, 플레이어가 직접 닫을 때만. 0 = 바로 닫힘)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim", meta = (ClampMin = "0.0"))
	float CloseAnimDuration = 0.45f;

	// 수첩 펼친 크기 (Overlay_Book 크기와 같게)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim")
	FVector2D BookSize = FVector2D(1440.f, 922.f);

	// 다 펼쳤을 때 왼쪽으로 더 보여줄 폭 (책 밖으로 튀어나온 탭 포함)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim", meta = (ClampMin = "0.0"))
	float OpenExtraLeft = 240.f;

	// 표지가 넘어가는 동안 표지 밝기 (1 = 그대로, 낮을수록 넘어갈 때 어두워짐)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CoverFlapMinBrightness = 0.55f;

	// 표지가 세워질수록 세로로 커지는 정도 (원근감, 0 = 없음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Anim", meta = (ClampMin = "0.0"))
	float CoverFlapPerspective = 0.06f;

	// 레이아웃 크기를 아직 모를 때 쓰는 본문 폭
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|DetailPage")
	float DetailTextWidthFallback = 560.f;

	// 조합 탭 설명 줄 높이 (0 = 글꼴에서 자동 계산)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|DetailPage")
	float ResultLineHeight = 0.f;

	// ---------- 바인딩 위젯 ----------

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Tab_Objective;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Tab_Clue;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Tab_Testimony;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Tab_Photo;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Tab_Map;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidgetSwitcher> Switcher_Pages;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_EntryList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_DetailTitle;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Txt_DetailDescription;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Img_DetailImage;

	// 상세 사진 폴라로이드 틀 묶음 (선택, 사진이 없으면 틀까지 숨김)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Overlay_DetailPhoto;

	// 상세 본문 페이지 넘김 (선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HBox_DetailPager;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DetailPrev;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DetailNext;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailPage;

	// 조합 탭 설명 페이지 넘김 (선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HBox_ResultPager;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_ResultPrev;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_ResultNext;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_ResultPage;

	// 상세 페이지 부가 정보 (묶음 머리말 · 태그, 선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DetailMeta;

	// 조합 탭 (선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_Tab_Combine;

	// 선택된 탭 앞면 복사본 (책 앞에 그려짐, 탭 순서대로 7개 자식). 나머지 탭은 책 뒤
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> VerticalBox_TabsFront;

	// 조합 슬롯 카드 사진 (선택, 사진 없는 항목이면 숨김)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DeductionSlot1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DeductionSlot2;

	// 조합 슬롯: 사진 없는 항목용 분류 아이콘 / 채워진 카드 종이 / 빈 슬롯 점선 (전부 선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DeductionSlotIcon1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_DeductionSlotIcon2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_SlotBG1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_SlotBG2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_SlotEmpty1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_SlotEmpty2;

	// 상세 본문 스크롤 (선택, 항목을 바꾸면 맨 위로 이동)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UScrollBox> Scroll_Detail;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_MapAreaList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Img_Map;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_EmptyList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_PageTitle;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_MapAreaName;
	
	// 청사진 위 도면 제목 "HOTEL HOSTIA — 1F PLAN" (층 탭에 따라 바뀜, 층 없는 구역은 숨김)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_MapPlanTitle;

	// 층 버튼 목록 (VerticalBox 권장)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_MapFloorList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_ObjectiveCategoryList;
 
	// Img_Map을 감싸는 SizeBox (이미지 비율 유지용)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USizeBox> SizeBox_Map;
 
	// Img_Map 위에 겹치는 Canvas Panel (마커 배치용)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Canvas_MapMarker;
 
	// 현재 위치 화살표 (Canvas_MapMarker 안, 위쪽을 가리키는 이미지)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_PlayerMarker;
 
	// "현재 위치: 별관 2F"
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_MapCurrentLocation;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_Close;

	// 표지 넘김 연출: 책 전체를 감싸 잘라 보이는 캔버스 / 넘어가는 앞표지
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Canvas_BookClip;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Overlay_Book;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CoverFlap;

	// 배경 어둡게 하는 막 (여닫는 연출에 맞춰 서서히)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Img_Dim;

	// 표지 안쪽 + 왼쪽 페이지 모양 (넘어간 표지가 내려앉는 동안 보임)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Overlay_InnerFlap;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_InnerFlapPage;

	// 줄노트 종이 (본문 줄 맞춤용)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_BookPaper;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_PageRight;

	// 추리 탭 (전부 선택)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_Tab_Deduction;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_DeductionCandidates;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DeductionSlot1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DeductionSlot2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DeductionSlot1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DeductionSlot2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DeductionCombine;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DeductionClear;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DeductionResult;

	// 추리 결과 제목 (선택. 클릭한 항목 제목 / "새로운 추리 — ..." 표시, 없으면 본문 맨 위에 붙임)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_DeductionResultTitle;

	// 추리 결과 / 설명 스크롤 (선택, 문구가 바뀌면 맨 위로 이동)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UScrollBox> Scroll_DeductionResult;

	// 태그 검색창 (선택) - 목록 탭 공용 / 추리 탭
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> Input_EntrySearch;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> Input_DeductionSearch;

	// 키보드 포커스로 지나갈 때 이 시간(초) 이상 같은 항목에 머물면 읽음 처리 (Enter / 클릭은 바로)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Notebook|Keyboard", meta = (ClampMin = "0.0"))
	float FocusReadDelay = 1.0f;

	// 버튼 키보드 포커스 테두리 (선택, 1px. Hidden으로 두면 코드가 켜고 끔. 마우스가 올라가 있으면 숨김)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DetailPrev;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DetailNext;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_ResultPrev;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_ResultNext;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DeductionSlot1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DeductionSlot2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DeductionCombine;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Focus_DeductionClear;

	// 키 안내 동작 이름 (선택. 키캡 [Tab] [Enter] [Esc]는 WBP에 고정, 이름만 현재 언어로)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Tab;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Select;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_KeyHint_Close;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_Keycap_Cancel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> VBox_DetailChecklist;
	UPROPERTY(Config, EditAnywhere, Category = "LCO|Notebook|Checklist")
	FLinearColor ChecklistDoneColor = FLinearColor(0.45f, 0.45f, 0.45f, 1.f);

private:
	void RefreshDetailChecklist(FName ObjectiveKey);
	void RefreshObjectiveTrackingLabels();
	UFUNCTION()
	void HandleTrackedTrackChanged(ELCOObjectiveTrack Track);

	// 입력
	UFUNCTION()
	void HandleNotebookRequested();

	// 탭 버튼
	UFUNCTION()
	void HandleTabObjectiveClicked();

	UFUNCTION()
	void HandleTabClueClicked();

	UFUNCTION()
	void HandleTabTestimonyClicked();

	UFUNCTION()
	void HandleTabPhotoClicked();

	UFUNCTION()
	void HandleTabMapClicked();

	UFUNCTION()
	void HandleTabDeductionClicked();

	UFUNCTION()
	void HandleTabCombineClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleDetailPrevClicked();

	UFUNCTION()
	void HandleDetailNextClicked();

	UFUNCTION()
	void HandleResultPrevClicked();

	UFUNCTION()
	void HandleResultNextClicked();

	// 목록 클릭
	UFUNCTION()
	void HandleEntryClicked(int32 ItemIndex);

	UFUNCTION()
	void HandleMapAreaClicked(int32 ItemIndex);
	
	UFUNCTION()
	void HandleMapFloorClicked(int32 ItemIndex);

	// 방향키로 포커스가 옮겨 왔을 때 (상세가 포커스를 따라감. 조합 후보는 설명만, 칸에 넣기는 Enter)
	UFUNCTION()
	void HandleEntryFocused(int32 ItemIndex);

	UFUNCTION()
	void HandleMapAreaFocused(int32 ItemIndex);

	UFUNCTION()
	void HandleMapFloorFocused(int32 ItemIndex);

	UFUNCTION()
	void HandleDeductionCandidateFocused(int32 ItemIndex);

	// 목록 / 조합 후보에서 포커스가 떠남 → 읽음 대기 취소
	UFUNCTION()
	void HandleReadDwellItemUnfocused(int32 ItemIndex);

	// 테두리 버튼에 마우스가 올라가고 내려갈 때 (포커스 테두리 숨김/다시 표시)
	UFUNCTION()
	void HandleFocusFrameButtonHoverChanged();

	// 추리 탭
	UFUNCTION()
	void HandleDeductionCandidateClicked(int32 ItemIndex);

	UFUNCTION()
	void HandleDeductionSlot1Clicked();

	UFUNCTION()
	void HandleDeductionSlot2Clicked();

	UFUNCTION()
	void HandleDeductionCombineClicked();

	UFUNCTION()
	void HandleDeductionClearClicked();

	// 수첩 내용 변경 (열려 있을 때만 갱신)
	UFUNCTION()
	void HandleNotebookChanged();

	// 태그 검색
	UFUNCTION()
	void HandleSearchTextChanged(const FText& NewText);

	UFUNCTION()
	void HandleEntryTagClicked(FName TagKey);

	// 검색어 변경 (TagKey = 태그 클릭으로 정해진 검색어면 그 태그, 직접 입력이면 None)
	void SetSearchQuery(const FString& NewQuery, FName TagKey, bool bRebuildList);
	// 두 검색창 글자를 SearchQuery에 맞춤 (OnTextChanged 재진입 없이)
	void SyncSearchInputs();
	// 목표 탭에서는 목록 검색창 숨김
	void UpdateSearchInputVisibility();
	// 검색창 안내 문구 (현재 언어)
	void ApplySearchHintText();
	// 현재 검색어로 걸러야 하는 탭인지 (목표 탭은 태그가 없어 제외)
	bool IsSearchAppliedToCurrentTab() const;
	// 검색어가 비었거나, 항목 태그 표시 이름 중 하나가 검색어를 포함하면 true
	bool PassesSearch(const FLCONotebookEntry& Entry) const;

	// 항목 태그 (NotebookTags.csv) / 태그 표시 이름 (Notebook.csv, 현재 언어)
	TArray<FName> GetEntryTagKeys(FName EntryID) const;
	FText GetTagDisplayName(FName TagKey) const;
	// 목록 한 줄에 태그 표시 + 클릭 연결
	void ApplyEntryTags(ULCONotebookListItemWidget* Item, const FLCONotebookEntry& Entry);

	// 쓰임이 끝난 항목인지 (NotebookTags.csv DoneWhen, 목록을 그릴 때마다 = 수첩을 열 때마다 다시 판정)
	//   항목 ID   : 수첩에 그 항목이 있으면 회색 (HasEntry)
	//   ACT:n     : 현재 챕터 "Chapter<k>"의 k >= n 이면 회색 (챕터 없음 = 회색 아님)
	//   EVENT:이름 : 그 대화 EventID를 받은 적이 있으면 회색 (수첩 서브시스템 기록, 세이브됨)
	//   빈 값 / 형식 오류 : 회색 아님 (형식 오류는 경고 로그 1회)
	bool IsEntryDone(const FLCONotebookEntry& Entry) const;

	void RebuildObjectiveCategoryList(const TArray<FLCONotebookEntry>& Objectives);
	void SelectObjectiveCategory(int32 CategoryIndex);
	bool CanStepObjectiveCategory() const;
	UFUNCTION()
	void HandleObjectiveCategoryClicked(int32 CategoryIndex);
	void RebuildEntryList();
	// bMarkRead = false: 상세만 보여 줌 (키보드 포커스로 지나갈 때. 읽음은 머문 시간 뒤에)
	void SelectEntry(int32 ItemIndex, bool bMarkRead = true);
	void MarkEntryReadAt(int32 ItemIndex);
	void ClearDetail();
	void BuildEntryReader();
	bool UsesEntryReader() const;
	void OpenEntryReader(int32 ItemIndex);
	void UpdateReaderPages(bool bForce = false);

	UFUNCTION()
	void ReturnToEntryList();

	UFUNCTION()
	void ShowPreviousReaderPage();

	UFUNCTION()
	void ShowNextReaderPage();

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> EntryReader;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> OriginalEntryDetail;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> RightEntryList;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ReaderTitle;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ReaderMeta;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ReaderPhoto;

	UPROPERTY(Transient)
	TObjectPtr<USizeBox> ReaderPhotoFrame;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ReaderLeftBody;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ReaderRightBody;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ReaderBack;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ReaderPrev;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ReaderNext;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ReaderPageNumber;

	FString ReaderDescription;
	FVector2D ReaderLeftSize = FVector2D::ZeroVector;
	FVector2D ReaderRightSize = FVector2D::ZeroVector;
	int32 ReaderPage = 0;
	bool bEntryReaderOpen = false;

	void RebuildMapAreaList();
	void SelectMapArea(int32 ItemIndex, int32 PreferredFloorIndex = INDEX_NONE);
	void RebuildMapFloorList();
	void SelectMapFloor(int32 FloorIndex);
	void ShowMapImage(UTexture2D* Texture);
	void UpdatePlayerMapMarker();
	void UpdateMapLocationText();
 
	// 플레이어가 있는 구역/층 갱신 (바뀌었으면 true)
	bool RefreshPlayerMapLocation();
	bool GetPlayerMapView(FVector& OutLocation, float& OutYaw) const;
	const FLCONotebookMapArea* GetSelectedMapArea() const;
	const FLCONotebookMapFloor* GetSelectedMapFloor() const;
	static int32 FindDefaultMapFloor(const FLCONotebookMapArea& Area);

	// 지도 탭에 보여줄 구역인지 (UnlockChapterID 전이면 숨김, 그 구역 맵에 와 있으면 표시)
	bool IsMapAreaUnlocked(int32 AreaIndex) const;

	void RebuildDeductionCandidates();
	void RefreshDeductionSlots();
	void RemoveDeductionSlot(int32 SlotIndex);
	void SetDeductionResultText(const FText& InText, const FText& InTitle = FText::GetEmpty());
	FText GetUIText(FName Key) const;
	FText GetUITextOrDefault(FName Key, const FText& DefaultText) const;
	FText GetDeductionHeaderText(ELCONotebookCategory Category) const;

	// 목록 패널에 머리말 1줄 추가 (추리 탭 머리말과 같은 모양)
	void AddListHeader(UPanelWidget* Panel, const FText& HeaderText);
	// GroupID별로 묶이도록 정렬 (같은 묶음 안에서는 원래 순서 유지)
	void SortEntriesByGroup(TArray<FLCONotebookEntry>& InOutEntries) const;
	FText GetEntryGroupHeaderText(FName GroupID) const;

	// 항목 제목 / 본문 (Notebook.csv 번역 우선, 없으면 DataTable 원문)
	FText GetEntryTitle(const FLCONotebookEntry& Entry) const;
	FText GetEntryDescription(const FLCONotebookEntry& Entry) const;

	// 아직 얻지 않은 추리 중 지금 조합 가능한 것이 있는지
	bool HasAvailableDeduction() const;
	// 결과 칸 비우고, 조합 가능하면 힌트 독백
	void ShowDeductionHintOrClear();
	// 조합 가능한 추리가 있으면 독백 UI로 힌트 표시
	void ShowDeductionHintMonologue();

	// 추리 결과 효과음 재생 (bIsUISound = true, 일시정지 중에도 들림)
	void PlayDeductionSound(const TSoftObjectPtr<USoundBase>& Sound);

	// 여닫는 소리 재생 (bIsUISound = true, NotebookSoundMinInterval 안에 다시 요청하면 무시)
	void PlayNotebookSound(const TSoftObjectPtr<USoundBase>& Sound, float VolumeMultiplier = 1.0f);

	// 플레이어가 탭 버튼을 눌렀을 때. 다른 탭이면 소리 + SelectTab
	void SelectTabByPlayer(ELCONotebookTab NewTab);

	// ---------- 키보드 ----------
	// 첫 포커스: 다음 프레임에 (입력 모드 변경이 포커스를 덮어쓰지 않게, 막 만든 항목이 준비된 뒤)
	void FocusInitialNextTick();
	// 현재 탭의 선택된 항목, 없으면 첫 항목. 목록이 비면 수첩 자체 (Tab 전환은 계속 되도록)
	void FocusInitial();
	FTSTicker::FDelegateHandle FocusTickerHandle;

	// 보이는 큰 탭 사이를 순환 (Direction: +1 다음, -1 이전)
	void CycleTab(int32 Direction);

	// 지도 탭에서 층 탭이 2개 이상 보일 때만 true
	bool CanStepMapFloor() const;
	// 층 탭 한 칸 이동 (끝에서 멈춤). 층 항목에 포커스가 있었으면 포커스도 따라감
	void StepMapFloor(int32 Direction);

	// 검색창(목록 / 조합)에 키보드 포커스가 있는지
	void BuildSearchControl(UEditableTextBox* Box, TObjectPtr<UButton>& Button, TObjectPtr<UTextBlock>& Label, TObjectPtr<UImage>& Focus);
	void SetEditingSearch(UEditableTextBox* Box);
	void RefreshSearchLabels();

	UFUNCTION()
	void ActivateEntrySearch();

	UFUNCTION()
	void ActivateDeductionSearch();

	UPROPERTY(Transient)
	TObjectPtr<UButton> EntrySearchButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> DeductionSearchButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EntrySearchLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DeductionSearchLabel;

	UPROPERTY(Transient)
	TObjectPtr<UImage> EntrySearchFocus;

	UPROPERTY(Transient)
	TObjectPtr<UImage> DeductionSearchFocus;

	TWeakObjectPtr<UEditableTextBox> EditingSearchInput;

	// 조합 후보 설명 보여주기 (클릭·포커스 공용, 칸 넣기/빼기는 클릭에서만). bMarkRead = false면 읽음 처리 안 함
	void ShowDeductionCandidateDetail(int32 ItemIndex, bool bMarkRead);
	void MarkDeductionCandidateReadAt(int32 ItemIndex);

	// 키보드 포커스로 지나갈 때 읽음 처리: 같은 항목에 FocusReadDelay초 머물면 (포커스가 떠나면 취소)
	void StartReadDwell(int32 ItemIndex, bool bDeduction);
	void CancelReadDwell();
	FTSTicker::FDelegateHandle ReadDwellTickerHandle;
	int32 ReadDwellIndex = INDEX_NONE;
	bool bReadDwellDeduction = false;

	static bool HasFocusedItem(const TArray<TObjectPtr<ULCONotebookListItemWidget>>& Items);
	static ULCONotebookListItemWidget* PickFocusItem(const TArray<TObjectPtr<ULCONotebookListItemWidget>>& Items, int32 PreferredIndex);

	// 버튼 포커스 테두리: 순서 = 상세◀ / 상세▶ / 결과◀ / 결과▶ / 조합 칸1 / 조합 칸2 / 연결 / 비우기
	UPROPERTY(Transient)
	TObjectPtr<UImage> ReaderBackFocus;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ReaderPrevFocus;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ReaderNextFocus;

	static constexpr int32 NumFocusFrames = 13;
	void GetFocusFrameWidgets(UButton* (&OutButtons)[NumFocusFrames], UImage* (&OutImages)[NumFocusFrames]) const;
	void ApplyFocusFrames();
	bool FocusFrameFocused[NumFocusFrames] = {};

	// 마지막으로 여닫는 소리를 재생한 시각 (FPlatformTime 기준)
	double LastNotebookSoundTime = -1.0e9;

	// 직전에 띄운 성공 독백 인덱스 (다음 성공 때 제외)
	int32 LastSuccessMonologueIndex = INDEX_NONE;

	void UpdatePageTitle();

	// 선택된 탭 강조 (텍스처 교체 + 바깥으로 빼기)
	void RefreshTabVisuals();
	void SetDetailPhotoVisible(bool bVisible);

	// 조합 슬롯 카드 모양 (빈 칸 / 사진 / 분류 아이콘)
	void UpdateDeductionSlotVisual(int32 SlotIndex, const FLCONotebookEntry* Entry);

	// 상세 부가 정보 문구 (묶음 · 태그)
	FText BuildDetailMetaText(const FLCONotebookEntry& Entry) const;

	// 상세 본문을 수첩 줄 단위로 잘라 페이지로 나눔
	void SetDetailText(const FText& InText);
	void ShowDetailPage(int32 PageIndex);
	TArray<FString> WrapTextLines(const FString& Source, float MaxWidth, const FSlateFontInfo& Font) const;
	TArray<FText> PaginateText(const FText& InText, UTextBlock* TextWidget, UScrollBox* Area, float LineHeight, bool& bOutUsedFallback) const;
	void ApplyTextPage(UTextBlock* TextWidget, UWidget* Pager, UButton* PrevButton, UButton* NextButton, UTextBlock* PageLabel, const TArray<FText>& Pages, int32 PageIndex) const;

	// 조합 탭 오른쪽 설명 / 결과도 페이지 넘김
	void SetResultBodyText(const FText& InText);
	void ShowResultPage(int32 PageIndex);
	float GetResultLineHeight() const;

	TArray<FText> DetailPages;
	int32 CurrentDetailPage = 0;
	FText DetailSource;
	bool bDetailNeedsRepaginate = false;

	TArray<FText> ResultPages;
	int32 CurrentResultPage = 0;
	FText ResultSource;
	bool bResultNeedsRepaginate = false;

	// 실제로 그려진 글 높이로 잰 줄 높이 (설정값보다 크면 이 값으로 다시 나눔)
	float DetailMeasuredLineHeight = 0.f;
	float ResultMeasuredLineHeight = 0.f;

	// 페이지를 나눌 때 쓴 본문 영역 높이 (사진 로드 등으로 영역 높이가 바뀌면 다시 나눔)
	float DetailPaginatedAreaHeight = 0.f;
	float ResultPaginatedAreaHeight = 0.f;

	// 지금 페이지 글이 영역을 넘치면 실제 줄 높이로 다시 나눔 (true = 다시 나눴음)
	bool FixPageOverflow(UTextBlock* TextWidget, UScrollBox* Area, const TArray<FText>& Pages, int32 PageIndex, float& InOutMeasuredLineHeight) const;
	void SetPlayerUIMode(bool bEnable);
	void AddDebugEntriesOnce();

	ULCONotebookSubsystem* GetNotebookSubsystem() const;
	static ELCONotebookCategory TabToCategory(ELCONotebookTab Tab);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> EntryItemWidgets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> MapAreaItemWidgets;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> MapFloorItemWidgets;
 
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> ObjectiveCategoryItemWidgets;
	bool bObjectiveSubquestCategory = false;
	bool bObjectiveCategoryFilterActive = false;
	bool bPreferTrackedObjectiveSelection = false;

	int32 SelectedMapFloorIndex = INDEX_NONE;
 
	// 플레이어가 있는 구역/층 (없으면 INDEX_NONE)
	int32 PlayerMapAreaIndex = INDEX_NONE;
	int32 PlayerMapFloorIndex = INDEX_NONE;

	// 현재 탭에 표시 중인 항목 (목록 순서와 동일)
	TArray<FLCONotebookEntry> CurrentEntries;

	// 추리 탭 후보 (목록 순서와 동일)
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCONotebookListItemWidget>> DeductionItemWidgets;

	// 화면에 보이는 후보 (검색 적용 후, DeductionItemWidgets와 인덱스 동일)
	TArray<FLCONotebookEntry> DeductionCandidates;

	// 검색과 상관없는 전체 후보 (슬롯 표시 / 슬롯 정리 기준. 검색으로 가려진 항목도 슬롯에 남음)
	TArray<FLCONotebookEntry> AllDeductionCandidates;

	// 슬롯에 넣은 항목 ID (넣은 순서)
	TArray<FName> SelectedDeductionIDs;

	// 태그 검색어 (두 검색창 공유, 수첩을 닫으면 비움)
	FString SearchQuery;

	// 태그 클릭으로 검색한 경우 그 태그 키 (언어가 바뀌면 새 언어 이름으로 검색어 교체). 직접 입력하면 None
	FName SearchTagKey;

	// 코드에서 검색창 글자를 바꾸는 중 (OnTextChanged 무시)
	bool bSyncingSearchInputs = false;

	// 형식이 잘못된 DoneWhen 경고를 항목당 한 번만 출력
	mutable TSet<FName> WarnedInvalidDoneWhenIDs;

	ELCONotebookTab CurrentTab = ELCONotebookTab::Objective;
	int32 SelectedEntryIndex = INDEX_NONE;
	int32 SelectedMapAreaIndex = INDEX_NONE;

	// 목록 갱신 중 읽음 처리로 인한 재귀 갱신 방지
	bool bIsRefreshing = false;
	bool bDebugEntriesAdded = false;

	// ---------- 표지 넘김 연출 ----------
	enum class EBookAnimState : uint8 { None, Opening, Closing };
	EBookAnimState BookAnimState = EBookAnimState::None;

	// 0 = 닫힌 책, 1 = 다 펼침
	float BookOpenAlpha = 1.f;

	FText GetMapAreaDisplayName(const FText& AreaName) const;
	// 도면 제목 갱신 (Floor가 nullptr이면 숨김)
	void UpdateMapPlanTitle(const FLCONotebookMapArea& Area, const FLCONotebookMapFloor* Floor);
	FText GetTabLabelText(ELCONotebookTab Tab) const;

	bool HasBookAnim() const;
	void StartOpenAnim();
	void TickBookAnim(float DeltaTime);
	void ApplyBookAnimPose(float OpenAlpha);

	// ---------- 본문 줄 맞춤 ----------
	float AppliedPaperLineOffset = -1.f;
	float AppliedPaperLineSpacing = -1.f;
	void UpdatePaperLineAlignment();
};
