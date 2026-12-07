#include "Player/LCOSenseComponent.h"
#include "Core/LCOAudio.h"

#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Player/LCOPlayerCharacter.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOSenseVolume.h"
#include "Player/LCOStaminaComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCOInteractionPromptSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "UObject/ConstructorHelpers.h"

ULCOSenseComponent::ULCOSenseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 감각 발동 사운드 기본값 (BP Class Defaults에서 덮어쓸 수 있음)
	static ConstructorHelpers::FObjectFinder<USoundBase> SenseActivateSoundFinder(TEXT("/Game/Audio/SFX/Sense/SFX_Sense_Activate.SFX_Sense_Activate"));
	if (SenseActivateSoundFinder.Succeeded())
	{
		SenseActivateSound = SenseActivateSoundFinder.Object;
	}

	// 감각 거부 사운드 기본값 (횟수 0 / 스태미나 부족)
	static ConstructorHelpers::FObjectFinder<USoundBase> SenseDeniedSoundFinder(TEXT("/Game/Audio/SFX/Sense/SFX_Sense_Denied.SFX_Sense_Denied"));
	if (SenseDeniedSoundFinder.Succeeded())
	{
		SenseDeniedSound = SenseDeniedSoundFinder.Object;
	}
}

void ULCOSenseComponent::BeginPlay()
{
	Super::BeginPlay();

	CurrentSenseCharges = MaxSenseCharges;
}

// ---------- 사용 횟수 ----------

void ULCOSenseComponent::SetSenseCharges(int32 NewCharges)
{
	const int32 Clamped = FMath::Clamp(NewCharges, 0, MaxSenseCharges);
	if (Clamped == CurrentSenseCharges)
	{
		return;
	}

	CurrentSenseCharges = Clamped;
	OnSenseChargesChanged.Broadcast(CurrentSenseCharges, MaxSenseCharges);
}

void ULCOSenseComponent::RestoreSenseCharges(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	SetSenseCharges(CurrentSenseCharges + Amount);
}

// ---------- 사용 ----------

int32 ULCOSenseComponent::GetCurrentStamina() const
{
	const AActor* Owner = GetOwner();
	const ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr;
	return Stamina ? Stamina->GetCurrentStamina() : 0;
}

int32 ULCOSenseComponent::GetRequiredStamina() const
{
	// 최대 스태미나 버프와 관계없이 기본 최대치 기준 (버프 정보는 캐릭터가 가지고 있음)
	if (const ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		return Character->GetBaseMaxStamina();
	}

	const AActor* Owner = GetOwner();
	const ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr;
	return Stamina ? Stamina->GetMaxStamina() : 0;
}

namespace
{
	// 플레이어가 직접 조작 중인지 (대화 / 택시 인트로 / 컷신 / 로딩 / UI 중이면 false)
	bool IsOwnerInDirectControl(const UActorComponent* Component)
	{
		const APawn* OwnerPawn = Component ? Cast<APawn>(Component->GetOwner()) : nullptr;
		const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
		const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		const ULCOInteractionPromptSubsystem* Prompt = LocalPlayer ? LocalPlayer->GetSubsystem<ULCOInteractionPromptSubsystem>() : nullptr;
		return !Prompt || Prompt->IsPlayerInDirectControl();
	}
}

bool ULCOSenseComponent::CanUseSense() const
{
	return CurrentSenseCharges >= 1 && GetCurrentStamina() >= GetRequiredStamina();
}

bool ULCOSenseComponent::IsSenseHolding() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(SenseHoldTimer);
}

float ULCOSenseComponent::GetSenseHoldProgress() const
{
	if (!IsSenseHolding())
	{
		return 0.f;
	}

	return FMath::Clamp(GetWorld()->GetTimerManager().GetTimerElapsed(SenseHoldTimer) / SenseHoldTime, 0.f, 1.f);
}

void ULCOSenseComponent::BeginSenseHold()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 대화 / 인트로 / 컷신 중에는 아무 반응 없이 무시 (거부 연출도 없음)
	if (!IsOwnerInDirectControl(this))
	{
		return;
	}

	// 조건이 안 되면 홀드도 시작하지 않음 (자원 소모 / 결과 브로드캐스트 없음)
	if (!CanUseSense())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense unavailable (Charges %d, Stamina %d / Required %d)"),
			CurrentSenseCharges, GetCurrentStamina(), GetRequiredStamina());
		NotifySenseDenied();
		return;
	}

	World->GetTimerManager().SetTimer(SenseHoldTimer, this, &ThisClass::ActivateSense, SenseHoldTime, false);
}

void ULCOSenseComponent::CancelSenseHold()
{
	if (!IsSenseHolding())
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(SenseHoldTimer);
	UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense canceled"));
}

void ULCOSenseComponent::ActivateSense()
{
	// 홀드하는 동안 상태가 바뀌었을 수 있으므로 다시 확인 (달리기로 스태미나 소모, 메뉴 열림 등)
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ALCOPlayerController* PC = OwnerPawn ? Cast<ALCOPlayerController>(OwnerPawn->GetController()) : nullptr;
	if ((PC && PC->IsInUIMode()) || !IsOwnerInDirectControl(this) || !CanUseSense())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense blocked on activate"));
		return;
	}

	SetSenseCharges(CurrentSenseCharges - 1);

	const AActor* Owner = GetOwner();
	if (ULCOStaminaComponent* Stamina = Owner ? Owner->FindComponentByClass<ULCOStaminaComponent>() : nullptr)
	{
		Stamina->ConsumeStamina(GetRequiredStamina());
	}

	if (SenseActivateSound)
	{
		LCOAudio::PlayGameplaySound2D(this, SenseActivateSound);
	}

	// 위치 / 켜짐 / 아이템 조건 / 겹침 우선순위는 감지 볼륨 쪽에서 판정 (OnSensed 전에 결정)
	ALCOSenseVolume* Volume = ALCOSenseVolume::FindBestVolume(GetOwner());
	const bool bSuccess = (Volume != nullptr);

	UE_LOG(LogTemp, Log, TEXT("[LCOSenseComponent] Sense %s (%s) Charges %d/%d"),
		bSuccess ? TEXT("Success") : TEXT("Fail"), *GetNameSafe(Volume), CurrentSenseCharges, MaxSenseCharges);

	if (Volume)
	{
		Volume->NotifySensed(GetOwner());
	}

	OnSenseUsed.Broadcast(bSuccess);
}

void ULCOSenseComponent::NotifySenseDenied()
{
	// CanUseSense가 false인 이유: 횟수 0 또는 스태미나 부족
	const bool bNoCharges = CurrentSenseCharges < 1;

	if (SenseDeniedSound)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastSenseDeniedSoundTime >= SenseDeniedSoundInterval)
		{
			LastSenseDeniedSoundTime = Now;
			UGameplayStatics::PlaySound2D(this, SenseDeniedSound);
		}
	}

	// 스태미나 부족일 때만 독백 (기존 큐 / 반복 쿨다운 그대로 사용). 횟수 0은 HUD 강조로 대신함
	if (!bNoCharges)
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, SenseNotReadyMonologueKey);
	}

	OnSenseDenied.Broadcast(bNoCharges);
}
