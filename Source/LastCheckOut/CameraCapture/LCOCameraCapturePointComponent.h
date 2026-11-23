#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOCameraCapturePointComponent.generated.h"

/**
 * 촬영 지점 (단서가 되는 장소 / 물건에 붙임)
 * - 촬영 시 화면 팝업과 수첩에 들어가는 사진 / 제목 / 설명은 수첩 DataTable(DT_NotebookData)의 CaptureID 행에서 가져옴
 *   → 사진을 바꿀 때는 DataTable만 수정 (이 컴포넌트에는 CaptureID만 지정)
 * - Min / MaxCaptureDistance: 이 지점만의 촬영 거리 (0이면 카메라 기본 거리)
 *   서브퀘스트 스팟(LCOPhotoQuestSubsystem 목록)은 거리가 안 맞으면 "더 가까이 / 멀리" 독백
 */
UCLASS(ClassGroup=(LCO), meta=(BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOCameraCapturePointComponent
	: public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOCameraCapturePointComponent();

	// 촬영 지점 식별자 = 수첩 DataTable 행 이름 (사진 / 제목 / 설명은 그 행에서 가져옴)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LCO|Camera")
	FName CaptureID = NAME_None;

	// 이보다 가까우면 촬영 실패 (0 = 제한 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LCO|Camera", meta=(ClampMin="0.0", Units="cm"))
	float MinCaptureDistance = 0.f;

	// 이보다 멀면 촬영 실패 (0 = 카메라 기본 촬영 거리)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LCO|Camera", meta=(ClampMin="0.0", Units="cm"))
	float MaxCaptureDistance = 0.f;

	// 이미 촬영했는지 여부
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="LCO|Camera")
	bool bHasBeenCaptured = false;

	// 촬영 가능한 상태인지 확인
	UFUNCTION(BlueprintPure, Category="LCO|Camera")
	bool CanCapture() const;

	// 촬영 완료 처리
	UFUNCTION(BlueprintCallable, Category="LCO|Camera")
	void MarkCaptured();

	// ---------- 에디터 전용 배치 확인 (Map Check) ----------
#if WITH_EDITOR
	// 레벨에 놓인 촬영 지점에 CaptureID가 비어 있으면 Map Check 경고 (런타임 동작과 무관)
	virtual void CheckForErrors() override;
#endif
};