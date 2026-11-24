#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOCameraCaptureComponent.generated.h"

class UTexture2D;
class ULCOCameraCapturePointComponent;
class UDataTable;
struct FLCONotebookEntry;


DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
	FOnCameraPhotoCaptured,
	FName, CaptureID,
	UTexture2D*, PhotoImage,
	FText, PhotoTitle,
	FText, PhotoDescription
);

UENUM(BlueprintType)
enum class ELCOCameraCaptureResult : uint8
{
	Success         UMETA(DisplayName = "촬영 성공"),
	NoTarget        UMETA(DisplayName = "촬영 대상 없음"),
	Cooldown		UMETA(DisplayName = "촬영 대기 중"),
	AlreadyCaptured UMETA(DisplayName = "이미 촬영한 대상"),
	InvalidData     UMETA(DisplayName = "촬영 데이터 오류"),
	SystemError     UMETA(DisplayName = "시스템 오류"),
	TooClose		UMETA(DisplayName = "너무 가까움"),
	TooFar			UMETA(DisplayName = "너무 멂"),
	QuestOrderLocked UMETA(DisplayName = "서브퀘스트 순서 (야외 먼저)"),

};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FOnCameraCaptureFailed,
	ELCOCameraCaptureResult,
	Result
);


UCLASS(ClassGroup=(LCO), meta=(BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOCameraCaptureComponent
	: public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOCameraCaptureComponent();

	// 촬영 버튼 입력 시 호출
	UFUNCTION(BlueprintCallable, Category="LCO|Camera")
	bool Capture();

	// 조준 / 거리 판정 없이 바로 사진 등록 (연출용 자동 촬영. 예: 시골 청년 사진)
	UFUNCTION(BlueprintCallable, Category="LCO|Camera")
	bool CaptureEntryDirect(FName EntryID);

	// 현재 조준 중인 촬영 대상 탐색
	UFUNCTION(BlueprintCallable, Category="LCO|Camera")
	ULCOCameraCapturePointComponent* FindCaptureTarget() const;

	// 이미 찍은 촬영 지점을 조준 중인지 (같은 곳을 다시 찍는 헛수고 방지용)
	// 아직 안 찍은 단서인지는 일부러 알려주지 않음 → 카메라로 훑어서 단서를 찾는 악용 방지
	UFUNCTION(BlueprintPure, Category="LCO|Camera")
	bool IsAimingAtCapturedTarget() const;

	// 다음 촬영까지 남은 시간(초). 0이면 바로 촬영 가능
	UFUNCTION(BlueprintPure, Category="LCO|Camera")
	float GetCooldownRemaining() const;

	// 사진 획득 이벤트
	UPROPERTY(BlueprintAssignable, Category="LCO|Camera")
	FOnCameraPhotoCaptured OnPhotoCaptured;
	
	// 사진 획득 실패
	UPROPERTY(BlueprintAssignable, Category = "LCO|Camera")
	FOnCameraCaptureFailed OnCaptureFailed;

	// 촬영 거리
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera",
		meta=(ClampMin="100.0"))
	float CaptureDistance = 500.0f;

	// 조준 탐색 거리 (지점별 MaxCaptureDistance가 이보다 길면 이 값까지만)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera",
		meta=(ClampMin="100.0"))
	float MaxTraceDistance = 3000.0f;

	// 촬영 실패 이유별 독백 (UI.csv 키). 카메라 UI가 띄우는 실패(대상 없음 / 이미 찍음 / 대기)는 넣지 않기
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera")
	TMap<ELCOCameraCaptureResult, FName> FailMonologueKeys;
	
	// 촬영한 사진을 등록할 수첩 DataTable
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera")
	TObjectPtr<UDataTable> NotebookTable = nullptr;
	
	// ---------------------------------------------------------------------------------------------
	
	// 촬영 성공 후 다음 촬영까지 대기 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera",
		meta=(ClampMin="0.0"))
	float CaptureCooldown = 5.0f;

	// 촬영 실패 후 다음 시도까지 대기 시간 (실패할 때마다 긴 대기가 걸리지 않게)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LCO|Camera",
		meta=(ClampMin="0.0"))
	float FailCaptureCooldown = 0.5f;
	
	// 다음 촬영이 가능한 월드 시간
	float NextCaptureAllowedTime = 0.0f;

protected:

	// 조준 중인 촬영 지점과 거리 (MaxTraceDistance까지 탐색, 거리 판정 없음)
	ULCOCameraCapturePointComponent* TraceCaptureTarget(float& OutDistance) const;

	// 지점의 최대 촬영 거리 (지정 안 했으면 CaptureDistance)
	float GetMaxDistanceFor(const ULCOCameraCapturePointComponent* CapturePoint) const;

	// 셔터를 누르기 전 판정: 서브퀘스트 조건, 이미 찍음, 거리. 통과하면 Success
	ELCOCameraCaptureResult CheckBeforeCapture(ULCOCameraCapturePointComponent* CapturePoint, float Distance) const;

	void ShowFailMonologue(ELCOCameraCaptureResult Result) const;

	ELCOCameraCaptureResult ProcessCapture(
		ULCOCameraCapturePointComponent* CapturePoint
	);

	// 촬영 가능 여부 판정 (Capture와 IsAimingAtCapturedTarget이 같은 기준을 쓰도록 공용)
	// 성공이면 OutRow에 수첩 DataTable 행을 담음. bLogWarnings = false면 매 프레임 호출해도 로그를 남기지 않음
	ELCOCameraCaptureResult ValidateCapturePoint(
		const ULCOCameraCapturePointComponent* CapturePoint,
		const FLCONotebookEntry*& OutRow,
		bool bLogWarnings
	) const;
};