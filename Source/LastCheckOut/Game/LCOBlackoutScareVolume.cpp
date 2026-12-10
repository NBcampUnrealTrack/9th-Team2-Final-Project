#include "Game/LCOBlackoutScareVolume.h"
#include "LastCheckOut.h"
#include "Player/LCOPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ALCOBlackoutScareVolume::ALCOBlackoutScareVolume()
{
	// 암전 중에만 Tick (거리 검사)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);

	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 100.f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));   // 막지 않고 겹침만 감지
	TriggerBox->ShapeColor = FColor::Black;                  // 에디터에서 보이는 색
	TriggerBox->SetHiddenInGame(true);                       // 게임 중에는 안 보임
}

void ALCOBlackoutScareVolume::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);

	CacheLampMaterials();

	// 암전 전 상태: 연출용 조명 끔, 인물 숨김
	SetLightsEnabled(LightsToTurnOn, false);
	LCOScare::SetActorsVisible(ApparitionActors, false);

	// 손자국은 이미 발생한 연출이면 그대로 보이게 (LoadActorState가 먼저 불린 경우)
	LCOScare::SetActorsVisible(HandprintActors, bHasTriggered);

	// 배치 실수 확인용
	if (LightsToTurnOff.IsEmpty() || !GetApproachTarget())
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOBlackoutScare] %s: LightsToTurnOff = %d, ApproachTarget = %s"),
			*GetName(), LightsToTurnOff.Num(), *GetNameSafe(GetApproachTarget()));
	}
}

void ALCOBlackoutScareVolume::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bHasTriggered || !Cast<ALCOPlayerCharacter>(OtherActor))
	{
		return;
	}

	if (!Condition.IsMet(this))
	{
		// Log Test
		UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Condition not met"), *GetName());
		return;
	}

	StartBlackout();
}

void ALCOBlackoutScareVolume::StartBlackout()
{
	bHasTriggered = true;
	FlickerStepIndex = 0;
	NextHandprintIndex = 0;

	if (FlickerCount <= 0)
	{
		EnterDark();
		return;
	}

	Phase = EBlackoutPhase::Flickering;

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Flicker start (Count = %d, Handprints = %d)"),
		*GetName(), FlickerCount, HandprintActors.Num());

	FlickerStep();
}

void ALCOBlackoutScareVolume::FlickerStep()
{
	if (Phase != EBlackoutPhase::Flickering)
	{
		return;
	}

	// 꺼짐 → 켜짐을 FlickerCount번 반복한 뒤 완전히 꺼짐
	if (FlickerStepIndex >= FlickerCount * 2)
	{
		EnterDark();
		return;
	}

	const bool bLightsOn = (FlickerStepIndex % 2) == 1;
	const int32 FlickerIndex = FlickerStepIndex / 2;

	SetLightsEnabled(LightsToTurnOff, bLightsOn);
	SetLampsOff(!bLightsOn);
	if (!bLightsOn)
	{
		ShowNextHandprint();
	}

	OnLightFlicker(bLightsOn, FlickerIndex);

	++FlickerStepIndex;

	const float Interval = FMath::FRandRange(FMath::Min(FlickerIntervalMin, FlickerIntervalMax), FMath::Max(FlickerIntervalMin, FlickerIntervalMax));
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ThisClass::FlickerStep, Interval, false);
}

void ALCOBlackoutScareVolume::ShowNextHandprint()
{
	if (!HandprintActors.IsValidIndex(NextHandprintIndex))
	{
		return;
	}

	AActor* Handprint = HandprintActors[NextHandprintIndex++];
	if (IsValid(Handprint))
	{
		Handprint->SetActorHiddenInGame(false);
		Handprint->SetActorEnableCollision(true);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Handprint %d / %d shown"),
		*GetName(), NextHandprintIndex, HandprintActors.Num());
}

void ALCOBlackoutScareVolume::EnterDark()
{
	Phase = EBlackoutPhase::Dark;
	GetWorldTimerManager().ClearTimer(FlickerTimer);

	// 깜빡임보다 손자국이 많으면 나머지도 표시
	while (HandprintActors.IsValidIndex(NextHandprintIndex))
	{
		ShowNextHandprint();
	}

	SetLightsEnabled(LightsToTurnOff, false);
	SetLampsOff(true);
	SetLightsEnabled(LightsToTurnOn, true);
	LCOScare::SetActorsVisible(ApparitionActors, true);

	SetActorTickEnabled(true);

	if (MaxBlackoutTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(MaxBlackoutTimer, this, &ThisClass::Restore, MaxBlackoutTime, false);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Blackout (Off = %d, On = %d, Apparitions = %d)"),
		*GetName(), LightsToTurnOff.Num(), LightsToTurnOn.Num(), ApparitionActors.Num());

	OnBlackoutStarted();
}

void ALCOBlackoutScareVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Phase != EBlackoutPhase::Dark)
	{
		SetActorTickEnabled(false);
		return;
	}

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AActor* Target = GetApproachTarget();
	if (!Player || !Target)
	{
		return;
	}

	if (FVector::Dist2D(Player->GetActorLocation(), Target->GetActorLocation()) <= ApproachDistance)
	{
		StartApproach();
	}
}

void ALCOBlackoutScareVolume::StartApproach()
{
	Phase = EBlackoutPhase::Approached;
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(MaxBlackoutTimer);

	// 완전 암전 + 인물 사라짐
	SetLightsEnabled(ApparitionLights, false);
	SetLightsEnabled(LightsToTurnOn, false);
	LCOScare::SetActorsVisible(ApparitionActors, false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Approached, full blackout (RestoreDelay = %.2f)"),
		*GetName(), RestoreDelay);

	OnApproached();

	if (RestoreDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(RestoreTimer, this, &ThisClass::Restore, RestoreDelay, false);
	}
	else
	{
		Restore();
	}
}

void ALCOBlackoutScareVolume::Restore()
{
	if (Phase == EBlackoutPhase::Done)
	{
		return;
	}

	Phase = EBlackoutPhase::Done;
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(MaxBlackoutTimer);
	GetWorldTimerManager().ClearTimer(RestoreTimer);
	GetWorldTimerManager().ClearTimer(FlickerTimer);

	SetLightsEnabled(LightsToTurnOff, true);
	SetLampsOff(false);
	SetLightsEnabled(ApparitionLights, true);
	SetLightsEnabled(LightsToTurnOn, false);
	LCOScare::SetActorsVisible(ApparitionActors, false);

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Restored"), *GetName());

	OnRestored();
}

AActor* ALCOBlackoutScareVolume::GetApproachTarget() const
{
	if (IsValid(ApproachTarget))
	{
		return ApproachTarget;
	}

	return ApparitionActors.IsEmpty() ? nullptr : ApparitionActors[0].Get();
}

void ALCOBlackoutScareVolume::SetLightsEnabled(const TArray<TObjectPtr<AActor>>& LightActors, bool bEnabled)
{
	for (AActor* LightActor : LightActors)
	{
		if (!IsValid(LightActor))
		{
			continue;
		}

		TArray<ULightComponent*> Lights;
		LightActor->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* Light : Lights)
		{
			Light->SetVisibility(bEnabled);
		}
	}
}

void ALCOBlackoutScareVolume::CacheLampMaterials()
{
	LampMaterials.Reset();
	for (AActor* Lamp : LampMeshes)
	{
		if (!IsValid(Lamp))
		{
			continue;
		}

		TArray<UMeshComponent*> Meshes;
		Lamp->GetComponents<UMeshComponent>(Meshes);
		for (UMeshComponent* Mesh : Meshes)
		{
			FLampMaterials& Entry = LampMaterials.AddDefaulted_GetRef();
			Entry.Mesh = Mesh;
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				Entry.Materials.Add(Mesh->GetMaterial(Index));
			}
		}
	}

	if (!LampMeshes.IsEmpty() && !LampOffMaterial)
	{
		UE_LOG(LogLCOCore, Warning, TEXT("[LCOBlackoutScare] %s: LampMeshes = %d, LampOffMaterial = None"),
			*GetName(), LampMeshes.Num());
	}
}

void ALCOBlackoutScareVolume::SetLampsOff(bool bOff)
{
	if (!LampOffMaterial || bLampsOff == bOff)
	{
		return;
	}
	bLampsOff = bOff;

	for (const FLampMaterials& Entry : LampMaterials)
	{
		UMeshComponent* Mesh = Entry.Mesh.Get();
		if (!Mesh)
		{
			continue;
		}

		for (int32 Index = 0; Index < Entry.Materials.Num(); ++Index)
		{
			Mesh->SetMaterial(Index, bOff ? LampOffMaterial.Get() : Entry.Materials[Index].Get());
		}
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s: Lamps %s (Meshes = %d)"),
		*GetName(), bOff ? TEXT("off") : TEXT("on"), LampMaterials.Num());
}

FLCOActorSaveState ALCOBlackoutScareVolume::SaveActorState_Implementation() const
{
	FLCOActorSaveState State;
	State.bIsEnabled = !bHasTriggered;
	return State;
}

void ALCOBlackoutScareVolume::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	// 이미 발생한 연출이면 연출 없이 끝난 상태로 (조명 정상, 인물 숨김 = 시작 상태와 같음)
	if (!State.bIsEnabled)
	{
		bHasTriggered = true;
		Phase = EBlackoutPhase::Done;
		SetActorTickEnabled(false);
		LCOScare::SetActorsVisible(HandprintActors, true);
	}

	// Log Test
	UE_LOG(LogLCOCore, Log, TEXT("[LCOBlackoutScare] %s LoadActorState (Triggered = %s)"),
		*GetName(), bHasTriggered ? TEXT("true") : TEXT("false"));
}
