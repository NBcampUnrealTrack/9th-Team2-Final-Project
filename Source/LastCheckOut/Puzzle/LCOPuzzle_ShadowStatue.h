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

	// 그림자 조명이 켜지고 꺼지는 속도 (클수록 빠름)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue", meta = (ClampMin = "0.1"))
	float LightFadeSpeed = 6.f;

	// 손전등 세기를 조명 밝기에 비례해서 반영 (false면 비추는 중일 때 최대 밝기)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	bool bScaleLightWithReveal = true;

	// true면 그림자를 한 번이라도 비춰 본 뒤에만 정답 인정 (찍기 방지). 비추기 전 선택은 오답 처리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|ShadowStatue")
	bool bRequireReveal = false;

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

	bool bAnomalyCleared = false;

	// 이 시간(월드 초) 전까지 오답 잠금
	double FailLockUntil = 0.0;
};
