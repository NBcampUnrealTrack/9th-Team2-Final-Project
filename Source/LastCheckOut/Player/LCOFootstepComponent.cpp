#include "Player/LCOFootstepComponent.h"
#include "Player/LCOPlayerCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Sound/SoundBase.h"
#include "DrawDebugHelpers.h"
#include "Player/LCOFootstepSurfaceVolume.h"

ULCOFootstepComponent::ULCOFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void ULCOFootstepComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<ALCOPlayerCharacter>(GetOwner());
}

void ULCOFootstepComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!Character)
	{
		return;
	}

	// 공중, 숨는 중(이동 불가)에는 발소리 없음
	if (!Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}

	TimeSinceLastFootstep += DeltaTime;

	const float Speed = Character->GetVelocity().Size2D();
	if (Speed < MinStepSpeed)
	{
		// 멈추면 초기화 (다시 걷기 시작하면 한 걸음 거리 뒤에 첫 발소리)
		DistanceSinceLastStep = 0.f;
		LastPlantedFootIndex = INDEX_NONE;
		for (FFootState& Foot : FootStates)
		{
			Foot.bLifted = false;
			Foot.bDescending = false;
		}
		return;
	}

	// 애니메이션 맞춤: 발이 땅에 닿는 순간마다 (발 뼈를 못 찾으면 아래 거리 방식)
	if (bSyncToFootBones && UpdateFootPlants(DeltaTime))
	{
		return;
	}

	float StepDistance, Volume, Loudness, Range;
	GetCurrentSettings(StepDistance, Volume, Loudness, Range);

	DistanceSinceLastStep += Speed * DeltaTime;
	if (DistanceSinceLastStep >= StepDistance)
	{
		DistanceSinceLastStep = 0.f;
		PlayFootstep();
	}
}

bool ULCOFootstepComponent::UpdateFootPlants(float DeltaTime)
{
	USkeletalMeshComponent* BodyMesh = Character->GetMesh();
	if (!BodyMesh || !BodyMesh->DoesSocketExist(LeftFootBone) || !BodyMesh->DoesSocketExist(RightFootBone))
	{
		return false;
	}

	// 발 높이는 캡슐 바닥 기준 (웅크리기 / 계단에서도 같은 기준)
	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float GroundZ = Character->GetActorLocation().Z - HalfHeight;

	const FName Bones[2] = { LeftFootBone, RightFootBone };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FVector FootLocation = BodyMesh->GetSocketLocation(Bones[Index]);
		const float Height = FootLocation.Z - GroundZ;
		FFootState& Foot = FootStates[Index];

		// 땅에 닿아 있을 때의 발 높이를 스스로 학습 (가장 낮았던 높이, 1초 정도에 걸쳐 따라 올라감 → 웅크리기 / 경사가 바뀌어도 맞춰짐)
		if (!Foot.bInitialized)
		{
			Foot.LowestHeight = Height;
			Foot.PrevHeight = Height;
			Foot.bInitialized = true;
		}
		Foot.LowestHeight = (Height < Foot.LowestHeight) ? Height : FMath::FInterpTo(Foot.LowestHeight, Height, DeltaTime, 1.f);

		const float Delta = Height - Foot.PrevHeight;
		Foot.PrevHeight = Height;

		// 발을 충분히 든 뒤
		if (Height > Foot.LowestHeight + FootLiftHeight)
		{
			Foot.bLifted = true;
		}

		// 내려오는 중인지 (프레임마다 조금씩 흔들리는 건 무시)
		if (Delta < -0.05f)
		{
			Foot.bDescending = true;
		}

		// 땅에 닿음 = 든 발이 내려오다가 멈춘 순간 (가장 낮은 지점) + 바닥 근처
		// (정확한 높이가 아니라 "멈춤"으로 판단해서, 뒤꿈치 / 앞꿈치 / 경사 / 계단으로 닿는 높이가 몇 cm 달라도 놓치지 않음)
		const bool bStoppedDescending = Foot.bDescending && Delta >= -0.05f;
		const bool bNearGround = Height <= Foot.LowestHeight + FMath::Max(FootPlantHeight, FootLiftHeight * 0.75f);
		if (Foot.bLifted && bStoppedDescending && bNearGround)
		{
			Foot.bLifted = false;
			Foot.bDescending = false;

			// 같은 발이 너무 빨리 또 닿은 건 블렌드 때문에 생긴 가짜 착지 → 무시 (사람 발은 왼발 / 오른발이 번갈아 닿음)
			const bool bSameFootTooSoon = (Index == LastPlantedFootIndex) && (TimeSinceLastFootstep < SameFootMinInterval);
			if (!bSameFootTooSoon && TimeSinceLastFootstep >= MinFootstepInterval)
			{
				TimeSinceLastFootstep = 0.f;
				LastPlantedFootIndex = Index;
				PlayFootstepAt(FVector(FootLocation.X, FootLocation.Y, GroundZ));
			}
		}
		else if (Delta > 0.05f)
		{
			Foot.bDescending = false;
		}
	}
	return true;
}

void ULCOFootstepComponent::PlayFootstep()
{
	if (!Character)
	{
		return;
	}

	// 발 위치 (캡슐 바닥)
	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	PlayFootstepAt(Character->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
}

void ULCOFootstepComponent::PlayFootstepAt(const FVector& FootLocation)
{
	if (!Character)
	{
		return;
	}

	float StepDistance, Volume, Loudness, Range;
	GetCurrentSettings(StepDistance, Volume, Loudness, Range);

	// 발밑 바닥 종류에 맞는 소리 (카펫 / 타일 / 나무 등)
	if (USoundBase* Sound = FindSurfaceSound(FootLocation))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FootLocation, Volume);
	}

	// AI 청각 소음 (AI 쪽에서 청각 감지 설정이 있어야 반응함)
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), FootLocation, Loudness, Character, Range, NoiseTag);

	if (bDrawDebugNoise)
	{
		DrawDebugSphere(GetWorld(), FootLocation, Range, 16, FColor::Yellow, false, 0.5f);
	}

	OnFootstep.Broadcast(FootLocation, Loudness);
}

void ULCOFootstepComponent::GetCurrentSettings(float& OutStepDistance, float& OutVolume, float& OutLoudness, float& OutRange) const
{
	if (Character && Character->IsCrouching())
	{
		OutStepDistance = CrouchStepDistance;
		OutVolume = CrouchVolume;
		OutLoudness = CrouchLoudness;
		OutRange = CrouchNoiseRange;
	}
	else if (Character && Character->IsSprinting())
	{
		OutStepDistance = SprintStepDistance;
		OutVolume = SprintVolume;
		OutLoudness = SprintLoudness;
		OutRange = SprintNoiseRange;
	}
	else
	{
		OutStepDistance = WalkStepDistance;
		OutVolume = WalkVolume;
		OutLoudness = WalkLoudness;
		OutRange = WalkNoiseRange;
	}
}

USoundBase* ULCOFootstepComponent::FindSurfaceSound(const FVector& FootLocation) const
{
	// 1. 발소리 볼륨 (맵 구역별 지정)이 있으면 우선
	if (const ALCOFootstepSurfaceVolume* Volume = FindSurfaceVolume())
	{
		if (const TObjectPtr<USoundBase>* Found = SurfaceSounds.Find(Volume->GetSurface()))
		{
			if (*Found)
			{
				return *Found;
			}
		}
	}

	// 2. 발밑 바닥의 Physical Material
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LCOFootstepSurface), false, GetOwner());
	Params.bReturnPhysicalMaterial = true;

	const FVector Start = FootLocation + FVector(0.f, 0.f, 10.f);
	const FVector End = FootLocation - FVector(0.f, 0.f, SurfaceTraceDistance);

	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		const EPhysicalSurface Surface = UGameplayStatics::GetSurfaceType(Hit);
		if (const TObjectPtr<USoundBase>* Found = SurfaceSounds.Find(Surface))
		{
			if (*Found)
			{
				return *Found;
			}
		}
	}

	// 3. 지정 안 된 곳은 기본 발소리
	return FootstepSound;
}
const ALCOFootstepSurfaceVolume* ULCOFootstepComponent::FindSurfaceVolume() const
{
	TArray<AActor*> Overlapping;
	GetOwner()->GetOverlappingActors(Overlapping, ALCOFootstepSurfaceVolume::StaticClass());

	// 겹친 볼륨이 여러 개면 우선순위가 높은 것
	const ALCOFootstepSurfaceVolume* Best = nullptr;
	for (AActor* Actor : Overlapping)
	{
		const ALCOFootstepSurfaceVolume* Volume = Cast<ALCOFootstepSurfaceVolume>(Actor);
		if (Volume && (!Best || Volume->GetPriority() > Best->GetPriority()))
		{
			Best = Volume;
		}
	}

	return Best;
}
