#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "LCOInteractComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInteracted, ULCOInteractComponent*, Component, AActor*, Interactor);

// 바라볼 때 외곽선을 표시할 대상
UENUM(BlueprintType)
enum class ELCOHighlightTarget : uint8
{
	// 이 컴포넌트만 (버튼이 여러 개인 퍼즐 등)
	Self        UMETA(DisplayName = "Self"),

	// 소유 액터의 모든 메시 (메시가 여러 개인 오브젝트, NPC, 문, 전화기 등)
	OwnerActor  UMETA(DisplayName = "Owner Actor")
};

// 공통 상호작용 컴포넌트 (퍼즐, 문, 전화기 등 모든 상호작용 대상에 사용)
// StaticMeshComponent를 상속하므로 메시, 크기(Scale), 재질을 디테일 패널에서 자유롭게 변경 가능
// 플레이어가 Interact()를 호출하면 연결된 대상(ILCOInteractionReceiver 구현 액터)에 상호작용을 전달한다
UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOInteractComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	ULCOInteractComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 플레이어에서 상호작용 키 입력 시 호출. 대상에 전달되면 true 반환
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool Interact(AActor* Interactor);

	// 현재 상호작용 가능한 상태인지 확인 (UI 표시 여부 판단에도 사용)
	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool CanInteract(AActor* Interactor) const;

	// 플레이어가 바라볼 때 / 시선을 뗄 때 호출 (외곽선 강조용)
	// HighlightTarget에 따라 이 컴포넌트 또는 소유 액터의 모든 메시에 CustomDepth를 켜고 끔
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void SetFocused(bool bFocused);

	static void AddSenseOutline(UPrimitiveComponent* Primitive, int32 StencilValue);
	static void RemoveSenseOutline(TWeakObjectPtr<UPrimitiveComponent> Primitive);

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void SetInteractionEnabled(bool bEnabled);

	// 상호작용을 전달할 대상. LinkedTarget이 없으면 Owner 액터를 사용
	// 대상이 ILCOInteractionReceiver를 구현하지 않았다면 nullptr 반환
	UFUNCTION(BlueprintPure, Category = "Interaction")
	AActor* GetInteractionTarget() const;

	UFUNCTION(BlueprintPure, Category = "Interaction")
	FName GetInputID() const { return InputID; }

	// 판정 전용 컴포넌트인지 (bHitboxOnly)
	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool IsHitboxOnly() const { return bHitboxOnly; }

	// 기본 서브오브젝트를 구성할 때 판정 전용 여부를 지정한다.
	void SetHitboxOnly(bool bInHitboxOnly) { bHitboxOnly = bInHitboxOnly; }

	// 외부 액터 강조를 사용한다. 빈 목록이면 Self / Owner Actor도 강조하지 않는다.
	void SetHighlightActors(const TArray<TObjectPtr<AActor>>& Actors)
	{
		ExternalHighlightActors = Actors;
		bUseExternalHighlightActors = true;
	}

	// UI에 표시할 상호작용 문구. 대상이 상태별 문구를 주면 그 문구를, 아니면 기본 문구(InteractPrompt)를 반환
	// Interactor를 넘기면 보는 사람에 따른 문구(열쇠 보유 여부 등)까지 반영
	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetInteractPrompt(AActor* Interactor = nullptr) const;

	// 상호작용 성공 시 호출 (사운드, 버튼 눌림 애니메이션 등 연출용)
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnInteracted OnInteracted;

protected:
	// 상호작용을 전달할 대상 (ILCOInteractionReceiver 구현 액터)
	// 레벨에 배치된 인스턴스의 디테일 패널에서 지정. 비워두면 Owner 액터에 전달
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<AActor> LinkedTarget;

	// 대상에서 어떤 입력인지 구분하기 위한 ID (예: 버튼 순서 퍼즐의 "Red", "Blue")
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName InputID;

	// 바라볼 때 UI에 표시할 문구 (예: "조사하기", "문 열기", "전화 걸기")
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FText InteractPrompt;

	// false면 상호작용 불가
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bInteractionEnabled = true;

	// 바라볼 때 외곽선을 표시할 대상
	// Self: 이 컴포넌트만 / Owner Actor: 소유 액터의 모든 메시 (이 컴포넌트를 숨겨 둔 NPC 등은 Owner Actor 사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	ELCOHighlightTarget HighlightTarget = ELCOHighlightTarget::Self;

	// 조준 중 대상의 월드 위치 / 회전이 변하면 외곽선을 잠시 숨긴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Highlight")
	bool bHideOutlineWhileMoving = true;

	// 움직임이 멈춘 뒤 외곽선을 다시 표시하기까지의 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Highlight", meta = (ClampMin = "0.0", Units = "s", EditCondition = "bHideOutlineWhileMoving"))
	float HighlightRestoreDelay = 0.1f;

	// 판정 전용 (상호작용 범위를 넓히는 보이지 않는 박스 등)
	// - 게임 중에는 숨김 (콜리전은 그대로 → 라인트레이스에 감지됨)
	// - 바라보면 자기 대신, 같은 액터에서 InputID가 같은 일반 LCOInteract에 외곽선 표시 (없으면 소유 액터 전체)
	// - 퍼즐에는 같은 InputID로 전달되므로 원래 칸 / 버튼을 누른 것과 똑같이 동작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bHitboxOnly = false;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 약한 참조를 사용해 외부 액터 / 컴포넌트가 먼저 제거되어도 안전하게 추적한다.
	struct FHighlightMotionState
	{
		TWeakObjectPtr<UPrimitiveComponent> Primitive;
		FTransform PreviousTransform = FTransform::Identity;
		float StationaryTime = 0.f;
		bool bHiddenForMovement = false;
	};

	void GatherHighlightPrimitives(TArray<UPrimitiveComponent*>& OutPrimitives);
	void ClearHighlightTracking();

	TArray<FHighlightMotionState> HighlightMotionStates;
	bool bHighlightRequested = false;

	bool bUseExternalHighlightActors = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> ExternalHighlightActors;
};
