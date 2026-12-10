#include "Puzzle/LCOPuzzle_FrameAlign.h"
#include "Interaction/LCOInteractComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 액자마다 기울어지는 방향 (+1 / -1). 줄마다 패턴이 달라 보이도록
	constexpr float TiltSigns[ALCOPuzzle_FrameAlign::NumFrames] = { 1.f, -1.f, 1.f, 1.f, -1.f, 1.f, -1.f, -1.f, 1.f, -1.f, 1.f, -1.f };
}

ALCOPuzzle_FrameAlign::ALCOPuzzle_FrameAlign()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	bResetOnFail = false;

	// 임시 메시 (얇은 판). BP에서 액자 메시로 바꿔서 사용
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaceholderMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// 기본 배치: 가로 4 x 세로 3, 정면 = +X
	constexpr float SpacingY = 80.f;
	constexpr float SpacingZ = 100.f;

	for (int32 Index = 0; Index < NumFrames; ++Index)
	{
		const FName Name = *FString::Printf(TEXT("Frame_%02d"), Index + 1);
		ULCOInteractComponent* Frame = CreateDefaultSubobject<ULCOInteractComponent>(Name);
		Frame->SetupAttachment(RootComponent);

		const int32 Row = Index / 4;
		const int32 Col = Index % 4;
		Frame->SetRelativeLocation(FVector(0.f, (Col - 1.5f) * SpacingY, (1 - Row) * SpacingZ));

		if (PlaceholderMesh.Succeeded())
		{
			Frame->SetStaticMesh(PlaceholderMesh.Object);
			Frame->SetRelativeScale3D(FVector(0.04f, 0.6f, 0.8f));
		}

		Frames.Add(Frame);
	}

	// 예시 연결 (서로 주고받는 쌍 없음, 이웃 칸 없음, 12개가 서로 독립 → 어떤 배치든 풀이가 하나뿐)
	//  1  2  3  4
	//  5  6  7  8
	//  9 10 11 12
	const TArray<TArray<int32>> DefaultLinks = {
		{ 7 },        // 1
		{ 11 },       // 2
		{ 8, 10 },    // 3
		{ 9, 11 },    // 4
		{ 11 },       // 5
		{ 1, 4 },     // 6
		{ 2, 12 },    // 7
		{ 10 },       // 8
		{ 3, 6 },     // 9
		{ 5 },        // 10
		{ 1, 6 },     // 11
		{ 5 },        // 12
	};

	for (const TArray<int32>& Linked : DefaultLinks)
	{
		FLCOFrameLinks Entry;
		Entry.LinkedFrames = Linked;
		Links.Add(Entry);
	}

	// 시작 배치: 1, 3, 6, 9, 12를 누른 결과 → 4, 5, 7, 8, 9, 10, 12가 기울어진 채 시작 (최소 5번)
	ScramblePresses = { 1, 3, 6, 9, 12 };

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultMoveSound(TEXT("/Game/Audio/SFX/Puzzle/SFX_Chess_Place.SFX_Chess_Place"));
	if (DefaultMoveSound.Succeeded())
	{
		FrameMoveSound = DefaultMoveSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		SoundAttenuation = DefaultAttenuation.Object;
	}
}

void ALCOPuzzle_FrameAlign::BeginPlay()
{
	// 부모 BeginPlay에서 해결 상태 복원(HandleRestoredAsSolved)이 불릴 수 있으므로 먼저 준비
	BaseRotations.SetNum(NumFrames);
	for (int32 Index = 0; Index < NumFrames; ++Index)
	{
		BaseRotations[Index] = Frames.IsValidIndex(Index) && Frames[Index] ? Frames[Index]->GetRelativeRotation().Quaternion() : FQuat::Identity;
	}

	Anims.SetNum(NumFrames);
	BuildInitialState(bTilted);
	SnapAll();

	if (AreAllStraight())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_FrameAlign] %s: ScramblePresses leaves every frame straight (nothing to solve)"), *GetName());
	}

	Super::BeginPlay();
}

void ALCOPuzzle_FrameAlign::BuildInitialState(TArray<bool>& OutTilted) const
{
	OutTilted.Init(false, NumFrames);

	for (const int32 FrameNumber : ScramblePresses)
	{
		if (FrameNumber < 1 || FrameNumber > NumFrames)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_FrameAlign] %s: ScramblePresses has invalid frame %d"), *GetName(), FrameNumber);
			continue;
		}

		PressFrame(FrameNumber - 1, OutTilted);
	}
}

void ALCOPuzzle_FrameAlign::PressFrame(int32 Index, TArray<bool>& InOutTilted) const
{
	InOutTilted[Index] = !InOutTilted[Index];

	if (!Links.IsValidIndex(Index))
	{
		return;
	}

	for (const int32 FrameNumber : Links[Index].LinkedFrames)
	{
		const int32 LinkedIndex = FrameNumber - 1;

		// 자기 자신은 이미 뒤집었으므로 건너뜀
		if (LinkedIndex != Index && InOutTilted.IsValidIndex(LinkedIndex))
		{
			InOutTilted[LinkedIndex] = !InOutTilted[LinkedIndex];
		}
	}
}

void ALCOPuzzle_FrameAlign::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	const int32 Index = Frames.IndexOfByKey(SourceComponent);
	if (Index == INDEX_NONE || IsAnyFrameMoving())
	{
		return;
	}

	// 움직일 순서: 누른 액자 → 연결 목록 순서
	TArray<int32> Order;
	Order.Add(Index);
	if (Links.IsValidIndex(Index))
	{
		for (const int32 FrameNumber : Links[Index].LinkedFrames)
		{
			const int32 LinkedIndex = FrameNumber - 1;
			if (LinkedIndex >= 0 && LinkedIndex < NumFrames)
			{
				Order.AddUnique(LinkedIndex);
			}
		}
	}

	PressFrame(Index, bTilted);

	for (int32 Step = 0; Step < Order.Num(); ++Step)
	{
		FFrameAnim& Anim = Anims[Order[Step]];
		Anim.StartAlpha = Anim.Alpha;
		Anim.TargetAlpha = bTilted[Order[Step]] ? 1.f : 0.f;
		Anim.Delay = Step * LinkDelay;
		Anim.Elapsed = 0.f;
		Anim.bMoving = true;
		Anim.bSoundPlayed = false;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_FrameAlign] %s Pressed %d (tilted left: %d)"), *GetName(), Index + 1, GetTiltedFrameCount());

	bPendingSolveCheck = true;
	SetActorTickEnabled(true);
}

void ALCOPuzzle_FrameAlign::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	for (int32 Index = 0; Index < Anims.Num(); ++Index)
	{
		FFrameAnim& Anim = Anims[Index];
		if (!Anim.bMoving)
		{
			continue;
		}

		if (Anim.Delay > 0.f)
		{
			Anim.Delay -= DeltaTime;
			continue;
		}

		if (!Anim.bSoundPlayed)
		{
			Anim.bSoundPlayed = true;

			if (FrameMoveSound && Frames.IsValidIndex(Index) && Frames[Index])
			{
				UGameplayStatics::PlaySoundAtLocation(this, FrameMoveSound, Frames[Index]->GetComponentLocation(), FrameMoveVolume, 1.f, 0.f, SoundAttenuation);
			}

			OnFrameMoved(Index + 1, Anim.TargetAlpha > 0.5f);
		}

		Anim.Elapsed += DeltaTime;
		const float T = FMath::Clamp(Anim.Elapsed / FMath::Max(MoveDuration, 0.05f), 0.f, 1.f);
		Anim.Alpha = FMath::InterpEaseInOut(Anim.StartAlpha, Anim.TargetAlpha, T, 2.f);

		if (T >= 1.f)
		{
			Anim.Alpha = Anim.TargetAlpha;
			Anim.bMoving = false;
		}

		ApplyFrameRotation(Index);
	}

	if (IsAnyFrameMoving())
	{
		return;
	}

	SetActorTickEnabled(false);

	if (bPendingSolveCheck)
	{
		bPendingSolveCheck = false;

		if (AreAllStraight() && !bIsSolved)
		{
			if (SolvedSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, SolvedSound, GetActorLocation(), 1.f, 1.f, 0.f, SoundAttenuation);
			}

			SolvePuzzle();
		}
	}
}

void ALCOPuzzle_FrameAlign::ApplyFrameRotation(int32 Index)
{
	if (!Frames.IsValidIndex(Index) || !Frames[Index] || !BaseRotations.IsValidIndex(Index))
	{
		return;
	}

	const FVector Axis = TiltAxis.IsNearlyZero() ? FVector::ForwardVector : TiltAxis.GetSafeNormal();
	const float Angle = FMath::DegreesToRadians(TiltAngle * TiltSigns[Index] * Anims[Index].Alpha);

	// 액자 자신의 로컬 축 기준으로 기울임
	Frames[Index]->SetRelativeRotation(BaseRotations[Index] * FQuat(Axis, Angle));
}

void ALCOPuzzle_FrameAlign::SnapAll()
{
	SetActorTickEnabled(false);
	bPendingSolveCheck = false;

	for (int32 Index = 0; Index < NumFrames; ++Index)
	{
		FFrameAnim& Anim = Anims[Index];
		Anim = FFrameAnim();
		Anim.Alpha = bTilted[Index] ? 1.f : 0.f;
		Anim.TargetAlpha = Anim.Alpha;
		ApplyFrameRotation(Index);
	}
}

void ALCOPuzzle_FrameAlign::OnPuzzleReset_Implementation()
{
	Super::OnPuzzleReset_Implementation();

	BuildInitialState(bTilted);
	SnapAll();
}

void ALCOPuzzle_FrameAlign::HandleRestoredAsSolved()
{
	bTilted.Init(false, NumFrames);
	SnapAll();
}

bool ALCOPuzzle_FrameAlign::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return Super::IsInteractionLocked_Implementation(SourceComponent, Interactor) || IsAnyFrameMoving();
}

bool ALCOPuzzle_FrameAlign::IsAnyFrameMoving() const
{
	for (const FFrameAnim& Anim : Anims)
	{
		if (Anim.bMoving)
		{
			return true;
		}
	}
	return false;
}

bool ALCOPuzzle_FrameAlign::AreAllStraight() const
{
	return !bTilted.Contains(true);
}

bool ALCOPuzzle_FrameAlign::IsFrameTilted(int32 FrameNumber) const
{
	return bTilted.IsValidIndex(FrameNumber - 1) && bTilted[FrameNumber - 1];
}

int32 ALCOPuzzle_FrameAlign::GetTiltedFrameCount() const
{
	int32 Count = 0;
	for (const bool bFrameTilted : bTilted)
	{
		Count += bFrameTilted ? 1 : 0;
	}
	return Count;
}
