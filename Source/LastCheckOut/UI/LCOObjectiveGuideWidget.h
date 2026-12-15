#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Text/TextLayout.h"
#include "LCOObjectiveGuideWidget.generated.h"

class ALCOWaypointMarker;
class UBorder;
class UCanvasPanel;
class UCanvasPanelSlot;
class UGridPanel;
class UHorizontalBox;
class UImage;
class UInputAction;
class USoundBase;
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
 * - 좌측 상단 패널: 목표 라벨 + ◆ 목표 문구 + 목표 지점까지 거리 (맵이 바뀔 때까지 유지)
 * - 화면 마커: ALCOWaypointMarker 위치 위 금색 ◆ + 거리, 화면 밖이면 가장자리 화살표. 가까워지면 사라짐
 * - 우측 중단 패널: 조작키 안내 (키캡 + 기능 이름). 한 번 한 조작은 흐려지고, 목표가 달성될 때 같이 사라짐
 *   (우측 하단은 방송용 캠 자리라 비워 둠)
 * - 패널은 이미지 에셋 없이 둥근 상자 브러시(반투명 배경 + 얇은 테두리). 색 / 투명도 / 테두리 / 둥글기 / 위치는 Class Defaults에서 조절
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
	// bFirstInMap: 맵 도착(로딩) 후 처음 뜨는 목표 → 갱신 소리를 FirstObjectiveSoundDelay만큼 늦게
	void StartGuide(ALCOWaypointMarker* InMarker, bool bFirstInMap = false, FName InObjectiveKey = NAME_None);

	// Retarget the current objective without restarting its appearance or sound.
	void SetMarkerTarget(ALCOWaypointMarker* InMarker);

	// 다른 UI 때문에 숨겨야 하는지 (서브시스템이 매 프레임 알려 줌)
	void SetSuppressed(bool bInSuppressed);

	// 조작키 패널만 잠깐 숨김 (카메라 사진 팝업이 같은 자리에 떠 있는 동안). 목표 패널 / 마커는 그대로
	void SetControlsOccluded(bool bInOccluded) { bControlsOccluded = bInOccluded; }

	// 언어 / 키 설정이 바뀌었을 때 글자 다시 채우기
	void RefreshTexts();

	// 목표 달성 (마커의 달성 조건 충족). 다른 UI에 가려져 있으면 다시 보일 때 취소선 → 페이드 아웃
	void CompleteObjective();

	// 달성 연출까지 끝나 완전히 사라졌는지
	bool IsFinished() const { return bFinished; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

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
	FSlateColor ObjectiveTextColor = FSlateColor(FLinearColor(0.88f, 0.84f, 0.76f, 1.f));

	// 처음 나타날 때 페이드 인 시간
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective", meta = (ClampMin = "0.0", Units = "s"))
	float ObjectiveFadeInTime = 0.6f;


	// 목표 문구 아래 줄에 목표 지점까지 거리(예: 12m) 표시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	bool bShowObjectiveDistance = true;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateFontInfo ObjectiveDistanceFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FSlateColor ObjectiveDistanceColor = FSlateColor(FLinearColor(0.78f, 0.72f, 0.6f, 1.f));

	// 목표 패널 안쪽 여백 (왼, 위, 오른, 아래)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Objective")
	FMargin ObjectivePanelPadding = FMargin(14.f, 10.f, 20.f, 11.f);

	// ---------- 목표 갱신 소리 ----------

	// 목표 문구가 실제로 보이기 시작할 때 한 번 (다른 UI에 가려져 있으면 다시 보일 때). 비우면 소리 없음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Sound")
	TSoftObjectPtr<USoundBase> ObjectiveAppearSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Sound", meta = (ClampMin = "0.0"))
	float ObjectiveAppearVolume = 1.f;

	// 맵 도착 후 첫 목표만 소리를 늦춤 (로딩 소리가 줄어드는 동안 겹치지 않게). 보이는 동안만 셈
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FirstObjectiveSoundDelay = 0.8f;

	// ---------- 패널 공통 스타일 (목표 / 조작키 안내) ----------

	// 패널 배경 (검정 계열 반투명, A = 투명도)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Panel")
	FLinearColor PanelColor = FLinearColor(0.015f, 0.013f, 0.011f, 0.57f);

	// 패널 테두리 색. A 값은 쓰이지 않고 테두리 투명도는 PanelColor의 A(배경 투명도)를 따름 (위젯을 숨길 때 테두리도 같이 사라지게)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Panel")
	FLinearColor PanelBorderColor = FLinearColor(0.36f, 0.33f, 0.28f, 1.f);

	// 패널 테두리 두께 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Panel", meta = (ClampMin = "0.0"))
	float PanelBorderWidth = 1.f;

	// 패널 모서리 둥글기 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Panel", meta = (ClampMin = "0.0"))
	float PanelCornerRadius = 2.f;

	// 강조색 (목표 옆 선, 화면 마커, 가장자리 화살표)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Panel")
	FLinearColor AccentColor = FLinearColor(0.95f, 0.76f, 0.36f, 1.f);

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

	// 지점이 화면 안에 있을 때 아이콘. 이미지를 비우면 금색(AccentColor) 사각형을 45도 돌려 ◆로 표시 (어두운 테두리로 밝은 배경에서도 보이게)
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

	// 임시 ◆ / 화살표의 어두운 테두리 (밝은 배경 대비용). 이미지를 넣으면 이미지 브러시 설정을 따름. 테두리 A 값은 AccentColor의 A를 따름
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker")
	FLinearColor MarkerOutlineColor = FLinearColor(0.02f, 0.02f, 0.02f, 0.85f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0"))
	float MarkerOutlineWidth = 1.5f;

	// 화면 가장자리에서 화살표까지 여백 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0"))
	float EdgeMargin = 60.f;

	// 화면 밖 목표를 가리킬 때 화살표를 가장자리에서 이만큼(화면 중심~가장자리 거리 비율) 더 안쪽에 둠
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float EdgeInsetFraction = 0.2f;

	// 마커가 화면 안 ↔ 가장자리로 옮겨갈 때 따라가는 속도 (클수록 빠름)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "1.0"))
	float MarkerFollowSpeed = 12.f;

	// 코드로 그리는 마커 크기 (◆ 중심~꼭짓점, px). 이미지(MarkerIconBrush)를 넣으면 이미지 사용
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "4.0"))
	float MarkerDrawSize = 22.f;

	// 플레이어가 이 거리 안으로 들어오면 마커가 완전히 사라짐 (cm)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "0.0", Units = "cm"))
	float MarkerHideDistance = 500.f;

	// HideDistance + 이 거리부터 서서히 흐려지기 시작 (cm)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Marker", meta = (ClampMin = "1.0", Units = "cm"))
	float MarkerFadeRange = 300.f;

	// ---------- 조작키 안내 (우측 중단) ----------

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	TArray<FLCOControlHintEntry> ControlHints;

	// 화면 오른쪽 세로 중앙 기준 위치 (X = 오른쪽 여백, Y = 세로 중앙에서 아래로 이동량, 음수면 위로)
	// 우측 하단은 방송용 캠 자리라 비워 둠
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FVector2D ControlsCenterOffset = FVector2D(40.f, 0.f);

	// 조작키 패널 안쪽 여백
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FMargin ControlsPanelPadding = FMargin(14.f, 7.f, 14.f, 7.f);

	// 줄 사이 간격 (위아래 각각, px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls", meta = (ClampMin = "0.0"))
	float ControlsRowSpacing = 4.f;

	// 키캡 열과 기능 이름 사이 간격 (px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls", meta = (ClampMin = "0.0"))
	float KeyLabelSpacing = 16.f;

	// ---------- 키캡 ----------

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap")
	FLinearColor KeycapColor = FLinearColor(0.027f, 0.023f, 0.019f, 0.76f);

	// 키캡 테두리 색. A 값은 쓰이지 않고 KeycapColor의 A를 따름
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap")
	FLinearColor KeycapBorderColor = FLinearColor(0.42f, 0.39f, 0.34f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap", meta = (ClampMin = "0.0"))
	float KeycapBorderWidth = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap", meta = (ClampMin = "0.0"))
	float KeycapCornerRadius = 1.f;

	// 키캡 안쪽 여백 (글자 둘레)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap")
	FMargin KeycapPadding = FMargin(7.f, 1.f);

	// 키캡 최소 너비 (한 글자 키도 정사각형에 가깝게, px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap", meta = (ClampMin = "0.0"))
	float KeycapMinWidth = 22.f;

	// 키캡 사이 간격 (이동 W A S D, px)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Keycap", meta = (ClampMin = "0.0"))
	float KeycapSpacing = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateFontInfo ControlsLabelFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateFontInfo ControlsKeyFont;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|Guide|Controls")
	FSlateColor ControlsLabelColor = FSlateColor(FLinearColor(0.88f, 0.84f, 0.76f, 1.f));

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
		// 키캡 묶음 (키 설정이 바뀌면 다시 채움)
		TObjectPtr<UHorizontalBox> KeysBox = nullptr;
		TObjectPtr<UTextBlock> LabelText = nullptr;
		TObjectPtr<UInputAction> Action = nullptr;
		bool bDone = false;
	};

	void BuildWidgetTree();
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FSlateColor& Color, ETextJustify::Type Justify);

	// 둥근 상자 브러시 (반투명 배경 + 테두리)
	static FSlateBrush MakeRoundedBrush(const FLinearColor& FillColor, const FLinearColor& OutlineColor, float OutlineWidth, float CornerRadius);

	// 한 줄의 키캡을 현재 키 설정으로 다시 채움
	void RebuildKeycaps(FHintRow& Row, const TArray<FString>& KeyNames);

	void UpdateMarker(float InDeltaTime);
	void UpdateControls(float InDeltaTime);
	bool HasFinishedControlTutorial() const;

	// 목표 패널의 거리 줄 (음수면 숨김)
	void SetObjectiveDistance(float DistanceMeters);

	// 달성 연출 진행. 연출 중 전체 투명도(1 → 0) 반환
	float UpdateComplete(float InDeltaTime);
	void SetMarkerMode(bool bOnScreen, const FVector2D& Position, float AngleDegrees, float Opacity, float DistanceMeters);

	FText GetUIText(FName Key) const;
	TArray<FString> BuildKeyNames(const FLCOControlHintEntry& Entry) const;
	float GetActionMagnitude(UInputAction* Action) const;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	// 목표 패널 (배경 + 테두리). 처음 나타날 때 페이드 인
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ObjectivePanel;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ObjectiveBox;

	UPROPERTY(Transient)
	TObjectPtr<UImage> ObjectiveAccent;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ObjectiveDistanceText;

	// 조작키 패널 (배경 + 테두리)
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ControlsPanel;

	// 키캡 열 / 기능 이름 열 (열 너비가 맞춰지도록 그리드)
	UPROPERTY(Transient)
	TObjectPtr<UGridPanel> ControlsGrid;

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

	// FHintRow 안의 위젯을 GC에서 지키기 위한 목록
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> HintRowObjects;

	TArray<FHintRow> HintRows;

	TWeakObjectPtr<ALCOWaypointMarker> Marker;

	// 마커 표시 상태 (부드럽게 따라가기 + 코드 그리기용)
	FVector2D MarkerDisplayPos = FVector2D::ZeroVector;
	float MarkerDisplayAngle = 0.f;
	float MarkerArrowAlpha = 0.f;
	float MarkerPaintOpacity = 0.f;
	float MarkerPulseTime = 0.f;
	bool bMarkerHasDisplayPos = false;
	FName ExplicitObjectiveKey;

	bool bStarted = false;
	bool bSuppressed = false;
	bool bWasSuppressedLastFrame = true;
	float SuppressAlpha = 0.f;
	float ObjectiveAlpha = 0.f;

	bool bCompletePending = false;
	bool bCompleting = false;
	bool bFinished = false;
	float CompleteElapsed = 0.f;

	// 목표 갱신 소리 대기 (StartGuide에서 켜고, 보이는 동안 지연 시간을 센 뒤 한 번 재생)
	void UpdateAppearSound(float InDeltaTime);
	bool bAppearSoundPending = false;
	float AppearSoundDelayRemaining = 0.f;

	// 조작키 안내를 쓰지 않는 상태 (줄이 없거나 마커에서 끔)
	bool bControlsDisabled = false;

	// 사진 팝업 등에 가려 조작키 패널만 숨기는 중 / 그 페이드 값 (1 = 보임)
	bool bControlsOccluded = false;
	float ControlsOccludeAlpha = 1.f;
};
