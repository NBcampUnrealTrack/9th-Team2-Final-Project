#pragma once

#include "CoreMinimal.h"
#include "Templates/Casts.h"
#include "Templates/SubclassOf.h"

class APlayerController;
class UUserWidget;
class UWidget;

/**
 * HUD 안의 위젯 찾기 공용 함수
 * - 알림 / 상호작용 문구 / 스태미나 바가 BP에서 만든 HUD(WBP) 안에 들어 있어서, 여러 서브시스템이 같은 검색을 각자 하던 것을 모음
 * - HUD는 위젯 블루프린트 에셋 이름으로 찾음 (예: WBP_HUD). 화면에 뜬 위젯 인스턴스 이름(WBP_HUD_C_0)이 아니라 클래스 이름 기준
 * - 지정한 HUD에서 못 찾으면 플레이어가 가진 모든 위젯에서 다시 찾음 → HUD 에셋 이름을 바꿔도 동작은 유지
 */
namespace LCOUIWidgetLookup
{
	// 위젯의 블루프린트 에셋 이름이 AssetName과 같은지 (클래스 이름 끝의 "_C" 제외하고 비교)
	LASTCHECKOUT_API bool IsWidgetAsset(const UUserWidget* Widget, FName AssetName);

	// PlayerController가 가진 위젯 중 ChildName 이름의 하위 위젯을 찾음
	// PreferredHudAssetName이 있으면 그 HUD를 먼저 보고, 없으면 전체에서 찾음
	LASTCHECKOUT_API UWidget* FindChildInPlayerWidgets(APlayerController* PlayerController, FName PreferredHudAssetName, FName ChildName);

	// PlayerController가 가진 위젯 중 WidgetClass의 첫 위젯 (HUD 안에 들어 있는 것 포함)
	LASTCHECKOUT_API UUserWidget* FindFirstPlayerWidgetOfClass(APlayerController* PlayerController, TSubclassOf<UUserWidget> WidgetClass);

	template <typename T>
	T* FindChildInPlayerWidgets(APlayerController* PlayerController, FName PreferredHudAssetName, FName ChildName)
	{
		return Cast<T>(FindChildInPlayerWidgets(PlayerController, PreferredHudAssetName, ChildName));
	}
}
