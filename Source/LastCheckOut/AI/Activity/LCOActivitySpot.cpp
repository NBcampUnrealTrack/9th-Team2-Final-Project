#include "AI/Activity/LCOActivitySpot.h"

#include "Components/ArrowComponent.h"
#include "Components/TextRenderComponent.h"

ALCOActivitySpot::ALCOActivitySpot()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(Root);
	Arrow->ArrowSize = 1.5f;

	NameLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NameLabel"));
	NameLabel->SetupAttachment(Root);
	NameLabel->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	NameLabel->SetHorizontalAlignment(EHTA_Center);
	NameLabel->SetWorldSize(30.f);
	NameLabel->SetTextRenderColor(FColor::Yellow);
	NameLabel->SetHiddenInGame(true);

	// 기본 동작: 슬롯으로 이동 -> 슬롯 방향으로 돌기 -> 3초 대기
	FLCOActivityStep MoveStep;
	MoveStep.Type = ELCOActivityStepType::MoveToSlot;
	Steps.Add(MoveStep);

	FLCOActivityStep FaceStep;
	FaceStep.Type = ELCOActivityStepType::FaceSlotDirection;
	Steps.Add(FaceStep);

	FLCOActivityStep WaitStep;
	WaitStep.Type = ELCOActivityStepType::Wait;
	WaitStep.Duration = 3.f;
	Steps.Add(WaitStep);
}

bool ALCOActivitySpot::TryReserve(AActor* User)
{
	if (Occupant.IsValid() && Occupant.Get() != User)
	{
		return false;
	}

	Occupant = User;
	return true;
}

void ALCOActivitySpot::Release(AActor* User)
{
	if (Occupant.Get() == User)
	{
		Occupant.Reset();
	}
}

FString ALCOActivitySpot::GetDisplayName() const
{
	return ActivityName.IsNone() ? GetName() : ActivityName.ToString();
}

void ALCOActivitySpot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (NameLabel)
	{
		NameLabel->SetText(FText::FromString(GetDisplayName()));
	}
}

#if WITH_EDITOR
EDataValidationResult ALCOActivitySpot::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	const FString Name = GetDisplayName();
	auto AddInvalid = [&Context, &Result, &Name](int32 StepIndex, const TCHAR* Message)
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Steps[%d] %s"), *Name, StepIndex, Message)));
		Result = EDataValidationResult::Invalid;
	};

	if (Steps.IsEmpty())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Steps가 비어 있습니다. NPC가 이 지점에서 할 일이 없습니다."), *Name)));
		Result = EDataValidationResult::Invalid;
	}

	if (AcceptRadius <= 0.f)
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: AcceptRadius가 0 이하입니다. NPC가 도착했다고 판정되지 않습니다."), *Name)));
		Result = EDataValidationResult::Invalid;
	}

	for (int32 Index = 0; Index < Steps.Num(); ++Index)
	{
		const FLCOActivityStep& Step = Steps[Index];
		switch (Step.Type)
		{
		case ELCOActivityStepType::PlayMontage:
			if (!Step.Montage)
			{
				AddInvalid(Index, TEXT("PlayMontage인데 Montage가 비어 있습니다."));
			}
			break;

		case ELCOActivityStepType::Wait:
		case ELCOActivityStepType::FacePlayer:
			if (Step.Duration < 0.f)
			{
				AddInvalid(Index, TEXT("Duration이 음수입니다."));
			}
			break;

		case ELCOActivityStepType::WaitUntilPlayerNear:
		case ELCOActivityStepType::WaitUntilPlayerFar:
			if (Step.Distance <= 0.f)
			{
				AddInvalid(Index, TEXT("Distance가 0 이하입니다."));
			}
			break;

		case ELCOActivityStepType::OpenDoor:
		case ELCOActivityStepType::CloseDoor:
			if (!LinkedDoor)
			{
				// 런타임은 문이 없으면 기다리지 않고 넘어가므로 오류가 아니라 경고로 둔다.
				Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Steps[%d] 문 동작인데 LinkedDoor가 비어 있습니다. (실행 시 건너뜁니다)"), *Name, Index)));
			}
			if (Step.Duration < 0.f)
			{
				AddInvalid(Index, TEXT("Duration이 음수입니다."));
			}
			break;

		case ELCOActivityStepType::GrabProp:
			if (!LinkedProp)
			{
				// 런타임은 물건이 없으면 경고만 남기고 넘어가므로 오류가 아니라 경고로 둔다.
				Context.AddWarning(FText::FromString(FString::Printf(TEXT("%s: Steps[%d] GrabProp인데 LinkedProp이 비어 있습니다. (실행 시 건너뜁니다)"), *Name, Index)));
			}
			if (Step.Duration < 0.f)
			{
				AddInvalid(Index, TEXT("Duration이 음수입니다."));
			}
			break;

		case ELCOActivityStepType::ReleaseProp:
			if (Step.Duration < 0.f)
			{
				AddInvalid(Index, TEXT("Duration이 음수입니다."));
			}
			break;

		default:
			break;
		}
	}

	return Result;
}

void ALCOActivitySpot::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(ALCOActivitySpot, ActivityName) && !ActivityName.IsNone())
	{
		SetActorLabel(ActivityName.ToString());
	}
}
#endif
