#pragma once

#include "CoreMinimal.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "LCOPuzzle_CandleLight.generated.h"

class UPointLightComponent;
class USceneComponent;
class UPrimitiveComponent;
class ULCOPuzzleViewComponent;

// 촛대 점화 퍼즐 (Notion "10. 촛대 점화 퍼즐 기획서")
// - 촛대(LCOInteract, InputID별)를 CorrectOrder 순서대로 F로 점화. 점화 시 심지가 WickIgniteInterval 간격으로 연쇄 점화
// - 틀린 촛대: 그 촛대만 푸른 불꽃으로 켜졌다가 FailResetDelay 뒤 전체 소등(연기) + 리셋
// - 마지막 촛대의 연쇄 점화가 끝나면 해결
//
// BP 구성 (기획서의 StandConfigs 표 대신 컴포넌트 태그로 연결)
//   Candle_01 (LCOInteract, InputID = Candle_01, 촛대 메시)
//     ├─ Flame_0 ~ (태그 Flame) 심지별 불꽃. Niagara면 Activate, 그 외 메시면 보이기/숨기기. 이름순 = 점화 순서
//     ├─ Light (태그 CandleLight, PointLight) 촛대 조명. BP의 Intensity가 다 켜졌을 때 밝기
//     ├─ Smoke_0 ~ (태그 Smoke, Niagara) 소등 연기 버스트 (선택)
//     └─ Clue (태그 Clue, Decal / 메시) 이 촛대를 켜면 드러나는 다음 단서 (선택)
// 확대 보기 방식: ULCOPuzzleViewComponent + Camera를 붙이고, 초마다 LCOInteract(InputID = Wick_N)를 하나씩 두면
//   F로 보기 진입 → 초를 클릭해 하나씩 점화 (초 하나 = 이 클래스의 "촛대" 하나, 불꽃 1개)
//   InputID가 없는 LCOInteract(촛대 몸체)는 보기 진입용으로만 쓰이고 촛대로 취급하지 않음
//   불꽃 색: Niagara User Parameter / 메시 머티리얼 Vector Parameter "FlameColor"가 있으면 오답 때 바뀜 (없으면 조명 색만)
//   단서: 머티리얼 Scalar Parameter "ClueOpacity"가 있으면 0→1 페이드 (없으면 보이기만)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPuzzle_CandleLight : public ALCOPuzzleBase
{
	GENERATED_BODY()

public:
	ALCOPuzzle_CandleLight();

	virtual void Tick(float DeltaSeconds) override;

	// 점화 연쇄 / 오답 연출 중에는 잠금
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 라이터 없음 / 이미 타는 중 문구
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 점화가 끝난 촛대 수
	UFUNCTION(BlueprintPure, Category = "Puzzle|CandleLight")
	int32 GetLitStandCount() const { return LitStands.Num(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor) override;
	virtual void OnPuzzleReset_Implementation() override;
	virtual void HandleRestoredAsSolved() override;

	// ---------- BP 연출 이벤트 ----------

	// 라이터 없이 촛대에 상호작용했을 때 (안내음 / 독백)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnMissingLighter(FName InputID);

	// 심지 하나가 켜질 때 (점화음, 버스트). bInstant = 세이브 복원 (소리 / 버스트 생략). 오답 촛대도 false로 옴
	// 불꽃 / 조명 / 단서 컴포넌트는 판정 상자(bHitboxOnly)가 아니라 촛대 메시 아래에 붙일 것
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnWickIgnited(FName StandInputID, int32 WickIndex, bool bInstant);

	// 촛대 하나의 점화가 끝났을 때 (단서 페이드인 시작)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnStandLit(FName StandInputID, int32 LitStandCount, bool bInstant);

	// 틀린 촛대를 켰을 때 (푸른 불꽃 + 찬 바람 소리). OnPuzzleFailed보다 먼저 호출
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnWrongStandTriggered(FName WrongInputID);

	// 오답 뒤 전체 소등 (흰 연기, 소등 소리). 이 직후 리셋
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnAllCandlesExtinguished();

	// 불이 하나라도 켜져 있는지 바뀔 때 (잔불 루프 사운드 하나를 여기서만 켜고 끌 것). bInstant = 복원
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|CandleLight")
	void OnAmbientFireAudioChanged(bool bPlaying, bool bInstant);

	// ---------- 설정값 ----------

	// 정답 점화 순서 (촛대 InputID)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	TArray<FName> CorrectOrder;

	// 점화에 필요한 아이템 (비소모). None이면 검사 안 함
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	FName RequiredLighterItemID = NAME_None;

	// 한 촛대 안에서 심지가 연쇄 점화되는 간격 (초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight", meta = (ClampMin = "0.01", Units = "s"))
	float WickIgniteInterval = 0.15f;

	// 오답 연출(푸른 불꽃) 뒤 전체 소등 + 리셋까지 시간 (초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight", meta = (ClampMin = "0", Units = "s"))
	float FailResetDelay = 1.8f;

	// 촛불 일렁임 세기 (조명 밝기 ±비율). 크면 Lumen GI가 끓어 보이므로 0.1~0.15 권장
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight", meta = (ClampMin = "0", ClampMax = "0.5"))
	float FlickerAmplitude = 0.12f;

	// 촛불 일렁임 속도 (Hz)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight", meta = (ClampMin = "0"))
	float FlickerSpeed = 2.5f;

	// 단서가 드러나는 시간 (초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight", meta = (ClampMin = "0", Units = "s"))
	float ClueFadeTime = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	FLinearColor NormalFlameColor = FLinearColor(1.f, 0.55f, 0.2f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	FLinearColor WrongFlameColor = FLinearColor(0.35f, 0.6f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	FText NoLighterPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight")
	FText AlreadyLitPrompt;

	// ---------- 태그 ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight|Tags")
	FName FlameTag = TEXT("Flame");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight|Tags")
	FName LightTag = TEXT("CandleLight");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight|Tags")
	FName SmokeTag = TEXT("Smoke");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|CandleLight|Tags")
	FName ClueTag = TEXT("Clue");

private:
	// 촛대 하나의 런타임 정보 (컴포넌트는 이 액터 소유라 약참조로 충분)
	struct FCandleStand
	{
		FName InputID;
		TWeakObjectPtr<ULCOInteractComponent> Mesh;
		TArray<TWeakObjectPtr<USceneComponent>> Flames;
		TArray<TWeakObjectPtr<USceneComponent>> Smokes;
		TArray<TWeakObjectPtr<USceneComponent>> Clues;
		TWeakObjectPtr<UPointLightComponent> Light;
		float LightMaxIntensity = 0.f;
		FLinearColor LightBaseColor = FLinearColor::White;
		int32 LitWicks = 0;
		bool bWrong = false;
		float ClueAlpha = 0.f;
		bool bClueRevealing = false;
		float FlickerPhase = 0.f;
	};

	void CacheStands();
	FCandleStand* FindStand(FName InputID);
	const FCandleStand* FindStand(FName InputID) const;

	bool HasLighter(AActor* Interactor) const;
	bool IsStandLit(FName InputID) const;

	// 정답 촛대 점화 시작 (심지 연쇄)
	void StartIgnite(FCandleStand& Stand);
	void IgniteNextWick();
	void FinishStand(FCandleStand& Stand, bool bInstant);

	// 오답
	void TriggerWrong(FCandleStand& Stand);
	void HandleFailResetTimer();

	// 심지 하나 켜기 / 촛대 전체 끄기
	void SetWickLit(FCandleStand& Stand, int32 WickIndex, bool bLit, bool bInstant);
	void ExtinguishStand(FCandleStand& Stand, bool bWithSmoke);
	void ApplyFlameColor(FCandleStand& Stand, const FLinearColor& Color);
	void UpdateStandLight(FCandleStand& Stand, float FlickerScale);
	void SetClueAlpha(FCandleStand& Stand, float Alpha);

	// 불이 켜진 촛대가 있으면 Tick / 잔불 사운드 켜기
	void RefreshFireState(bool bInstant);

	TArray<FCandleStand> Stands;

	// 점화 끝난 촛대 InputID (순서대로)
	TArray<FName> LitStands;

	// 연쇄 점화 중인 촛대
	FName IgnitingStandID;

	bool bIsIgniting = false;
	bool bIsFailing = false;
	bool bFirePlaying = false;

	FTimerHandle IgniteTimerHandle;
	FTimerHandle FailResetTimerHandle;

	// ---------- 확대 보기 ----------
	// 보기 밖에서는 초 판정(InputID 있는 LCOInteract)의 충돌을 꺼서 F 조준이 촛대 몸통에만 걸리게 함
	// → 밖에서는 촛대 전체로 한 문구만 뜨고, 확대 후에야 초 하나하나를 클릭할 수 있음

	UFUNCTION()
	void HandleViewEntered();

	UFUNCTION()
	void HandleViewExited();

	void SetWickCollisionEnabled(bool bEnabled);

	TArray<TWeakObjectPtr<UPrimitiveComponent>> WickColliders;
};
