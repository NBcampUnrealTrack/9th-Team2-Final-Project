#pragma once

#include "CoreMinimal.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "LCOPuzzle_ShadowStatue.generated.h"

class UPrimitiveComponent;
class USpotLightComponent;

// 이상 그림자 동상 찾기
// - 나란히 놓인 동상(LCOInteract, InputID별) 중 하나만 손전등을 비추면 실제와 다른 그림자를 벽에 드리운다
// - 플레이어 손전등은 카메라 옆이라 그림자가 동상 뒤에 가려지므로, 퍼즐 안에 숨은 SpotLight(ShadowLightTag)를 두고
//   손전등이 동상 쪽을 비추는 동안(ULCORevealLightSubsystem) 그 조명을 켜서 그림자를 만든다
// - 이상 동상은 자기 그림자를 끄고, AnomalyShadowTag가 붙은 숨긴 메시가 그림자만 대신 그린다 (bCastHiddenShadow)
// - 이상 동상을 F로 고르면 해결(그림자 정상화), 다른 동상은 오답
//
// BP 구성 예
//   Statue_01~03 (LCOInteract, InputID = Statue_01~03)
//   AnomalyShadowMesh (StaticMesh, Component Tag = AnomalyShadow, 이상 동상 자리에 변형 메시) - 숨김 / 충돌 끄기는 코드가 처리
//   ShadowLight (SpotLight, Component Tag = ShadowLight) - 벽에 그림자가 잘 보이는 각도로 배치, Intensity는 켜졌을 때 밝기
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPuzzle_ShadowStatue : public ALCOPuzzleBase
{
	GENERATED_BODY()

public:
	ALCOPuzzle_ShadowStatue();

	virtual void Tick(float DeltaSeconds) override;

	// 오답 연출 중에는 잠금
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 플레이어가 손전등으로 그림자를 한 번이라도 봤는지
	UFUNCTION(BlueprintPure, Category = "Puzzle|ShadowStatue")
	bool HasRevealedShadow() const { return bHasRevealed; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor) override;
	virtual void HandleRestoredAsSolved() override;

	// ---------- BP 연출 이벤트 ----------

	// 손전등이 처음 동상들을 비춰 그림자가 드러난 순간 (한 번만, 해결 전에만)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|ShadowStatue")
	void OnShadowFirstRevealed();

	// 오답 동상을 골랐을 때 (조명 깜빡임, 속삭임 등). OnPuzzleFailed보다 먼저 호출
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|ShadowStatue")
	void OnWrongStatueSelected(FName SelectedInputID, int32 CurrentFailCount);

	// 이상 그림자가 정상으로 돌아왔을 때. bInstant = 세이브 복원 (연출 없이)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|ShadowStatue")
	void OnAnomalyShadowCleared(bool bInstant);

	// ---------- 설정값 ----------

	// 정답(이상) 동상의 LCOInteract InputID
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	FName AnomalyInputID = TEXT("Statue_01");

	// 이상 그림자 전용 숨김 메시의 Component Tag
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	FName AnomalyShadowTag = TEXT("AnomalyShadow");

	// 그림자 조명(SpotLight)의 Component Tag. 태그가 붙은 게 없으면 첫 SpotLight 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	FName ShadowLightTag = TEXT("ShadowLight");

	// 동상 위치의 손전등 세기(0~1)가 이 값 이상이면 "비추는 중"
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0.01", ClampMax = "1"))
	float RevealThreshold = 0.25f;

	// 손전등 중심선이 동상에서 이 거리(cm) 안으로 지나가면 비추는 중으로 봄
	// (가까이서 동상 사이나 뒤 벽을 비추면 원뿔 안에 동상 중심이 안 들어와 꺼지는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0", Units = "cm"))
	float AimRadius = 60.f;

	// 그림자 조명이 켜지고 꺼지는 속도 (클수록 빠름)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0.1"))
	float LightFadeSpeed = 6.f;

	// 손전등 세기를 조명 밝기에 비례해서 반영 (false면 비추는 중일 때 최대 밝기)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	bool bScaleLightWithReveal = true;

	// true면 손전등이 동상들을 비추고 있을 때(그림자가 보일 때)만 동상 상호작용(F 문구 포함)이 뜸
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	bool bInteractOnlyWhileLit = true;

	// 그림자 조명이 켜지는 동안 플레이어 손전등을 어둡게 할지 (손전등 빛이 벽을 밝혀 그림자가 연해지는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	bool bDimPlayerFlashlight = true;

	// 그림자 조명이 다 켜졌을 때 플레이어 손전등 밝기 비율 (0이면 완전히 끔. 손전등 감지가 끊기지 않게 내부적으로 아주 작은 값은 남김)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bDimPlayerFlashlight"))
	float PlayerFlashlightDimRatio = 0.f;

	// 오답 후 상호작용 잠금 시간 (오답 연출 길이)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0"))
	float FailCooldown = 1.5f;

private:
	void CacheComponents();

	// 이상 상태로 세팅 (이상 동상 그림자 끔, 숨김 메시가 그림자 담당)
	void ApplyAnomalyShadow();

	// 정상 그림자로 되돌림
	void ClearAnomalyShadow(bool bInstant);

	// 동상들 위치 중 가장 강한 손전등 세기 (0~1)
	float GetFlashlightStrength() const;

	void SetLightIntensity(float Alpha);

	// 그림자 조명 밝기(Alpha)에 맞춰 플레이어 손전등 밝기 조절
	void UpdatePlayerFlashlightDim(float Alpha);

	// 플레이어 손전등을 원래 밝기로 되돌림
	void RestorePlayerFlashlight();

	// 어둡게 만든 플레이어 손전등과 원래 밝기
	TWeakObjectPtr<USpotLightComponent> DimmedFlashlight;
	float DimmedFlashlightOriginalIntensity = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULCOInteractComponent>> StatueComponents;

	UPROPERTY(Transient)
	TObjectPtr<ULCOInteractComponent> AnomalyStatue;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> AnomalyShadowMeshes;

	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> ShadowLight;

	// BP에 설정된 그림자 조명 밝기 (켜졌을 때 최대)
	float ShadowLightMaxIntensity = 0.f;

	float CurrentLightAlpha = 0.f;

	bool bHasRevealed = false;

	// 지금 손전등이 동상들을 비추는 중인지 (Tick에서 갱신)
	bool bLitNow = false;

	bool bAnomalyCleared = false;

	// 이 시간(월드 초) 전까지 오답 잠금
	double FailLockUntil = 0.0;
};
