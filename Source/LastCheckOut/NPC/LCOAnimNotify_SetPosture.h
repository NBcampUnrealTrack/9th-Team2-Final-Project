#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "NPC/LCONPCBase.h"
#include "LCOAnimNotify_SetPosture.generated.h"

// 노티파이가 바꾸는 대상
UENUM(BlueprintType)
enum class ENPCPostureNotifyMode : uint8
{
	PostureAndSeatLock UMETA(DisplayName = "자세 + 충돌 잠금"),  // 자세를 바꾸고, 앉기면 잠금을 켜고 서기면 끈다
	PostureOnly        UMETA(DisplayName = "자세만"),            // 자세 값만 바꾼다
	SeatLockOnly       UMETA(DisplayName = "충돌 잠금만")        // 앉기=잠금 켬, 서기=잠금 끔. 자세 값은 그대로
};

// 몽타주의 원하는 지점에서 NPC의 기본 자세(서기/앉기)를 바꾼다.
// 앉기 몽타주는 끝 근처에 Sitting, 일어서기 몽타주는 시작에 Standing을 두면 몽타주가 블렌드 아웃되기 전에 자세가 바뀌어 튀지 않는다.
// 앉는 동안 의자에 밀리지 않으려면: 앉기 몽타주 시작에 (Sitting, 충돌 잠금만), 일어서기 몽타주 시작에 (Standing, 자세만), 끝에 (Standing, 충돌 잠금만)을 둔다.
UCLASS(meta = (DisplayName = "NPC 자세 변경"))
class LASTCHECKOUT_API ULCOAnimNotify_SetPosture : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

protected:
	// 이 노티파이 시점에 바꿀 자세
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Posture")
	ENPCPosture Posture = ENPCPosture::Sitting;

	// 자세와 충돌 잠금 중 무엇을 바꿀지. 기본값은 기존 동작(둘 다)이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Posture")
	ENPCPostureNotifyMode Mode = ENPCPostureNotifyMode::PostureAndSeatLock;
};
