#include "NPC/LCOAnimNotify_SetPosture.h"

#include "Components/SkeletalMeshComponent.h"

void ULCOAnimNotify_SetPosture::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	// 에디터 미리보기에는 NPC가 없으므로 캐스팅이 실패하면 아무것도 하지 않는다.
	if (ALCONPCBase* NPC = MeshComp ? Cast<ALCONPCBase>(MeshComp->GetOwner()) : nullptr)
	{
		switch (Mode)
		{
		case ENPCPostureNotifyMode::PostureOnly:
			NPC->SetPostureOnly(Posture);
			break;
		case ENPCPostureNotifyMode::SeatLockOnly:
			NPC->SetSeatLock(Posture == ENPCPosture::Sitting);
			break;
		default:
			NPC->SetPosture(Posture);
			break;
		}
	}
}

FString ULCOAnimNotify_SetPosture::GetNotifyName_Implementation() const
{
	const TCHAR* Target = Posture == ENPCPosture::Sitting ? TEXT("Sitting") : TEXT("Standing");
	switch (Mode)
	{
	case ENPCPostureNotifyMode::PostureOnly:
		return FString::Printf(TEXT("SetPosture(자세만): %s"), Target);
	case ENPCPostureNotifyMode::SeatLockOnly:
		return FString::Printf(TEXT("SeatLock(충돌 잠금만): %s"), Target);
	default:
		return FString::Printf(TEXT("SetPosture: %s"), Target);
	}
}
