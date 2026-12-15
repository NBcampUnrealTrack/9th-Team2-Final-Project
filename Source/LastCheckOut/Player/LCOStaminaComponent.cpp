#include "Player/LCOStaminaComponent.h"

ULCOStaminaComponent::ULCOStaminaComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void ULCOStaminaComponent::BeginPlay()
{
	Super::BeginPlay();

	// 매 프레임이 아니라 정해진 간격마다 계산
	SetComponentTickInterval(StaminaTickInterval);

	CurrentStamina = MaxStamina;
	BroadcastStaminaChanged();
}

void ULCOStaminaComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bConsuming && SprintStaminaSpent > 0)
	{
		return;
	}

	const float Dt = FMath::Clamp(DeltaTime, 0.f, FMath::Max(0.f, MaxDeltaTimeClamp));
	// 소모를 멈춘 직후: 대기
	if (RegenDelayRemaining > 0.f)
	{
		RegenDelayRemaining -= Dt;
		return;
	}

	// 자연 회복
	if (CurrentStamina < MaxStamina)
	{
		const float BoostedTime = FMath::Min(Dt, SprintRecoveryRemaining);
		SprintRecoveryRemaining -= BoostedTime;
		constexpr float ExtraSprintRecoveryRate = 0.65f;
		RegenAccumulator += RegenPerSecond * GetTotalRegenMultiplier() * (Dt + BoostedTime * ExtraSprintRecoveryRate);

		const int32 RegenAmount =
			FMath::FloorToInt(RegenAccumulator);

		if (RegenAmount > 0)
		{
			RegenAccumulator -= RegenAmount;
			ApplyStamina(CurrentStamina + RegenAmount);
		}
	}
	else
	{
		RegenAccumulator = 0.f;
		SprintRecoveryRemaining = 0.f;
	}
}

void ULCOStaminaComponent::UpdateSprintDrain(float DrainScale, float DeltaSeconds)
{
	const bool bShouldConsume = DrainScale > 0.f && DrainPerSecond > 0.f && CanSprint();
	SetConsuming(bShouldConsume);
	if (!bShouldConsume)
	{
		return;
	}

	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, FMath::Max(0.f, MaxDeltaTimeClamp));
	// Keep partial points across short sprints so repeated bursts still pay for their speed.
	DrainAccumulator += DrainPerSecond * FMath::Clamp(DrainScale, 0.f, 1.f) * Dt;
	const int32 DrainAmount = FMath::FloorToInt(DrainAccumulator);
	if (DrainAmount > 0)
	{
		DrainAccumulator -= DrainAmount;
		RegenAccumulator = 0.f;
		RegenDelayRemaining = RegenDelay;
		SprintRecoveryRemaining = 0.f;
		SprintStaminaSpent += FMath::Min(CurrentStamina, DrainAmount);
		ApplyStamina(CurrentStamina - DrainAmount);
	}
}

void ULCOStaminaComponent::SetConsuming(bool bConsume)
{
	if (bConsuming == bConsume) return;
	bConsuming = bConsume;
	if (bConsume)
	{
		SprintStaminaSpent = 0;
		return;
	}

	constexpr float LowSprintStamina = 0.12f;
	constexpr float MinimumSprintSpend = 0.30f;
	if (!bExhausted && CurrentStamina > 0 && GetStaminaPercent() <= LowSprintStamina
		&& SprintStaminaSpent >= FMath::CeilToInt(MaxStamina * MinimumSprintSpend))
	{
		SprintRecoveryRemaining = 2.f;
		RegenDelayRemaining = 0.f;
	}
}

void ULCOStaminaComponent::SetCurrentStamina(int32 NewStamina)
{
	DrainAccumulator = 0.f;
	ApplyStamina(NewStamina);
}

void ULCOStaminaComponent::RestoreStamina(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	ApplyStamina(CurrentStamina + Amount);
}

void ULCOStaminaComponent::ConsumeStamina(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	ApplyStamina(CurrentStamina - Amount);
	RegenDelayRemaining = RegenDelay;
}

void ULCOStaminaComponent::SetMaxStamina(int32 NewMaxStamina, bool bFillToMax)
{
	MaxStamina = FMath::Max(1, NewMaxStamina);
	CurrentStamina = bFillToMax ? MaxStamina : FMath::Min(CurrentStamina, MaxStamina);

	if (bExhausted && CurrentStamina >= FMath::CeilToInt(MaxStamina * FMath::Clamp(RecoverThresholdPercent, 0.f, 1.f)))
	{
		bExhausted = false;
	}

	// 최대치가 바뀌면 현재값이 같아도 백분율이 바뀌므로 항상 알림
	BroadcastStaminaChanged();
}

float ULCOStaminaComponent::GetStaminaPercent() const
{
	return MaxStamina > 0 ? static_cast<float>(CurrentStamina) / MaxStamina : 0.f;
}

int32 ULCOStaminaComponent::GetStaminaPercentInt() const
{
	return FMath::RoundToInt(GetStaminaPercent() * 100.f);
}

void ULCOStaminaComponent::ApplyStamina(int32 NewStamina)
{
	const int32 Clamped = FMath::Clamp(NewStamina, 0, MaxStamina);
	if (Clamped == CurrentStamina)
	{
		return;
	}

	CurrentStamina = Clamped;
	if (CurrentStamina == MaxStamina)
	{
		DrainAccumulator = 0.f;
	}

	// 0이 되면 탈진
	if (CurrentStamina <= 0 && !bExhausted)
	{
		bExhausted = true;
		SprintRecoveryRemaining = 0.f;
		UE_LOG(LogTemp, Log, TEXT("[LCOStamina] Exhausted"));
		OnStaminaExhausted.Broadcast();
	}
	// 탈진 후 일정량 이상 회복되면 해제
	else if (bExhausted && CurrentStamina >= FMath::CeilToInt(MaxStamina * FMath::Clamp(RecoverThresholdPercent, 0.f, 1.f)))
	{
		bExhausted = false;
	}
	BroadcastStaminaChanged();
}

void ULCOStaminaComponent::BroadcastStaminaChanged()
{
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina, GetStaminaPercent());
}

void ULCOStaminaComponent::SetPermanentRegenMultiplier(float Multiplier)
{
	PermanentRegenMultiplier = FMath::Max(1.0f, Multiplier);
}

void ULCOStaminaComponent::SetTimedRegenMultiplier(float Multiplier)
{
	TimedRegenMultiplier = FMath::Max(1.f, Multiplier);
}
