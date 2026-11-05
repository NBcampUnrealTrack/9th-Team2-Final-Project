#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "LCOAnimNotify_KickDoor.generated.h"

// 관리인이 문을 차는 모션에서 발이 문에 닿는 프레임에 둔다. 그 순간 문이 열린다.
// 노티파이가 없는 모션은 관리인의 KickImpactDelay(시간)나 모션 끝에서 문이 열린다.
UCLASS(meta = (DisplayName = "관리인 문 차기"))
class LASTCHECKOUT_API ULCOAnimNotify_KickDoor : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
