#include "Interaction/LCODoubleDoor.h"
#include "Interaction/LCOInteractComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALCODoubleDoor::ALCODoubleDoor()
{
	// Open() / Close()가 비가상이라 열림 상태 변화를 Tick에서 감지 (애니메이션이 끝나면 각도 계산은 건너뜀)
	PrimaryActorTick.bCanEverTick = true;

	LeftHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHinge"));
	LeftHinge->SetupAttachment(RootComponent);

	LeftDoor = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("LeftDoor"));
	LeftDoor->SetupAttachment(LeftHinge);

	RightHinge = CreateDefaultSubobject<USceneComponent>(TEXT("RightHinge"));
	RightHinge->SetupAttachment(RootComponent);

	RightDoor = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("RightDoor"));
	RightDoor->SetupAttachment(RightHinge);

	OpenPrompt = NSLOCTEXT("LCOInteraction", "DoubleDoorOpenPrompt", "문 열기");
	ClosePrompt = NSLOCTEXT("LCOInteraction", "DoubleDoorClosePrompt", "문 닫기");

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultOpenSound(TEXT("/Game/Audio/SFX/Door/SFX_Door_Open.SFX_Door_Open"));
	if (DefaultOpenSound.Succeeded())
	{
		DoorOpenSound = DefaultOpenSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultCloseSound(TEXT("/Game/Audio/SFX/Door/SFX_Door_Close.SFX_Door_Close"));
	if (DefaultCloseSound.Succeeded())
	{
		DoorCloseSound = DefaultCloseSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		DoorSoundAttenuation = DefaultAttenuation.Object;
	}
}

void ALCODoubleDoor::BeginPlay()
{
	Super::BeginPlay();

	SnapDoorsToState();
}

void ALCODoubleDoor::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	SnapDoorsToState();
}

void ALCODoubleDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bOpen = IsOpen();

	if (bOpen != bDoorShownOpen)
	{
		bDoorShownOpen = bOpen;

		if (USoundBase* Sound = bOpen ? DoorOpenSound.Get() : DoorCloseSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, DoorSoundAttenuation);
		}
	}

	const float Target = bOpen ? 1.f : 0.f;
	if (DoorAlpha == Target)
	{
		return;
	}

	DoorAlpha = FMath::FInterpConstantTo(DoorAlpha, Target, DeltaSeconds, 1.f / SwingDuration);
	ApplyDoorAlpha();
}

void ALCODoubleDoor::SnapDoorsToState()
{
	bDoorShownOpen = IsOpen();
	DoorAlpha = bDoorShownOpen ? 1.f : 0.f;
	ApplyDoorAlpha();
}

void ALCODoubleDoor::ApplyDoorAlpha()
{
	// 처음엔 빠르고 끝으로 갈수록 천천히
	const float Eased = FMath::InterpEaseOut(0.f, 1.f, DoorAlpha, 2.f);
	LeftHinge->SetRelativeRotation(FRotator(0.f, LeftOpenYaw * Eased, 0.f));
	RightHinge->SetRelativeRotation(FRotator(0.f, RightOpenYaw * Eased, 0.f));
}
