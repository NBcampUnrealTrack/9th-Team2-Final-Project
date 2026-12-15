#pragma once

#include "CoreMinimal.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "LCOPuzzle_ShadowAlign.generated.h"

class ULCOInteractComponent;
class USpotLightComponent;
class ALCOSwitch;
class USoundBase;
class USoundAttenuation;
class APawn;

// 회전 조각 하나의 설정
USTRUCT(BlueprintType)
struct FLCOShadowPieceConfig
{
	GENERATED_BODY()

	// 조각 LCOInteract의 InputID (판정 전용 박스도 같은 InputID로 두면 같이 동작)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign")
	FName InputID;

	// 한 바퀴 분할 수 (8 = 45° 단위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign", meta = (ClampMin = "2", ClampMax = "36"))
	int32 StepCount = 8;

	// 시작 스텝 (0 ~ StepCount-1). BP에 놓인 각도가 0번 스텝
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign", meta = (ClampMin = "0"))
	int32 StartStep = 0;

	// 정답 스텝. 보통 BP에서 실루엣이 맞는 각도로 조립해 두고 0으로 둠
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign", meta = (ClampMin = "0"))
	int32 TargetStep = 0;

	// 좌우 대칭이라 180° 반대 방향도 같은 그림자인 조각 (StepCount가 짝수일 때만 적용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign")
	bool bAllowOpposite180 = false;

	// 회전축 (조각 컴포넌트의 로컬 축). 기본: Z (위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign")
	FVector LocalRotateAxis = FVector::UpVector;
};

// 그림자 실루엣 조합 퍼즐
// - 탁자 위 조각(LCOInteract, InputID = Pieces[].InputID)을 한 스텝씩 돌려서, 벽에 비친 그림자를 하나의 실루엣으로 맞춤
// - 조작: F키(월드) 또는 ULCOPuzzleViewComponent 확대 보기 클릭 = 한 스텝 회전 (한 방향)
// - 확대 보기 중에는 플레이어 캐릭터를 숨김 (bHidePlayerWhileViewing, 조각 / 그림자를 가리지 않게)
// - 모든 조각이 TargetStep(또는 bAllowOpposite180이면 반대편)에 오면 OnSilhouetteMatched → SolvePuzzle
// - 투영 광원: 태그 ProjectionLightTag가 붙은 SpotLight (없으면 첫 SpotLight)
//   그림자를 또렷하게: Source Radius / Soft Source Radius 0, 원뿔 25~30°
//   손전등 그림자 간섭 방지: 조각은 Lighting Channel 1만, SpotLight는 0 + 1 (벽은 채널 0이라 SpotLight 빛은 받음)
// - ProjectionLamp(선택): 연결하면 그 램프가 켜져 있을 때만 SpotLight가 켜지고 정답 판정
//   (정답 각도로 맞춰 둔 채 나중에 램프를 켜면 그때 해결)
// - 저장: 해결 여부만 저장. 해결 상태로 복원되면 모든 조각이 정답 각도로 즉시 맞춰짐
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPuzzle_ShadowAlign : public ALCOPuzzleBase
{
	GENERATED_BODY()

public:
	ALCOPuzzle_ShadowAlign();

	virtual void Tick(float DeltaSeconds) override;

	// 조각이 도는 중에는 입력 잠금
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 조각의 현재 스텝 (없으면 -1)
	UFUNCTION(BlueprintPure, Category = "Puzzle|ShadowAlign")
	int32 GetPieceStep(FName InputID) const;

	UFUNCTION(BlueprintPure, Category = "Puzzle|ShadowAlign")
	bool IsPieceAligned(FName InputID) const;

	UFUNCTION(BlueprintPure, Category = "Puzzle|ShadowAlign")
	bool AreAllPiecesAligned() const;

	// 투영 광원이 켜져 있는지 (ProjectionLamp가 없으면 항상 true)
	UFUNCTION(BlueprintPure, Category = "Puzzle|ShadowAlign")
	bool IsProjectionLightOn() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor) override;
	virtual void OnPuzzleReset_Implementation() override;
	virtual void HandleRestoredAsSolved() override;

	// ---------- BP 연출 이벤트 ----------

	// 조각이 돌기 시작할 때 (긁히는 소리 등). bInstant = 리셋 / 복원으로 즉시 맞춘 경우
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|ShadowAlign")
	void OnPieceRotated(FName InputID, int32 NewStep, bool bInstant);

	// 실루엣이 완성된 직후 (SolvePuzzle 바로 전, 벽 실루엣 강조 연출)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|ShadowAlign")
	void OnSilhouetteMatched();

	// ---------- 설정 ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign")
	TArray<FLCOShadowPieceConfig> Pieces;

	// 한 스텝 도는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign", meta = (ClampMin = "0.05", Units = "s"))
	float RotateDuration = 0.25f;

	// 확대 보기(ULCOPuzzleViewComponent) 중 플레이어 캐릭터를 숨김
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign")
	bool bHidePlayerWhileViewing = true;

	// 확대 보기를 나간 뒤 플레이어를 다시 보이게 하기까지 더 기다리는 시간.
	// 카메라 복귀(PuzzleView의 ViewBlendTime)가 끝난 뒤 이만큼 더 숨겨 둔다. (복귀 중 카메라가 몸을 통과해 보이는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign", meta = (EditCondition = "bHidePlayerWhileViewing", ClampMin = "0.0", Units = "s"))
	float UnhidePlayerExtraDelay = 0.15f;

	// 연결된 램프가 켜져 있어야 투영 광원이 켜지고 정답 판정 (비우면 항상 켜짐)
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Light")
	TObjectPtr<ALCOSwitch> ProjectionLamp;

	// 투영 SpotLight 컴포넌트 태그
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Light")
	FName ProjectionLightTag = TEXT("ProjectionLight");

	// 램프를 켜고 끌 때 투영 광원이 밝아지고 어두워지는 속도 (초당 비율)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Light", meta = (ClampMin = "0.1"))
	float LightFadeSpeed = 4.f;

	// ---------- 소리 ----------

	// 조각이 돌 때 (조각 위치에서 재생). 기본: SFX_Chess_Place
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Sound")
	TObjectPtr<USoundBase> RotateSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Sound", meta = (ClampMin = "0.0"))
	float RotateVolume = 0.8f;

	// 실루엣이 맞았을 때 (비우면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Sound")
	TObjectPtr<USoundBase> SolvedSound;

	// 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowAlign|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

private:
	struct FPieceState
	{
		TWeakObjectPtr<ULCOInteractComponent> Component;
		FQuat BaseRotation = FQuat::Identity;
		int32 CurrentStep = 0;
		float CurrentAngle = 0.f;   // 표시 각도 (도)
		float StartAngle = 0.f;
		float TargetAngle = 0.f;
		float Elapsed = 0.f;
		bool bMoving = false;
	};

	void CachePieces();
	void CacheProjectionLight();

	// 모든 조각을 시작 스텝(false) 또는 정답 스텝(true)으로 즉시 맞춤
	void SnapAll(bool bToTarget);

	void ApplyPieceRotation(int32 Index);
	float GetStepAngle(int32 Index) const;
	bool IsPieceIndexAligned(int32 Index) const;
	int32 FindPieceIndex(FName InputID) const;
	bool IsAnyPieceMoving() const;

	// 회전이 끝났거나 램프가 켜졌을 때 정답 확인
	void TrySolve();

	UFUNCTION()
	void HandleProjectionLampChanged(ALCOSwitch* Switch, bool bLampOn);

	// 확대 보기 시작 / 종료 (플레이어 숨김)
	UFUNCTION()
	void HandleViewEntered();

	UFUNCTION()
	void HandleViewExited();

	void RestoreHiddenPlayer();

	void SetProjectionLightAlpha(float Alpha);
	void RefreshTickEnabled();

	TArray<FPieceState> PieceStates;

	TWeakObjectPtr<USpotLightComponent> ProjectionLight;
	float ProjectionLightMaxIntensity = 0.f;
	float ProjectionLightAlpha = 1.f;

	bool bPendingSolveCheck = false;

	// 확대 보기 때문에 숨긴 플레이어 (원래 숨겨져 있던 경우는 건드리지 않음)
	TWeakObjectPtr<APawn> HiddenPlayerPawn;

	// 확대 보기를 나간 뒤 플레이어를 다시 보이게 하는 타이머
	FTimerHandle UnhidePlayerTimer;
};
