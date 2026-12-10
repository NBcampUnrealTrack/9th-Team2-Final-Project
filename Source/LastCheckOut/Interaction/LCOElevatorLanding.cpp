#include "Interaction/LCOElevatorLanding.h"
#include "Interaction/LCOElevator.h"
#include "Interaction/LCOInteractComponent.h"
#include "TimerManager.h"

ALCOElevatorLanding::ALCOElevatorLanding()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALCOElevatorLanding::BeginPlay()
{
	Super::BeginPlay();

	if (!IsValid(Elevator))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOElevatorLanding] %s has no Elevator"), *GetName());
		return;
	}

	MyFloorIndex = Elevator->FindFloorIndex(FloorID);
	if (MyFloorIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOElevatorLanding] %s: FloorID %s is not in %s"), *GetName(), *FloorID.ToString(), *Elevator->GetName());
		return;
	}

	Elevator->OnInitializedDelegate.AddUniqueDynamic(this, &ALCOElevatorLanding::HandleElevatorInitialized);
	Elevator->OnDoorsOpeningDelegate.AddUniqueDynamic(this, &ALCOElevatorLanding::HandleDoorsOpening);
	Elevator->OnDoorsClosingDelegate.AddUniqueDynamic(this, &ALCOElevatorLanding::HandleDoorsClosing);

	// 엘리베이터가 먼저 BeginPlay를 마쳤으면 초기화 알림을 이미 놓쳤으므로 현재 상태로 맞춤
	// (아직이면 엘리베이터 BeginPlay의 OnInitializedDelegate로 맞춰짐)
	if (Elevator->HasActorBegunPlay())
	{
		const bool bDoorsOpen = MatchesFloorAndDoorSide(Elevator->GetCurrentFloorIndex())
			&& Elevator->AreDoorsOpen();
		OnLandingInitialized(bDoorsOpen);
	}
	else
	{
		OnLandingInitialized(false);
	}
}

namespace
{
	// 호출 버튼 눌림 피드백: OnLandingCalled(소리 + Glow) 후 1초 뒤 Glow 끔
	void FlashCallButtonImpl(ALCOElevatorLanding* Landing, ULCOInteractComponent* Button)
	{
		if (!IsValid(Landing) || !IsValid(Button))
		{
			return;
		}

		static const FName GlowParam(TEXT("Glow"));
		TWeakObjectPtr<ULCOInteractComponent> WeakButton = Button;
		FTimerHandle PressFlashHandle;
		Landing->GetWorldTimerManager().SetTimer(PressFlashHandle, FTimerDelegate::CreateWeakLambda(Landing, [WeakButton]()
		{
			if (WeakButton.IsValid())
			{
				WeakButton->SetScalarParameterValueOnMaterials(GlowParam, 0.f);
			}
		}), 1.f, false);
	}
}

void ALCOElevatorLanding::HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor)
{
	if (!IsValid(Elevator))
	{
		return;
	}

	// 이미 이 층에 있으면 RequestFloor가 true여도 이동하지 않으므로 호출 알림 대신 짧은 버튼 피드백만
	// 이동/문 동작 중: 새 요청은 하지 않고 눌림 피드백만
	if (Elevator->GetElevatorState() != ELCOElevatorState::Idle)
	{
		// 이 층으로 오는 중이면 기존 호출처럼 켜 두고(문 열릴 때 꺼짐), 아니면 잠깐만 켬
		const bool bComingHere = Elevator->GetTargetFloorIndex() == MyFloorIndex
			&& Elevator->GetCurrentFloorIndex() != MyFloorIndex;
		if (bComingHere)
		{
			OnLandingCalled(SourceComponent);
		}
		else
		{
			OnLandingCalled(SourceComponent);
			FlashCallButtonImpl(this, SourceComponent);
		}
		return;
	}

	const bool bAlreadyHere = Elevator->GetCurrentFloorIndex() == MyFloorIndex;
	if (!Elevator->RequestFloor(FloorID, Interactor))
	{
		return;
	}

	if (!bAlreadyHere)
	{
		OnLandingCalled(SourceComponent);
	}
	else
	{
		// 같은 층에서 누른 경우: 호출과 같은 피드백(버튼 소리 + Glow)을 주고 1초 뒤 끔
		// (RequestFloor 안에서 문 열림 처리(Glow 0)가 먼저 끝난 뒤라 바로 꺼지지 않음)
		OnLandingCalled(SourceComponent);
			FlashCallButtonImpl(this, SourceComponent);
	}
}

bool ALCOElevatorLanding::IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	// 엘리베이터가 움직이는 중에도 호출 버튼은 눌림 피드백(소리/불빛)을 위해 열어 둠 (실제 요청은 HandleInteraction에서 Idle일 때만)
	return !IsValid(Elevator) || MyFloorIndex == INDEX_NONE;
}

FText ALCOElevatorLanding::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	return IsValid(Elevator) ? Elevator->GetPromptForFloor(FloorID, Interactor) : FText::GetEmpty();
}

TArray<FName> ALCOElevatorLanding::GetFloorIDOptions() const
{
	TArray<FName> Options;
	if (IsValid(Elevator))
	{
		for (const FLCOElevatorFloor& Floor : Elevator->GetFloors())
		{
			Options.Add(Floor.FloorID);
		}
	}
	return Options;
}

bool ALCOElevatorLanding::MatchesFloorAndDoorSide(int32 FloorIndex) const
{
	return IsValid(Elevator) && MyFloorIndex != INDEX_NONE
		&& FloorIndex == MyFloorIndex
		&& LandingDoorSide == Elevator->GetCurrentDoorSide();
}

void ALCOElevatorLanding::HandleElevatorInitialized(ALCOElevator* InElevator, int32 FloorIndex)
{
	OnLandingInitialized(MatchesFloorAndDoorSide(FloorIndex) && Elevator->AreDoorsOpen());
}

void ALCOElevatorLanding::HandleDoorsOpening(ALCOElevator* InElevator, int32 FloorIndex)
{
	if (MatchesFloorAndDoorSide(FloorIndex))
	{
		OnLandingDoorsOpening();
	}
}

void ALCOElevatorLanding::HandleDoorsClosing(ALCOElevator* InElevator, int32 FloorIndex)
{
	if (MatchesFloorAndDoorSide(FloorIndex))
	{
		OnLandingDoorsClosing();
	}
}
