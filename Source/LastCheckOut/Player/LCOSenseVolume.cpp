#include "Player/LCOSenseVolume.h"
#include "Components/BoxComponent.h"
#include "CameraCapture/LCOCameraCapturePointComponent.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "Interaction/LCOContainer.h"
#include "Item/LCOFieldItem.h"
#include "Notebook/LCOPhotoSubsystem.h"
#include "UI/LCOMonologueSubsystem.h"

ALCOSenseVolume::ALCOSenseVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	SetRootComponent(Zone);
	Zone->SetBoxExtent(FVector(300.f, 300.f, 200.f));

	// 판정은 위치 계산으로 하므로 충돌 불필요 (숨기 중처럼 캐릭터 충돌이 꺼져 있어도 판정 가능)
	Zone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Zone->SetGenerateOverlapEvents(false);

	// 아이템 DataTable 기본 경로 (LCOFieldItem / LCOContainer와 동일)
	ItemDataTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Data/DT/DT_ItemData.DT_ItemData")));
}

bool ALCOSenseVolume::IsLocationInside(const FVector& Location) const
{
	// 박스 로컬 공간으로 옮기면 회전 / 스케일이 풀리므로 스케일 전 Extent와 비교
	const FVector Local = Zone->GetComponentTransform().InverseTransformPosition(Location);
	const FVector Extent = Zone->GetUnscaledBoxExtent();
	return FBox(-Extent, Extent).IsInsideOrOn(Local);
}

void ALCOSenseVolume::NotifySensed(AActor* Sensor)
{
	UE_LOG(LogTemp, Log, TEXT("[LCOSenseVolume] %s Sensed by %s"), *GetName(), *GetNameSafe(Sensor));

	// 성공 독백 (볼륨별 문구 우선)
	const FName Key = !MonologueKey.IsNone() ? MonologueKey : DefaultMonologueKey;
	if (!Key.IsNone())
	{
		ULCOMonologueSubsystem::ShowMonologueByKey(this, Key);
	}

	OnSensed(Sensor);
}

// ---------- 찾을 아이템 (아직 못 찾은 물건) ----------

bool ALCOSenseVolume::HasTargetItems() const
{
	for (const FName& ItemID : TargetItemIDs)
	{
		if (!ItemID.IsNone())
		{
			return true;
		}
	}
	for (const FName& CaptureID : TargetCaptureIDs)
	{
		if (!CaptureID.IsNone())
		{
			return true;
		}
	}
	return false;
}

void ALCOSenseVolume::CollectUnfoundTargets(TArray<AActor*>& OutActors, bool bStopAtFirst) const
{
	UWorld* World = GetWorld();
	if (!World || !HasTargetItems())
	{
		return;
	}

	// 박스 안 필드 아이템: 아직 줍지 않았고 찾을 아이템이면 대상
	for (TActorIterator<ALCOFieldItem> It(World); It; ++It)
	{
		ALCOFieldItem* FieldItem = *It;
		if (FieldItem->IsPickedUp() || !TargetItemIDs.Contains(FieldItem->GetItemID()))
		{
			continue;
		}
		if (!IsLocationInside(FieldItem->GetActorLocation()))
		{
			continue;
		}

		OutActors.Add(FieldItem);
		if (bStopAtFirst)
		{
			return;
		}
	}

	// 박스 안 수납장: 찾을 아이템이 아직 들어 있으면 대상 (꺼내면 목록에서 빠짐)
	for (TActorIterator<ALCOContainer> It(World); It; ++It)
	{
		ALCOContainer* Container = *It;
		if (!IsLocationInside(Container->GetActorLocation()))
		{
			continue;
		}

		const bool bHasTarget = Container->GetContainedItems().ContainsByPredicate([this](const FLCOContainerItem& Item)
		{
			return Item.Quantity > 0 && TargetItemIDs.Contains(Item.ItemID);
		});
		if (!bHasTarget)
		{
			continue;
		}

		OutActors.Add(Container);
		if (bStopAtFirst)
		{
			return;
		}
	}

	if (TargetCaptureIDs.ContainsByPredicate([](const FName& CaptureID) { return !CaptureID.IsNone(); }))
	{
		const ULCOPhotoSubsystem* PhotoSubsystem = ULCOPhotoSubsystem::Get(this);
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsLocationInside(Actor->GetActorLocation()))
			{
				continue;
			}

			TArray<ULCOCameraCapturePointComponent*> CapturePoints;
			Actor->GetComponents<ULCOCameraCapturePointComponent>(CapturePoints);
			for (const ULCOCameraCapturePointComponent* CapturePoint : CapturePoints)
			{
				if (CapturePoint->CaptureID.IsNone() || !TargetCaptureIDs.Contains(CapturePoint->CaptureID)
					|| CapturePoint->bHasBeenCaptured
					|| (PhotoSubsystem && PhotoSubsystem->HasPhoto(CapturePoint->CaptureID)))
				{
					continue;
				}

				OutActors.AddUnique(CapturePoint->GetOwner());
				if (bStopAtFirst)
				{
					return;
				}
			}
		}
	}
}

bool ALCOSenseVolume::HasUnfoundTargetItems() const
{
	if (!HasTargetItems())
	{
		return true;
	}

	TArray<AActor*> Found;
	CollectUnfoundTargets(Found, true);
	return Found.Num() > 0;
}

TArray<AActor*> ALCOSenseVolume::GetUnfoundTargetActors() const
{
	TArray<AActor*> Result;
	CollectUnfoundTargets(Result, false);
	return Result;
}

bool ALCOSenseVolume::CanBeSensed() const
{
	return bSenseEnabled && HasUnfoundTargetItems();
}

bool ALCOSenseVolume::IsPreferredOver(const ALCOSenseVolume* Other) const
{
	if (!Other)
	{
		return true;
	}

	if (Priority != Other->Priority)
	{
		return Priority > Other->Priority;
	}

	// 찾을 아이템이 있는 볼륨이 더 구체적인 단서이므로 우선
	const bool bThisHasItem = HasTargetItems();
	const bool bOtherHasItem = Other->HasTargetItems();
	if (bThisHasItem != bOtherHasItem)
	{
		return bThisHasItem;
	}

	// 더 작은 영역이 더 구체적인 위치이므로 우선
	const FVector ThisSize = Zone ? Zone->GetScaledBoxExtent() : FVector::ZeroVector;
	const FVector OtherSize = Other->Zone ? Other->Zone->GetScaledBoxExtent() : FVector::ZeroVector;
	return ThisSize.X * ThisSize.Y * ThisSize.Z < OtherSize.X * OtherSize.Y * OtherSize.Z;
}

ALCOSenseVolume* ALCOSenseVolume::FindBestVolume(const AActor* Sensor)
{
	UWorld* World = Sensor ? Sensor->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}

	// 찾을 아이템을 이미 다 찾았으면 그 볼륨은 후보에서 빠짐 → 감지 실패로 결정됨
	// 겹친 볼륨은 감지 가능한 것 중 하나만 (Priority → 찾을 아이템 있는 쪽 → 작은 쪽)
	const FVector Location = Sensor->GetActorLocation();
	ALCOSenseVolume* Best = nullptr;
	for (TActorIterator<ALCOSenseVolume> It(World); It; ++It)
	{
		ALCOSenseVolume* Volume = *It;
		if (!Volume->IsLocationInside(Location) || !Volume->CanBeSensed())
		{
			continue;
		}

		if (Volume->IsPreferredOver(Best))
		{
			Best = Volume;
		}
	}
	return Best;
}

TArray<FName> ALCOSenseVolume::GetItemIDOptions() const
{
	TArray<FName> Options;
	Options.Add(NAME_None);
	if (const UDataTable* Table = ItemDataTable.LoadSynchronous())
	{
		Options.Append(Table->GetRowNames());
	}
	return Options;
}

// ---------- 에디터 전용 배치 확인 (Map Check) ----------
#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"

#define LOCTEXT_NAMESPACE "LCOSenseVolume"

void ALCOSenseVolume::CheckForErrors()
{
	Super::CheckForErrors();

	const UDataTable* Table = ItemDataTable.LoadSynchronous();
	if (!Table)
	{
		return;
	}

	const TArray<FName> RowNames = Table->GetRowNames();
	for (const FName& ItemID : TargetItemIDs)
	{
		if (!ItemID.IsNone() && !RowNames.Contains(ItemID))
		{
			FMessageLog("MapCheck").Warning()
				->AddToken(FUObjectToken::Create(this))
				->AddToken(FTextToken::Create(FText::Format(
					LOCTEXT("MapCheck_UnknownItem", "{0} : 감각 볼륨의 찾을 아이템 {1}이(가) 아이템 DataTable에 없습니다"),
					FText::FromString(GetActorNameOrLabel()),
					FText::FromName(ItemID))));
		}
	}

	// 찾을 아이템을 지정했는데 박스 안에 그 아이템을 가진 필드 아이템/수납장이 없으면 절대 감지되지 않음
	if (HasTargetItems() && GetUnfoundTargetActors().Num() == 0)
	{
		FMessageLog("MapCheck").Warning()
			->AddToken(FUObjectToken::Create(this))
			->AddToken(FTextToken::Create(FText::Format(
				LOCTEXT("MapCheck_NoTargetInside", "{0} : 박스 안에 찾을 아이템을 가진 필드 아이템/수납장이 없습니다 (이 볼륨은 감지되지 않음)"),
				FText::FromString(GetActorNameOrLabel()))));
	}
}

#undef LOCTEXT_NAMESPACE
#endif
