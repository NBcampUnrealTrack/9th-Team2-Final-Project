#include "LCOCameraCapturePointComponent.h"

ULCOCameraCapturePointComponent::ULCOCameraCapturePointComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// 현재 대상이 촬영 가능한 상태인지 확인한다.
bool ULCOCameraCapturePointComponent::CanCapture() const
{
	// 이미 촬영한 대상은 다시 촬영할 수 없다.
	return !bHasBeenCaptured
		&& PhotoImage != nullptr;
}

// 촬영이 성공했을 때 대상의 촬영 완료 상태를 변경한다.
void ULCOCameraCapturePointComponent::MarkCaptured()
{
	// 이후 같은 대상을 다시 촬영해 사진을 중복 획득하는 것을 방지한다.
	bHasBeenCaptured = true;
}

// ---------- 에디터 전용 배치 확인 (Map Check) ----------
// 레벨에 놓인 촬영 지점의 설정 누락을 Map Check(빌드 > Map Check) 메시지 로그에 경고로 표시한다.
// - 엔진이 레벨 액터의 등록된 컴포넌트에만 호출하므로 BP 기본값(템플릿)은 검사하지 않는다.
// - 런타임 촬영 동작(CanCapture 등)에는 영향 없음
#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"

#define LOCTEXT_NAMESPACE "LCOCameraCapturePoint"

void ULCOCameraCapturePointComponent::CheckForErrors()
{
	Super::CheckForErrors();

	const AActor* Owner = GetOwner();
	const FText ActorName = FText::FromString(Owner ? Owner->GetActorNameOrLabel() : GetName());

	auto AddWarning = [this, Owner](const FText& Message)
	{
		FMessageLog("MapCheck").Warning()
			->AddToken(FUObjectToken::Create(Owner ? static_cast<const UObject*>(Owner) : this))
			->AddToken(FTextToken::Create(Message));
	};

	if (CaptureID.IsNone())
	{
		AddWarning(FText::Format(
			LOCTEXT("MapCheck_CaptureIDEmpty", "{0} : 촬영 지점의 CaptureID가 비어 있습니다 (촬영해도 수첩에 등록되지 않음)"),
			ActorName));
	}

	if (!PhotoImage)
	{
		AddWarning(FText::Format(
			LOCTEXT("MapCheck_PhotoImageEmpty", "{0} : 촬영 지점의 PhotoImage가 비어 있습니다 (촬영이 항상 실패함)"),
			ActorName));
	}
}

#undef LOCTEXT_NAMESPACE
#endif