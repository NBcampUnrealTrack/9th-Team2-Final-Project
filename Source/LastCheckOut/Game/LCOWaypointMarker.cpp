#include "Game/LCOWaypointMarker.h"

#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

ALCOWaypointMarker::ALCOWaypointMarker()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

#if WITH_EDITORONLY_DATA
	EditorSprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("EditorSprite"));
	if (EditorSprite)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> TargetIcon(TEXT("/Engine/EditorResources/S_TargetPoint.S_TargetPoint"));
		if (TargetIcon.Succeeded())
		{
			EditorSprite->SetSprite(TargetIcon.Get());
		}
		EditorSprite->SetupAttachment(RootComponent);
		EditorSprite->SetRelativeLocation(MarkerOffset);
		EditorSprite->bIsScreenSizeScaled = true;
	}
#endif
}

FVector ALCOWaypointMarker::GetMarkerBaseLocation() const
{
	return IsValid(TargetActor) ? TargetActor->GetActorLocation() : GetActorLocation();
}
