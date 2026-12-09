#include "LCOInteractComponent.h"
#include "LCOInteractionReceiver.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Localization/LCOLocalizationSubsystem.h"
#include "UObject/ConstructorHelpers.h"

ULCOInteractComponent::ULCOInteractComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Timeline / 물리 / 액터 이동이 반영된 최종 월드 트랜스폼을 검사한다.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	// 플레이어 라인트레이스(Visibility 채널)에 감지되도록 충돌 설정
	SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	// 추가하자마자 보이도록 기본 메시를 Cube로 설정 (BP에서 다른 메시로 변경 가능)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultMesh.Succeeded())
	{
		SetStaticMesh(DefaultMesh.Object);
	}

	InteractPrompt = NSLOCTEXT("LCOInteraction", "DefaultInteractPrompt", "조사하기");
}

bool ULCOInteractComponent::Interact(AActor* Interactor)
{
	// 대상 연결 누락은 실제 상호작용 시점에만 경고 (CanInteract는 매 프레임 호출되므로 로그 생략)
	if (!GetInteractionTarget())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOInteract] %s (%s): Target %s does not implement ILCOInteractionReceiver"),
			*GetName(), *GetNameSafe(GetOwner()), *GetNameSafe(IsValid(LinkedTarget) ? LinkedTarget.Get() : GetOwner()));
		return false;
	}

	if (!CanInteract(Interactor))
	{
		return false;
	}

	AActor* Target = GetInteractionTarget();

	UE_LOG(LogTemp, Log, TEXT("[LCOInteract] %s -> %s (InputID: %s)"),
		*GetName(), *Target->GetName(), *InputID.ToString());

	OnInteracted.Broadcast(this, Interactor);

	// 대상에 상호작용 전달
	ILCOInteractionReceiver::Execute_HandleInteraction(Target, this, Interactor);
	return true;
}

bool ULCOInteractComponent::CanInteract(AActor* Interactor) const
{
	if (!bInteractionEnabled)
	{
		return false;
	}

	AActor* Target = GetInteractionTarget();
	if (!Target)
	{
		return false;
	}

	return !ILCOInteractionReceiver::Execute_IsInteractionLocked(Target, const_cast<ULCOInteractComponent*>(this), Interactor);
}

FText ULCOInteractComponent::GetInteractPrompt(AActor* Interactor) const
{
	FText Prompt = InteractPrompt;
	// 대상이 상태별 문구를 주면 우선 사용
	if (AActor* Target = GetInteractionTarget())
	{
		const FText TargetPrompt = ILCOInteractionReceiver::Execute_GetInteractionPrompt(Target, const_cast<ULCOInteractComponent*>(this), Interactor);
		if (!TargetPrompt.IsEmpty())
		{
			Prompt = TargetPrompt;
		}
	}

	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const ULCOLocalizationSubsystem* Localization = GameInstance ? GameInstance->GetSubsystem<ULCOLocalizationSubsystem>() : nullptr;
	return Localization ? Localization->GetInteractionText(Prompt) : Prompt;
}

void ULCOInteractComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bHitboxOnly)
	{
		SetHiddenInGame(true);
		SetCastShadow(false);
	}
}

namespace
{
	struct FSenseOutlineState
	{
		int32 Users = 0;
		bool bRestoreCustomDepth = false;
		int32 RestoreStencil = 0;
	};

	TMap<TWeakObjectPtr<UPrimitiveComponent>, FSenseOutlineState> SenseOutlines;

	void SetFocusedCustomDepth(UPrimitiveComponent* Primitive, bool bEnabled)
	{
		if (FSenseOutlineState* State = SenseOutlines.Find(Primitive))
		{
			State->bRestoreCustomDepth = bEnabled;
			return;
		}
		Primitive->SetRenderCustomDepth(bEnabled);
	}
}

void ULCOInteractComponent::AddSenseOutline(UPrimitiveComponent* Primitive, int32 StencilValue)
{
	FSenseOutlineState& State = SenseOutlines.FindOrAdd(Primitive);
	if (State.Users++ == 0)
	{
		State.bRestoreCustomDepth = Primitive->bRenderCustomDepth;
		State.RestoreStencil = Primitive->CustomDepthStencilValue;
		Primitive->SetRenderCustomDepth(true);
	}
	Primitive->SetCustomDepthStencilValue(StencilValue);
}

void ULCOInteractComponent::RemoveSenseOutline(TWeakObjectPtr<UPrimitiveComponent> Primitive)
{
	FSenseOutlineState* State = SenseOutlines.Find(Primitive);
	if (!State || --State->Users > 0) return;

	if (UPrimitiveComponent* Mesh = Primitive.Get())
	{
		Mesh->SetCustomDepthStencilValue(State->RestoreStencil);
		Mesh->SetRenderCustomDepth(State->bRestoreCustomDepth);
	}
	SenseOutlines.Remove(Primitive);
}

void ULCOInteractComponent::SetFocused(bool bFocused)
{
	TArray<UPrimitiveComponent*> Primitives;
	GatherHighlightPrimitives(Primitives);

	if (!bFocused)
	{
		ClearHighlightTracking();
		// 포커스 중 대상 설정이 변경됐거나 처음부터 꺼진 경우에도 기존 끄기 동작을 유지한다.
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			SetFocusedCustomDepth(Primitive, false);
		}
		return;
	}

	// 재호출되어도 기존 대상의 숨김 상태와 정지 시간을 유지한다.
	TArray<FHighlightMotionState> PreviousStates = MoveTemp(HighlightMotionStates);
	bHighlightRequested = true;
	HighlightMotionStates.Reserve(Primitives.Num());
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		FHighlightMotionState& State = HighlightMotionStates.AddDefaulted_GetRef();
		const FHighlightMotionState* PreviousState = PreviousStates.FindByPredicate(
			[Primitive](const FHighlightMotionState& Entry) { return Entry.Primitive.Get() == Primitive; });
		if (PreviousState)
		{
			State = *PreviousState;
		}
		else
		{
			State.Primitive = Primitive;
			State.PreviousTransform = Primitive->GetComponentTransform();
		}
		if (!bHideOutlineWhileMoving)
		{
			State.bHiddenForMovement = false;
			State.StationaryTime = 0.f;
		}
		SetFocusedCustomDepth(Primitive, !State.bHiddenForMovement);
	}
	for (const FHighlightMotionState& State : PreviousStates)
	{
		if (UPrimitiveComponent* Primitive = State.Primitive.Get())
		{
			if (!Primitives.Contains(Primitive))
			{
				SetFocusedCustomDepth(Primitive, false);
			}
		}
	}
	SetComponentTickEnabled(bHideOutlineWhileMoving && !HighlightMotionStates.IsEmpty());
}

void ULCOInteractComponent::GatherHighlightPrimitives(TArray<UPrimitiveComponent*>& OutPrimitives)
{
	const auto AddActorPrimitives = [&OutPrimitives](AActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return;
		}
		TInlineComponentArray<UPrimitiveComponent*> PrimitiveComponents(Actor);
		for (UPrimitiveComponent* Primitive : PrimitiveComponents)
		{
			OutPrimitives.AddUnique(Primitive);
		}
	};

	if (bUseExternalHighlightActors)
	{
		for (AActor* Actor : ExternalHighlightActors)
		{
			AddActorPrimitives(Actor);
		}
		return;
	}

	// 판정 전용: 같은 InputID의 일반 컴포넌트에 외곽선을 넘김
	if (bHitboxOnly && GetOwner())
	{
		bool bForwarded = false;

		TInlineComponentArray<ULCOInteractComponent*> InteractComponents(GetOwner());
		for (ULCOInteractComponent* Component : InteractComponents)
		{
			if (Component != this && !Component->bHitboxOnly && Component->InputID == InputID)
			{
				Component->GatherHighlightPrimitives(OutPrimitives);
				bForwarded = true;
			}
		}

		if (bForwarded)
		{
			return;
		}

		AddActorPrimitives(GetOwner());
		return;
	}

	// CustomDepth를 켜서 외곽선 포스트프로세스 머티리얼에서 사용
	if (HighlightTarget == ELCOHighlightTarget::Self || !GetOwner())
	{
		OutPrimitives.AddUnique(this);
		return;
	}

	// 소유 액터의 모든 메시 (숨겨진 컴포넌트나 충돌용 컴포넌트는 그려지지 않으므로 같이 켜도 영향 없음)
	AddActorPrimitives(GetOwner());
}

void ULCOInteractComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bHighlightRequested)
	{
		ClearHighlightTracking();
		return;
	}

	for (int32 Index = HighlightMotionStates.Num() - 1; Index >= 0; --Index)
	{
		FHighlightMotionState& State = HighlightMotionStates[Index];
		UPrimitiveComponent* Primitive = State.Primitive.Get();
		if (!Primitive)
		{
			HighlightMotionStates.RemoveAtSwap(Index);
			continue;
		}

		const FTransform CurrentTransform = Primitive->GetComponentTransform();
		const bool bMoved = FVector::DistSquared(CurrentTransform.GetLocation(), State.PreviousTransform.GetLocation()) >= FMath::Square(0.01)
			|| CurrentTransform.GetRotation().AngularDistance(State.PreviousTransform.GetRotation()) >= FMath::DegreesToRadians(0.01);
		State.PreviousTransform = CurrentTransform;

		if (!bHideOutlineWhileMoving)
		{
			if (State.bHiddenForMovement)
			{
				SetFocusedCustomDepth(Primitive, true);
			}
			State.bHiddenForMovement = false;
			State.StationaryTime = 0.f;
		}
		else if (bMoved)
		{
			SetFocusedCustomDepth(Primitive, false);
			State.bHiddenForMovement = true;
			State.StationaryTime = 0.f;
		}
		else if (State.bHiddenForMovement)
		{
			State.StationaryTime += DeltaTime;
			if (State.StationaryTime >= FMath::Max(0.f, HighlightRestoreDelay))
			{
				SetFocusedCustomDepth(Primitive, true);
				State.bHiddenForMovement = false;
				State.StationaryTime = 0.f;
			}
		}
	}

	if (!bHideOutlineWhileMoving || HighlightMotionStates.IsEmpty())
	{
		SetComponentTickEnabled(false);
	}
}

void ULCOInteractComponent::ClearHighlightTracking()
{
	bHighlightRequested = false;
	SetComponentTickEnabled(false);
	for (const FHighlightMotionState& State : HighlightMotionStates)
	{
		if (UPrimitiveComponent* Primitive = State.Primitive.Get())
		{
			SetFocusedCustomDepth(Primitive, false);
		}
	}
	HighlightMotionStates.Reset();
}

void ULCOInteractComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearHighlightTracking();
	Super::EndPlay(EndPlayReason);
}

void ULCOInteractComponent::SetInteractionEnabled(bool bEnabled)
{
	bInteractionEnabled = bEnabled;
}

AActor* ULCOInteractComponent::GetInteractionTarget() const
{
	AActor* Target = IsValid(LinkedTarget) ? LinkedTarget.Get() : GetOwner();

	// 대상이 인터페이스를 구현하지 않은 경우 (레벨 배치 시 연결 누락 등)
	if (!IsValid(Target) || !Target->Implements<ULCOInteractionReceiver>())
	{
		return nullptr;
	}

	return Target;
}
