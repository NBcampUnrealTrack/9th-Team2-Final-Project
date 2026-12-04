#include "AI/SuspicionComponent.h"

#include "AI/Chasing/LCOChasingManager.h"
#include "Kismet/GameplayStatics.h"

USuspicionComponent::USuspicionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void USuspicionComponent::BeginPlay()
{
	Super::BeginPlay();

	// 체이싱 매니저가 없는 레벨(본관 등)에서는 의심도와 추격을 쓰지 않는다.
	bActiveInLevel = UGameplayStatics::GetActorOfClass(this, ALCOChasingManager::StaticClass()) != nullptr;
	if (!bActiveInLevel)
	{
		UE_LOG(LogTemp, Log, TEXT("[Suspicion] 이 레벨에 체이싱 매니저가 없어 의심도를 사용하지 않는다."));
	}
}

void USuspicionComponent::AddSuspicion(float Amount)
{
	if (!bActiveInLevel || Amount <= 0.f || bMaxReached || bFrozen)
	{
		return;
	}

	TimeSinceLastChange = 0.f;
	SetSuspicion(Suspicion + Amount);
}

void USuspicionComponent::ReduceSuspicion(float Amount)
{
	if (Amount <= 0.f || bMaxReached || bFrozen)
	{
		return;
	}

	TimeSinceLastChange = 0.f;
	SetSuspicion(Suspicion - Amount);
}

void USuspicionComponent::ResetSuspicion()
{
	bMaxReached = false;
	TimeSinceLastChange = 0.f;
	SetSuspicion(0.f);
}

ELCOSuspicionLevel USuspicionComponent::GetSuspicionLevel() const
{
	if (Suspicion >= MaxSuspicion)
	{
		return ELCOSuspicionLevel::Max;
	}
	if (Suspicion >= 70.f)
	{
		return ELCOSuspicionLevel::Danger;
	}
	if (Suspicion >= 50.f)
	{
		return ELCOSuspicionLevel::Alert;
	}
	if (Suspicion >= 20.f)
	{
		return ELCOSuspicionLevel::Suspicious;
	}
	return ELCOSuspicionLevel::Calm;
}

void USuspicionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	
	/*if (Suspicion <= 0.f || bMaxReached || bFrozen)
	{
		return;
	}

	TimeSinceLastChange += DeltaTime;
	if (TimeSinceLastChange >= DecayDelay)
	{
		SetSuspicion(Suspicion - DecayRate * DeltaTime);
	}*/
}

void USuspicionComponent::SetSuspicion(float NewValue)
{
	
	NewValue = FMath::Clamp(NewValue, 0.f, MaxSuspicion);
	if (FMath::IsNearlyEqual(NewValue, Suspicion))
	{
		return;
	}

	Suspicion = NewValue;
	OnSuspicionChanged.Broadcast(Suspicion, GetSuspicionLevel());

	// 100 도달은 한 번만 알린다.
	if (Suspicion >= MaxSuspicion && !bMaxReached)
	{
		bMaxReached = true;
		OnSuspicionMax.Broadcast();
	}
}
