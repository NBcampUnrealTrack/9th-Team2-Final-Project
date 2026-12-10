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

void ALCOWaypointMarker::PostLoad()
{
	Super::PostLoad();

	// 이전 버전의 CompleteWhenHasItem 값을 새 달성 조건으로 옮김 (기존 맵의 2단계 E01 마커 등)
	if (!CompleteWhenHasItem.IsNone())
	{
		if (CompleteCondition == ELCOWaypointCompleteCondition::None)
		{
			CompleteCondition = ELCOWaypointCompleteCondition::HasItem;
			CompleteValue = CompleteWhenHasItem;
		}
		CompleteWhenHasItem = NAME_None;
	}
}

FVector ALCOWaypointMarker::GetMarkerBaseLocation() const
{
	return IsValid(TargetActor) ? TargetActor->GetActorLocation() : GetActorLocation();
}
