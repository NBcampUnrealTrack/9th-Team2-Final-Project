#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "Widgets/SLeafWidget.h"
#include "LCOGamepadGlyph.generated.h"

class UWidgetTree;
class UTextBlock;

// Slate 화면(SNew로 만든 UI)용 패드 버튼 그림
class LASTCHECKOUT_API SLCOPadGlyph : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLCOPadGlyph) : _Size(24.f), _Tint(FLinearColor::White) {}
		SLATE_ATTRIBUTE(FKey, Key)
		SLATE_ARGUMENT(float, Size)
		SLATE_ATTRIBUTE(FSlateColor, Tint)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<FKey> Key;
	float GlyphSize = 24.f;
	TAttribute<FSlateColor> Tint;
};

/**
 * 패드 버튼 그림 (설정 → 조작 → 패드의 패드 종류에 맞춰 Xbox / PlayStation / Nintendo 모양)
 * - 48 x 48 단위로 그린 뒤 위젯 크기에 맞춰 확대 (선 그림, 게임 UI 톤)
 * - 버튼 위치(FKey)는 같고 글자 / 기호만 패드 종류마다 다름
 */
UCLASS()
class LASTCHECKOUT_API ULCOGamepadGlyph : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetKey(const FKey& InKey) { Key = InKey; }
	const FKey& GetKey() const { return Key; }
	void SetTint(const FLinearColor& InTint) { Tint = InTint; }

	// 그림이 있는 패드 버튼인지
	static bool HasGlyph(const FKey& InKey);

	// GetGamepadButtonLabel 글자에 해당하는 패드 버튼 찾기 (글자로만 키를 받는 곳에서 그림으로 바꿀 때)
	static bool FindKeyForLabel(const FText& Label, FKey& OutKey);

	// Size x Size 크기 상자에 담은 그림 위젯 (Tree 안에 만듦). OutGlyph로 그림 위젯도 돌려줌
	static UWidget* Create(UWidgetTree* Tree, const FKey& InKey, float Size, const FLinearColor& InTint = FLinearColor::White, ULCOGamepadGlyph** OutGlyph = nullptr);

	// 패드 글자("A", "LB/RB", "D-pad ←", "A · B")를 버튼 목록으로. 하나라도 그림이 없으면 false
	static bool ParseLabel(const FText& Label, TArray<FKey>& OutKeys);

	// 지금 이 글자를 그림으로 보여주는 상황인지 (패드 모드 + 그림으로 바꿀 수 있는 글자)
	static bool IsShowingGlyph(const UObject* Context, const FText& Label);

	// 키캡 글자 상자를 패드 모드일 때 그림으로 바꿈 (SetText 뒤에 호출). 바로 바깥 키캡 테두리는 숨김
	static void SyncTextBlock(UTextBlock* Text, float SizeScale = 2.1f);

	// 문장 속 키 ("[{0}] 다음", "{0}을 놓아 확정"): 글자 상자에 Pattern({0}=키) 문장을 넣고, 패드 모드면 {0} 자리를 그림으로 바꿔 한 줄로 보여줌
	static void SyncTextWithKey(UTextBlock* Text, const FText& Pattern, const FText& KeyLabel, float SizeScale = 2.f);

	// 위 두 함수로 그림이 켜진 글자 상자의 보이기 / 투명도·이동을 그림 줄에도 똑같이 (글자 상자를 직접 껐다 켜는 곳에서 사용)
	static void SetKeyTextVisibility(UTextBlock* Text, ESlateVisibility Visibility);
	static void MirrorRenderState(UTextBlock* Text);

	// 위젯 안 이름에 Keycap / KeyCap 이 들어간 글자 상자 전부 SyncTextBlock
	static void SyncTextBlocks(UUserWidget* Owner, float SizeScale = 2.1f);

	// Slate용: 키보드면 글자, 패드면 그림 (Label은 매 프레임 다시 읽음)
	static TSharedRef<SWidget> MakeSlateKeyLabel(const UObject* Context, TAttribute<FText> Label, const FSlateFontInfo& Font,
		const FSlateColor& Color, float SizeScale = 2.1f);

	// Slate용 키캡: 테두리 + 글자. 패드 모드면 테두리 없이 그림
	static TSharedRef<SWidget> MakeSlateKeycap(const UObject* Context, TAttribute<FText> Label, const FSlateFontInfo& Font,
		const FSlateColor& Color, const FSlateBrush* Brush, const FMargin& Padding, float SizeScale = 2.1f);

	// 그림 한 개 그리기 (UMG / Slate 공용)
	static int32 PaintKey(const FKey& InKey, const FLinearColor& InTint, const FGeometry& AllottedGeometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FKey Key;
	FLinearColor Tint = FLinearColor::White;
};
