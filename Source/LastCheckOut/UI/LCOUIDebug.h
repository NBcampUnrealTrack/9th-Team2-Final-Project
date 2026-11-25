#pragma once

#include "CoreMinimal.h"

// ============================================================================
// UI 포커스 / 닫기 경로 확인용 임시 로그 (전용 카테고리 LogLCOUIDebug)
// 확인이 끝나면: 이 파일 + LCOUIDebug.cpp 삭제, "LCO_UI_DEBUG" 로 검색되는 호출 줄과 include 삭제
// ============================================================================

DECLARE_LOG_CATEGORY_EXTERN(LogLCOUIDebug, Log, All);

namespace LCOUIDebug
{
	// 지금 키보드 포커스를 가진 Slate 위젯 설명 (UMG 위젯이면 디자이너 이름 포함)
	FString DescribeKeyboardFocus();

	// 지금 + 다음 프레임의 키보드 포커스를 로그로 출력 (Core 티커 사용 → 게임 일시정지 중에도 동작)
	void LogFocusNowAndNextFrame(const FString& Context);
}

#define LCO_UI_DEBUG_FOCUS(Context) LCOUIDebug::LogFocusNowAndNextFrame(Context)
#define LCO_UI_DEBUG_LOG(Format, ...) UE_LOG(LogLCOUIDebug, Log, Format, ##__VA_ARGS__)
