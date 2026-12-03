#include "Interaction/LCOSwingDoor.h"
#include "Interaction/LCOInteractComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALCOSwingDoor::ALCOSwingDoor()
{
	// Open / Close가 부모에서 비가상이라 상태 변화를 Tick에서 감지 (퍼즐 / 코드에서 Open()을 불러도 문이 움직이도록)
	PrimaryActorTick.bCanEverTick = true;

	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);

	Door = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("Door"));
	Door->SetupAttachment(Hinge);
	// 열리는 문이 플레이어를 밀거나 막지 않도록 Pawn만 통과 (상호작용 트레이스는 그대로 막음 → 닫힌 문 너머 아이템은 안 잡힘)
	Door->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	InteractionCooldown = 0.5f;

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

void ALCOSwingDoor::BeginPlay()
{
	Super::BeginPlay();

	SnapDoorToState();
}

void ALCOSwingDoor::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	SnapDoorToState();
}

void ALCOSwingDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bOpen = IsOpen();

	if (bOpen != bDoorShownOpen)
	{
		bDoorShownOpen = bOpen;

		if (USoundBase* Sound = bOpen ? DoorOpenSound.Get() : DoorCloseSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, Door->GetComponentLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, DoorSoundAttenuation);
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

void ALCOSwingDoor::SnapDoorToState()
{
	bDoorShownOpen = IsOpen();
	DoorAlpha = bDoorShownOpen ? 1.f : 0.f;
	ApplyDoorAlpha();
}

void ALCOSwingDoor::ApplyDoorAlpha()
{
	// 천천히 출발해서 천천히 멈춤 (손으로 여닫는 느낌)
	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, DoorAlpha, 2.f);
	Hinge->SetRelativeRotation(FRotator(0.f, OpenYaw * Eased, 0.f));
}
