#pragma once

#include "CoreMinimal.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "LCOPuzzle_FrameAlign.generated.h"

class ULCOInteractComponent;
class USoundBase;
class USoundAttenuation;

// 한 액자를 눌렀을 때 함께 뒤집히는 액자 목록
USTRUCT(BlueprintType)
struct FLCOFrameLinks
{
	GENERATED_BODY()

	// 액자 번호 (1 ~ 12, 위 줄부터 왼쪽 → 오른쪽). 누른 액자 자신은 넣지 않아도 항상 뒤집힘
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign")
	TArray<int32> LinkedFrames;
};

// 기울어진 액자 맞추기 퍼즐 (Lights Out 방식)
// - 액자(Frame_01 ~ Frame_12, LCOInteract)를 월드에서 바로 누름 (F키)
// - 누른 액자와 Links에 연결된 액자가 모두 뒤집힘 (기울어짐 ↔ 똑바름)
// - 12개가 모두 똑바르면 해결
// - 시작 배치: 모두 똑바른 상태에서 ScramblePresses의 액자를 차례로 "누른" 결과 → 항상 풀 수 있음
//   (최소 풀이 = ScramblePresses를 다시 누르기. 기본 연결 목록에서는 풀이가 하나뿐)
// - 번호: 1  2  3  4 / 5  6  7  8 / 9 10 11 12 (위 줄부터). 위치는 BP 뷰포트에서 자유롭게 옮겨도 됨
// - 저장: 해결 여부만 저장. 풀던 중 맵 이동 / 이어하기하면 시작 배치로 돌아감
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPuzzle_FrameAlign : public ALCOPuzzleBase
{
	GENERATED_BODY()

public:
	ALCOPuzzle_FrameAlign();

	virtual void Tick(float DeltaTime) override;

	// 액자가 움직이는 중에는 입력 잠금 (연결 관계를 눈으로 볼 수 있도록)
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	UFUNCTION(BlueprintPure, Category = "Puzzle|FrameAlign")
	bool IsFrameTilted(int32 FrameNumber) const;

	UFUNCTION(BlueprintPure, Category = "Puzzle|FrameAlign")
	int32 GetTiltedFrameCount() const;

	static constexpr int32 NumFrames = 12;

protected:
	virtual void BeginPlay() override;

	virtual void HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor) override;

	// 시작 배치로 되돌림 (연출 없이)
	virtual void OnPuzzleReset_Implementation() override;

	// 세이브에서 해결 상태로 복원: 모두 똑바로
	virtual void HandleRestoredAsSolved() override;

	// 액자 하나가 움직이기 시작할 때 (FrameNumber 1 ~ 12, bBecomingTilted: 기울어지는 중이면 true)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|FrameAlign")
	void OnFrameMoved(int32 FrameNumber, bool bBecomingTilted);

	// ---------- 액자 ----------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign")
	TArray<TObjectPtr<ULCOInteractComponent>> Frames;

	// ---------- 설정 ----------

	// 액자별 연결 (인덱스 0 = 1번 액자). 12개 미만이면 나머지는 자기 자신만 뒤집힘
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign")
	TArray<FLCOFrameLinks> Links;

	// 시작 배치를 만들 때 누를 액자 번호 (순서 무관, 같은 번호 두 번이면 취소됨)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign")
	TArray<int32> ScramblePresses;

	// 기울어진 각도. 액자마다 번갈아 왼쪽 / 오른쪽으로 기울어짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float TiltAngle = 8.f;

	// 기울어지는 회전축 (액자 컴포넌트의 로컬 축). 기본: X (액자 정면이 X 방향일 때)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign")
	FVector TiltAxis = FVector::ForwardVector;

	// 액자 하나가 뒤집히는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign", meta = (ClampMin = "0.05", Units = "s"))
	float MoveDuration = 0.35f;

	// 누른 액자 → 연결된 액자들이 차례로 움직이는 간격 (어떤 액자가 연결됐는지 보이도록)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign", meta = (ClampMin = "0.0", Units = "s"))
	float LinkDelay = 0.15f;

	// ---------- 소리 ----------

	// 액자 하나가 움직일 때 (액자 위치에서 재생). 기본: SFX_Chess_Place
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign|Sound")
	TObjectPtr<USoundBase> FrameMoveSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign|Sound", meta = (ClampMin = "0.0"))
	float FrameMoveVolume = 0.8f;

	// 모두 맞췄을 때 (퍼즐 위치에서 재생, 비워두면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign|Sound")
	TObjectPtr<USoundBase> SolvedSound;

	// 기본: ATT_SFX_Default
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|FrameAlign|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

private:
	struct FFrameAnim
	{
		float Alpha = 0.f;       // 0 = 똑바름, 1 = 기울어짐 (표시값)
		float StartAlpha = 0.f;
		float TargetAlpha = 0.f;
		float Delay = 0.f;       // 움직이기 전 대기 시간
		float Elapsed = 0.f;
		bool bMoving = false;
		bool bSoundPlayed = false;
	};

	// 시작 배치 계산 (ScramblePresses 적용)
	void BuildInitialState(TArray<bool>& OutTilted) const;

	// 상태를 연출 없이 바로 적용
	void SnapAll();

	void ApplyFrameRotation(int32 Index);

	// 해당 액자 + 연결 액자 뒤집기 (Index 0부터)
	void PressFrame(int32 Index, TArray<bool>& InOutTilted) const;

	bool IsAnyFrameMoving() const;

	bool AreAllStraight() const;

	TArray<bool> bTilted;
	TArray<FFrameAnim> Anims;
	TArray<FQuat> BaseRotations;
	bool bPendingSolveCheck = false;
};
