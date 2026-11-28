#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"

class UWidget;
class UBorder;
class UTextBlock;
class FWidgetPath;

/**
 * 설정창 키보드 조작 공용 도구
 *  - 줄(Row) 규칙: 이름이 "Row"로 끝나는 Border = 한 줄 (예: LookSensitivityRow, KeyBindingRow, LanguageRow)
 *  - 조작 위젯: 버튼 / 슬라이더 / 체크박스 / 콤보 / 키 선택 칸 / 스핀박스
 */
namespace LCOSettingsNav
{
	// 보이는 조작 위젯을 위젯 순서(위 → 아래)대로 모음. 안쪽 UserWidget(키 설정 줄 등)까지 찾음
	void CollectFocusableWidgets(UWidget* Root, TArray<UWidget*>& OutWidgets);

	// 보이는 줄 Border를 모음. bIntoUserWidgets = 안쪽 UserWidget(키 설정 줄 등)까지
	void CollectRowBorders(UWidget* Root, bool bIntoUserWidgets, TArray<UBorder*>& OutRows);

	// 위젯을 감싼 줄 Border (부모로 올라가며 찾음. UserWidget 경계도 넘음). 없으면 nullptr
	UBorder* FindRowBorder(UWidget* Widget);

	// 후보 중 새 포커스 경로에 들어 있는 위젯 (없으면 nullptr)
	UWidget* FindFocusedWidget(const TArray<UWidget*>& Candidates, const FWidgetPath& NewWidgetPath);

	// 위젯 안 첫 TextBlock (줄 / 버튼의 항목 이름)
	UTextBlock* FindFirstTextBlock(UWidget* Root);
}

/**
 * 줄 강조 (포커스가 들어 있는 줄 + 마우스가 올라간 줄)
 *  - 줄 Border: 1px 밝은 테두리(#D8D4CC 0.6) + 옅은 배경(0.05), 항목 이름 #D8D4CC
 *  - 버튼(하단 [기본값으로][취소][적용] 등, 줄 밖): 항목 이름 색만 (테두리는 기존 Img_Focus_*)
 *  - 원래 모양을 기억했다가 강조가 끝나면 되돌림. Tick 없이 포커스 변경 / 마우스 이동 때만 갱신
 */
class FLCOSettingsRowHighlight
{
public:
	void SetFocused(UWidget* Target);
	void SetHovered(UWidget* Target);
	void ClearAll();

	// 포커스 / 호버 위젯 → 강조 대상 (감싼 줄 Border, 줄 밖 버튼은 버튼 자체, 그 밖은 nullptr)
	static UWidget* ResolveTarget(UWidget* Widget, bool bAllowButtons);

private:
	struct FSavedLook
	{
		FSlateBrush Brush;
		FLinearColor BrushColor = FLinearColor::White;
		TWeakObjectPtr<UTextBlock> Label;
		FSlateColor LabelColor;
	};

	void Refresh(UWidget* Target);
	void Apply(UWidget* Target, bool bHighlight);

	TWeakObjectPtr<UWidget> FocusedTarget;
	TWeakObjectPtr<UWidget> HoveredTarget;
	TMap<TWeakObjectPtr<UWidget>, FSavedLook> SavedLooks;
};
