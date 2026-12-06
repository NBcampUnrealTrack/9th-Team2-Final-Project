#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/NavigationConfig.h"

/**
 * 게임 전체 UI 키보드 이동 설정 (ULCOGameInstance::Init에서 등록, Shutdown에서 원래대로)
 *  - 방향키(엔진 기본) + W/A/S/D = 위/왼쪽/아래/오른쪽
 *  - WASD는 고정 (설정에서 이동 키를 바꿔도 UI는 WASD + 방향키)
 *  - 글자 입력 칸(수첩 검색창 등)에 포커스가 있을 때와 Ctrl/Alt를 누른 WASD는 이동으로 쓰지 않음
 *    (글자 입력 칸은 글자 키를 직접 처리하지 않아서, 막지 않으면 w/a/s/d를 칠 때 포커스가 빠짐)
 */
class LASTCHECKOUT_API FLCONavigationConfig : public FNavigationConfig
{
public:
	FLCONavigationConfig();

	static void SetInteractAcceptKey(const FKey& Key);
	virtual EUINavigationAction GetNavigationActionFromKey(const FKeyEvent& InKeyEvent) const override;

	virtual EUINavigation GetNavigationDirectionFromKey(const FKeyEvent& InKeyEvent) const override;

private:
	static FKey InteractAcceptKey;
	static bool IsWASDKey(const FKey& Key);
	static bool IsTextInputFocused(uint32 UserIndex);
};
