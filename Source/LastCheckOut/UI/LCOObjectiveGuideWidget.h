#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Text/TextLayout.h"
#include "LCOObjectiveGuideWidget.generated.h"

class ALCOWaypointMarker;
class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UInputAction;
class UTextBlock;
class UVerticalBox;
class UWidget;

// 조작키 안내 한 줄
USTRUCT(BlueprintType)
struct FLCOControlHintEntry
{
	GENERATED_BODY()

	// 기능 이름 (UI.csv 키, 예: KEYBIND_SPRINT). UI.csv에 없으면 키 이름만 표시
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ControlHint")
	FName LabelKey;

	// 표시할 키 (IA / IMC의 Player Mappable Key Settings Name). 여러 개면 순서대로 이어서 표시 (예: 이동 = W A S D)
	// 키 설정 화면에서 바꾼 키가 그대로 반영됨
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ControlHint")
	TArray<FName> MappingNames;

	// 이 입력이 한 번 들어오면 줄이 흐려짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ControlHint")
	TSoftObjectPtr<UInputAction> Action;
};

/**
 * 이정표 UI (도착 직후 튜토리얼)
 * - 좌측 상단: 목표 라벨 + 목표 문구 (맵이 바뀔 때까지 유지)
 * - 화면 마커: ALCOWaypointMarker 위치 위 아이콘, 화면 밖이면 가장자리 화살표. 가까워지면 사라짐
 * - 우측 하단: 조작키 안내. 한 번 한 조작은 흐려지고, 목표가 달성될 때 같이 사라짐 (달성 조건이 없으면 맵이 바뀔 때까지 유지)
 * - 대화 / 수첩 / 장소 자막 등 다른 UI가 열려 있으면 전체를 숨기고 닫히면 다시 표시
 *
 * 위젯 구성은 C++에서 만든다 (WBP는 Class Defaults 조정용, 디자이너는 비워 둬도 됨)
 * 생성 / 제거는 ULCOObjectiveGuideSubsystem이 처리
 */
UCLASS()
class LASTCHECKOUT_API ULCOObjectiveGuideWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULCOObjectiveGuideWidget(const FObjectInitializer& ObjectInitializer);

	// 표시 시작 (서브시스템이 호출). Marker가 없으면 목표 문구 기본값만 표시
	void StartGuide(ALCOWaypointMarker* InMarker);

	// 다른 UI 때문에 숨겨야 하는지 (서브시스템이 매 프레임 알려 줌)
	void SetSuppressed(bool bInSuppressed);

	// 언어 / 키 설정이 바뀌었을 때 글자 다시 채우기
	void RefreshTexts();

	// 목표 달성 (마커의 CompleteWhenHasItem 획득). 다른 UI에 가려져 있으면 다시 보일 때 취소선 → 페이드 아웃
	void CompleteObjective();

	// 달성 연출까지 끝나 완전히 사라졌는지
	bool IsFinished() const { return bFinished; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ---------- 목표 문구 (좌측 상단) ----------

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FName ObjectiveLabelKey = TEXT("OBJECTIVE_LABEL");

	// 마커에 목표 문구 키가 없을 때 사용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FName DefaultObjectiveTextKey = TEXT("OBJECTIVE_C1_ENTER_HOTEL");

	// 화면 좌측 상단 기준 위치 (px, 1920x1080 기준 UI 단위)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FVector2D ObjectivePosition = FVector2D(60.f, 60.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateFontInfo ObjectiveLabelFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateColor ObjectiveLabelColor = FSlateColor(FLinearColor(0.78f, 0.68f, 0.48f, 1.f));

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateFontInfo ObjectiveTextFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateColor ObjectiveTextColor = FSlateColor(FLinearColor(0.95f, 0.95f, 0.92f, 1.f));

	// 처음 나타날 때 페이드 인 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective", meta = (ClampMin = "0.0", Units = "s"))
	float ObjectiveFadeInTime = 0.6f;

	// ---------- 목표 달성 연출 ----------

	// 달성 시 목표 문구 색
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete")
	FSlateColor CompletedTextColor = FSlateColor(FLinearColor(0.55f, 0.55f, 0.52f, 1.f));

	// 취소선 색 / 두께
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete")
	FLinearColor StrikeColor = FLinearColor(0.85f, 0.85f, 0.8f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete", meta = (ClampMin = "1.0"))
	float StrikeThickness = 2.f;

	// 취소선이 왼쪽에서 오른쪽으로 그어지는 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete", meta = (ClampMin = "0.0", Units = "s"))
	float CompleteStrikeTime = 0.35f;

	// 취소선이 다 그어진 뒤 유지 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete", meta = (ClampMin = "0.0", Units = "s"))
	float CompleteHoldTime = 0.8f;

	// 전체가 사라지는 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Complete", meta = (ClampMin = "0.0", Units = "s"))
	float CompleteFadeOutTime = 0.8f;

	// ---------- 화면 마커 ----------

	// 지점이 화면 안에 있을 때 아이콘. 이미지를 비우면 단색 사각형을 45도 돌려 마름모로 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	FSlateBrush MarkerIconBrush;

	// 지점이 화면 밖일 때 가장자리 화살표. 이미지는 오른쪽(→)을 가리키게 만들 것. 비우면 길쭉한 마름모로 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	FSlateBrush MarkerArrowBrush;

	// 이미지를 비웠을 때 쓰는 임시 도형을 45도 돌릴지 (이미지를 넣었으면 끄기)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	bool bRotatePlaceholderIcon = true;

	// 아이콘 아래에 남은 거리(m) 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	bool bShowMarkerDistance = true;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	FSlateFontInfo MarkerDistanceFont;

	// 화면 가장자리에서 화살표까지 여백 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0"))
	float EdgeMargin = 60.f;

	// 플레이어가 이 거리 안으로 들어오면 마커가 완전히 사라짐 (cm)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0", Units = "cm"))
	float MarkerHideDistance = 500.f;

	// HideDistance + 이 거리부터 서서히 흐려지기 시작 (cm)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "1.0", Units = "cm"))
	float MarkerFadeRange = 300.f;

	// ---------- 조작키 안내 (우측 하단) ----------

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	TArray<FLCOControlHintEntry> ControlHints;

	// 화면 우측 하단 기준 여백 (X = 오른쪽 여백, Y = 아래쪽 여백). 기본값은 직감 횟수 패널(아래쪽 약 145px까지) 위
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FVector2D ControlsMargin = FVector2D(60.f, 170.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateFontInfo ControlsLabelFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateFontInfo ControlsKeyFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateColor ControlsLabelColor = FSlateColor(FLinearColor(0.95f, 0.95f, 0.92f, 1.f));

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateColor ControlsKeyColor = FSlateColor(FLinearColor(0.78f, 0.68f, 0.48f, 1.f));

	// 한 번 한 조작 줄의 투명도. 1이면 흐려지지 않음
	// 안내 자체는 목표가 달성될 때(달성 연출) 또는 맵이 바뀔 때까지 계속 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DoneRowOpacity = 0.3f;

	// 입력 값이 이 크기를 넘으면 조작한 것으로 봄
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls", meta = (ClampMin = "0.0"))
	float ActionDoneThreshold = 0.1f;

	// ---------- 공통 ----------

	// 다른 UI가 열리고 닫힐 때 숨김 / 다시 표시 페이드 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide", meta = (ClampMin = "0.0", Units = "s"))
	float SuppressFadeTime = 0.15f;

private:
	struct FHintRow
	{
		TObjectPtr<UWidget> Row = nullptr;
		TObjectPtr<UTextBlock> LabelText = nullptr;
		TObjectPtr<UTextBlock> KeyText = nullptr;
		TObjectPtr<UInputAction> Action = nullptr;
		bool bDone = false;
	};

	void BuildWidgetTree();
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FSlateColor& Color, ETextJustify::Type Justify);

	void UpdateMarker(float InDeltaTime);
	void UpdateControls(float InDeltaTime);

	// 달성 연출 진행. 연출 중 전체 투명도(1 → 0) 반환
	float UpdateComplete(float InDeltaTime);
	void SetMarkerMode(bool bOnScreen, const FVector2D& Position, float AngleDegrees, float Opacity, float DistanceMeters);

	FText GetUIText(FName Key) const;
	FText BuildKeyText(const FLCOControlHintEntry& Entry) const;
	float GetActionMagnitude(UInputAction* Action) const;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ObjectiveBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ObjectiveLabelText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ObjectiveText;

	UPROPERTY(Transient)
	TObjectPtr<UImage> StrikeLine;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MarkerLayer;

	UPROPERTY(Transient)
	TObjectPtr<UImage> MarkerIcon;

	UPROPERTY(Transient)
	TObjectPtr<UImage> MarkerArrow;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MarkerDistanceText;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ControlsBox;

	// FHintRow 안의 위젯을 GC에서 지키기 위한 목록
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> HintRowObjects;

	TArray<FHintRow> HintRows;

	TWeakObjectPtr<ALCOWaypointMarker> Marker;

	bool bStarted = false;
	bool bSuppressed = false;
	bool bWasSuppressedLastFrame = true;
	float SuppressAlpha = 0.f;
	float ObjectiveAlpha = 0.f;

	bool bCompletePending = false;
	bool bCompleting = false;
	bool bFinished = false;
	float CompleteElapsed = 0.f;

	// 조작키 안내를 쓰지 않는 상태 (줄이 없거나 마커에서 끔)
	bool bControlsDisabled = false;
};
