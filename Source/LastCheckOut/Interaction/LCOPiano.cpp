#include "Interaction/LCOPiano.h"
#include "Interaction/LCOInteractComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALCOPiano::ALCOPiano()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Body = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);

	SlamPrompt = NSLOCTEXT("LCOInteraction", "PianoSlamPrompt", "피아노 치기");

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultSlamSound(TEXT("/Game/Audio/SFX/Piano/SFX_Piano_Slam.SFX_Piano_Slam"));
	if (DefaultSlamSound.Succeeded())
	{
		SlamSound = DefaultSlamSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		Attenuation = DefaultAttenuation.Object;
	}
}

void ALCOPiano::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	SlamInternal(Interactor);
}

FText ALCOPiano::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return SlamPrompt;
}

void ALCOPiano::Slam()
{
	SlamInternal(nullptr);
}

void ALCOPiano::SlamInternal(AActor* Interactor)
{
	if (!SlamSound)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPiano] %s has no SlamSound"), *GetName());
		return;
	}

	if (bStopPreviousSound && IsValid(LastAudio))
	{
		LastAudio->Stop();
	}

	const float Pitch = 1.0f + FMath::FRandRange(-PitchVariation, PitchVariation);
	LastAudio = UGameplayStatics::SpawnSoundAtLocation(this, SlamSound, Body->GetComponentLocation(), FRotator::ZeroRotator, VolumeMultiplier, Pitch, 0.0f, Attenuation);

	OnSlammed(Interactor);
}
