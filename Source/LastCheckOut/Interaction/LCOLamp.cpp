#include "Interaction/LCOLamp.h"
#include "Interaction/LCOInteractComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

ALCOLamp::ALCOLamp()
{
	Body = CreateDefaultSubobject<ULCOInteractComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Body);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(20.f);
	Light->SetAttenuationRadius(500.f);
	Light->SetLightColor(FLinearColor(1.f, 0.82f, 0.6f));

	TurnOnPrompt = NSLOCTEXT("LCOInteraction", "LampTurnOnPrompt", "불 켜기");
	TurnOffPrompt = NSLOCTEXT("LCOInteraction", "LampTurnOffPrompt", "불 끄기");
}

void ALCOLamp::BeginPlay()
{
	OnSwitchChanged.AddDynamic(this, &ALCOLamp::HandleSwitchChanged);

	Super::BeginPlay();

	ApplyLightState();
}

void ALCOLamp::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnSwitchChanged.RemoveDynamic(this, &ALCOLamp::HandleSwitchChanged);

	Super::EndPlay(EndPlayReason);
}

void ALCOLamp::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	ApplyLightState();
}

void ALCOLamp::HandleSwitchChanged(ALCOSwitch* Switch, bool bNewIsOn)
{
	ApplyLightState();
}

void ALCOLamp::ApplyLightState()
{
	TInlineComponentArray<ULightComponent*> Lights(this);
	for (ULightComponent* LightComponent : Lights)
	{
		LightComponent->SetVisibility(bIsOn);
	}

	UMaterialInterface* const BulbMaterial = bIsOn ? LightOnMaterial : LightOffMaterial;
	if (BulbMaterial && BulbMaterialIndex < Body->GetNumMaterials())
	{
		Body->SetMaterial(BulbMaterialIndex, BulbMaterial);
	}
}
