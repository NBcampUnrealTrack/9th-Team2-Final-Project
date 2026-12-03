#include "Interaction/LCOSwingDoorContainer.h"
#include "Interaction/LCOInteractComponent.h"
#include "UI/LCOContainerWidget.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALCOSwingDoorContainer::ALCOSwingDoorContainer()
{
	// 문 애니메이션 중에만 실질적인 작업을 함 (UI를 닫아 Close()될 때도 감지해야 하므로 Tick 유지)
	PrimaryActorTick.bCanEverTick = true;

	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);

	Door = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("Door"));
	Door->SetupAttachment(Hinge);
	// 열리는 문이 플레이어를 밀거나 막지 않도록 Pawn만 통과 (상호작용 트레이스 / 카메라는 그대로 막음)
	Door->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	InteractionCooldown = 0.5f;

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultOpenSound(TEXT("/Game/Audio/SFX/Door/SFX_Metal_Door_Open.SFX_Metal_Door_Open"));
	if (DefaultOpenSound.Succeeded())
	{
		DoorOpenSound = DefaultOpenSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultCloseSound(TEXT("/Game/Audio/SFX/Door/SFX_Metal_Door_Close.SFX_Metal_Door_Close"));
	if (DefaultCloseSound.Succeeded())
	{
		DoorCloseSound = DefaultCloseSound.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuation(TEXT("/Game/Audio/SFX/ATT_SFX_Default.ATT_SFX_Default"));
	if (DefaultAttenuation.Succeeded())
	{
		DoorSoundAttenuation = DefaultAttenuation.Object;
	}

	static ConstructorHelpers::FClassFinder<ULCOContainerWidget> DefaultWidgetClass(TEXT("/Game/UI/Inventory/WBP_Container"));
	if (DefaultWidgetClass.Succeeded())
	{
		ContainerWidgetClass = DefaultWidgetClass.Class;
	}
}

void ALCOSwingDoorContainer::BeginPlay()
{
	Super::BeginPlay();

	SnapDoorToState();
}

void ALCOSwingDoorContainer::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	SnapDoorToState();
}

void ALCOSwingDoorContainer::HandleUnlockedInteraction(AActor* Interactor)
{
	Super::HandleUnlockedInteraction(Interactor);

	if (!ContainerWidgetClass || !IsOpen())
	{
		return;
	}

	if (!ContainerWidget)
	{
		const APawn* Pawn = Cast<APawn>(Interactor);
		APlayerController* PlayerController = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
		if (!PlayerController)
		{
			PlayerController = UGameplayStatics::GetPlayerController(this, 0);
		}

		if (!PlayerController)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOSwingDoorContainer] %s: no PlayerController to open container UI"), *GetName());
			return;
		}

		ContainerWidget = CreateWidget<ULCOContainerWidget>(PlayerController, ContainerWidgetClass);
	}

	if (ContainerWidget)
	{
		ContainerWidget->OpenContainer(this, Interactor);
	}
}

void ALCOSwingDoorContainer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bOpen = IsOpen();

	// 열림 상태가 바뀐 순간 소리 (Open / Close는 부모에서 비가상이라 여기서 감지)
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

void ALCOSwingDoorContainer::SnapDoorToState()
{
	bDoorShownOpen = IsOpen();
	DoorAlpha = bDoorShownOpen ? 1.f : 0.f;
	ApplyDoorAlpha();
}

void ALCOSwingDoorContainer::ApplyDoorAlpha()
{
	// 천천히 출발해서 천천히 멈춤 (손으로 여닫는 느낌)
	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, DoorAlpha, 2.f);
	Hinge->SetRelativeRotation(FRotator(0.f, OpenYaw * Eased, 0.f));
}
