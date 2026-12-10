#include "UI/LCOMainMenuBellboyPeekSubsystem.h"

#include "Camera/CameraActor.h"
#include "Components/LightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"

namespace
{
	float ReadPeekSeconds(const AActor& Actor, FName Name, float DefaultSeconds)
	{
		const FNumericProperty* Property = FindFProperty<FNumericProperty>(Actor.GetClass(), Name);
		if (Property && Property->IsFloatingPoint())
		{
			const double Seconds = Property->GetFloatingPointPropertyValue(
				Property->ContainerPtrToValuePtr<void>(&Actor));
			if (FMath::IsFinite(Seconds))
			{
				return static_cast<float>(FMath::Max(0.0, Seconds));
			}
		}

		return DefaultSeconds;
	}
}

bool ULCOMainMenuBellboyPeekSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer
		&& UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName())) == TEXT("MainMenu_Test");
}

TStatId ULCOMainMenuBellboyPeekSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULCOMainMenuBellboyPeekSubsystem, STATGROUP_Tickables);
}

void ULCOMainMenuBellboyPeekSubsystem::SetupBellboyPeek()
{
	static const FName MenuCameraTag(TEXT("MainMenuCamera"));
	TArray<AActor*> Cameras;
	UGameplayStatics::GetAllActorsOfClassWithTag(GetWorld(), ACameraActor::StaticClass(), MenuCameraTag, Cameras);
	if (Cameras.IsEmpty())
	{
		return;
	}
	const AActor* Camera = Cameras[0];

	static const FName BellboyPeekTag(TEXT("MainMenuBellboyPeek"));
	TArray<AActor*> Bellboys;
	UGameplayStatics::GetAllActorsWithTag(GetWorld(), BellboyPeekTag, Bellboys);
	if (Bellboys.IsEmpty())
	{
		return;
	}

	AActor* Bellboy = Bellboys[0];
	static const FName FlickerMaterialName(TEXT("M_LF_LampFlicker"));
	ULightComponent* NearestLamp = nullptr;
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (TActorIterator<APointLight> It(GetWorld()); It; ++It)
	{
		ULightComponent* Light = It->GetLightComponent();
		if (!Light || Light->Mobility != EComponentMobility::Movable || !Light->LightFunctionMaterial
			|| Light->LightFunctionMaterial->GetFName() != FlickerMaterialName)
		{
			continue;
		}

		const double DistanceSquared = FVector::DistSquared(Light->GetComponentLocation(), Bellboy->GetActorLocation());
		if (DistanceSquared < NearestDistanceSquared)
		{
			NearestDistanceSquared = DistanceSquared;
			NearestLamp = Light;
		}
	}
	if (!NearestLamp)
	{
		return;
	}

	// These optional variables are instance-editable on the tagged bellboy Blueprint.
	PeekOutSeconds = ReadPeekSeconds(*Bellboy, FName(TEXT("PeekOutSeconds")), PeekOutSeconds);
	PeekHoldSeconds = ReadPeekSeconds(*Bellboy, FName(TEXT("PeekHoldSeconds")), PeekHoldSeconds);
	PeekInSeconds = ReadPeekSeconds(*Bellboy, FName(TEXT("PeekInSeconds")), PeekInSeconds);
	BellboyRevealLocation = Bellboy->GetActorLocation();
	BellboyRetractOffset = Camera->GetActorRightVector().GetSafeNormal2D() * -18.0;
	Bellboy->SetActorLocation(BellboyRevealLocation + BellboyRetractOffset);
	Bellboy->SetActorHiddenInGame(true);
	Bellboy->SetActorEnableCollision(false);
	BellboyPeekActor = Bellboy;

	PeekLamp = NearestLamp;
	OriginalLampIntensity = NearestLamp->Intensity;
	OriginalLampFunction = NearestLamp->LightFunctionMaterial;
	// Drive the lamp and the reveal together using the existing light function's pattern.
	NearestLamp->SetLightFunctionMaterial(nullptr);
}

void ULCOMainMenuBellboyPeekSubsystem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UWorld* World = GetWorld();
	if (!World->HasBegunPlay())
	{
		return;
	}

	const float Time = World->GetTimeSeconds();
	if (!PeekLamp.IsValid() && Time >= NextBindingAttempt && Time <= 10.f)
	{
		SetupBellboyPeek();
		NextBindingAttempt = Time + 0.25f;
	}

	ULightComponent* Lamp = PeekLamp.Get();
	if (!Lamp)
	{
		return;
	}
	const float Sample = FMath::FloorToFloat(Time * 14.f);
	const float Noise = FMath::Sin(Sample * 12.9898f) * 43758.5453f;
	const float Random = Noise - FMath::FloorToFloat(Noise);
	const bool bInFlickerBurst = FMath::Sin(Time * 0.9f) * FMath::Sin(Time * 0.37f + 1.3f) >= 0.55f;
	const bool bDimmed = bInFlickerBurst && Random >= 0.4f;
	const float Wobble = 0.95f + 0.05f * FMath::Sin(Time * 7.3f) * FMath::Sin(Time * 2.1f);
	const float Intensity = OriginalLampIntensity * Wobble * (bDimmed ? 0.12f + 0.5f * Random : 1.f);
	if (!FMath::IsNearlyEqual(Lamp->Intensity, Intensity, OriginalLampIntensity * 0.005f))
	{
		Lamp->SetIntensity(Intensity);
	}

	AActor* Bellboy = BellboyPeekActor.Get();
	if (!bInFlickerBurst)
	{
		bPeekedThisBurst = false;
	}
	if (Bellboy && bInFlickerBurst && bLampWasDimmed && !bDimmed && !bPeekedThisBurst)
	{
		BellboyPeekStartTime = Time;
		bPeekedThisBurst = true;
	}
	bLampWasDimmed = bDimmed;

	if (!Bellboy || BellboyPeekStartTime < 0.f)
	{
		return;
	}

	const float Elapsed = Time - BellboyPeekStartTime;
	const float PeekDuration = PeekOutSeconds + PeekHoldSeconds + PeekInSeconds;
	const bool bFinished = Elapsed >= PeekDuration;
	const float SlideOut = PeekOutSeconds > 0.f ? FMath::SmoothStep(0.f, PeekOutSeconds, Elapsed) : 1.f;
	const float SlideIn = PeekInSeconds > 0.f ? FMath::SmoothStep(0.f, PeekInSeconds, PeekDuration - Elapsed) : 1.f;
	const float Reveal = bFinished ? 0.f : SlideOut * SlideIn;
	Bellboy->SetActorLocation(BellboyRevealLocation + BellboyRetractOffset * (1.f - Reveal));
	Bellboy->SetActorHiddenInGame(bFinished);
	if (bFinished)
	{
		BellboyPeekStartTime = -1.f;
	}
}

void ULCOMainMenuBellboyPeekSubsystem::Deinitialize()
{
	if (ULightComponent* Lamp = PeekLamp.Get())
	{
		Lamp->SetIntensity(OriginalLampIntensity);
		Lamp->SetLightFunctionMaterial(OriginalLampFunction);
	}
	if (AActor* Bellboy = BellboyPeekActor.Get())
	{
		Bellboy->SetActorHiddenInGame(true);
		Bellboy->SetActorLocation(BellboyRevealLocation);
	}

	Super::Deinitialize();
}
