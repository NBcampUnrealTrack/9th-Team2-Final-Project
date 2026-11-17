#include "NPC/LCOAnimNotify_KickDoor.h"

#include "Components/SkeletalMeshComponent.h"
#include "NPC/LCOCaretaker.h"

void ULCOAnimNotify_KickDoor::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (ALCOCaretaker* Caretaker = MeshComp ? Cast<ALCOCaretaker>(MeshComp->GetOwner()) : nullptr)
	{
		Caretaker->NotifyKickImpact();
	}
}

FString ULCOAnimNotify_KickDoor::GetNotifyName_Implementation() const
{
	return TEXT("KickDoor");
}
