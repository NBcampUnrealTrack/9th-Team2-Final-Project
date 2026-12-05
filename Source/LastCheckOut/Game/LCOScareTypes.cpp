#include "Game/LCOScareTypes.h"
#include "Story/LCOStorySubsystem.h"
#include "Notebook/LCONotebookSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

bool FLCOScareCondition::IsMet(const UObject* WorldContextObject) const
{
	const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	const ULCOStorySubsystem* Story = GameInstance ? GameInstance->GetSubsystem<ULCOStorySubsystem>() : nullptr;
	if (!Story)
	{
		return false;
	}

	if (!RequiredChapterID.IsNone() && Story->GetCurrentChapterID() != RequiredChapterID)
	{
		return false;
	}

	for (const FName& ObjectiveID : RequiredCompletedObjectives)
	{
		if (!Story->IsObjectiveCompleted(ObjectiveID))
		{
			return false;
		}
	}

	for (const ELCOStoryFlag Flag : RequiredFlags)
	{
		if (!Story->HasFlag(Flag))
		{
			return false;
		}
	}

	for (const FName& StateFlag : RequiredStateFlags)
	{
		if (!Story->HasStateFlag(StateFlag))
		{
			return false;
		}
	}

	if (!RequiredNotebookEntries.IsEmpty())
	{
		const ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>();
		if (!Notebook)
		{
			return false;
		}

		for (const FName& EntryID : RequiredNotebookEntries)
		{
			if (!Notebook->HasEntry(EntryID))
			{
				return false;
			}
		}
	}

	for (const FName& StateFlag : ForbiddenStateFlags)
	{
		if (Story->HasStateFlag(StateFlag))
		{
			return false;
		}
	}

	if (!ForbiddenNotebookEntries.IsEmpty())
	{
		const ULCONotebookSubsystem* Notebook = GameInstance->GetSubsystem<ULCONotebookSubsystem>();
		if (!Notebook)
		{
			return false;
		}

		for (const FName& EntryID : ForbiddenNotebookEntries)
		{
			if (Notebook->HasEntry(EntryID))
			{
				return false;
			}
		}
	}

	return true;
}

bool LCOScare::GetCameraYawAngleTo(const UObject* WorldContextObject, const FVector& Direction, float& OutAngle, float& OutHalfFOV)
{
	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(WorldContextObject, 0);
	if (!CameraManager)
	{
		return false;
	}

	// 위아래(Pitch)는 무시하고 좌우 방향만 비교
	FVector CameraDir = CameraManager->GetCameraRotation().Vector();
	CameraDir.Z = 0.f;
	FVector TargetDir = Direction;
	TargetDir.Z = 0.f;

	if (!CameraDir.Normalize() || !TargetDir.Normalize())
	{
		return false;
	}

	const float Dot = FMath::Clamp(FVector::DotProduct(CameraDir, TargetDir), -1.f, 1.f);
	OutAngle = FMath::RadiansToDegrees(FMath::Acos(Dot));
	OutHalfFOV = CameraManager->GetFOVAngle() * 0.5f;
	return true;
}

bool LCOScare::IsLocationInView(const UObject* WorldContextObject, const FVector& Location, float Margin)
{
	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(WorldContextObject, 0);
	if (!CameraManager)
	{
		return false;
	}

	const FVector CameraForward = CameraManager->GetCameraRotation().Vector();
	FVector ToLocation = Location - CameraManager->GetCameraLocation();
	if (!ToLocation.Normalize())
	{
		return false;
	}

	const float Dot = FMath::Clamp(FVector::DotProduct(CameraForward, ToLocation), -1.f, 1.f);
	const float Angle = FMath::RadiansToDegrees(FMath::Acos(Dot));
	return Angle < CameraManager->GetFOVAngle() * 0.5f - Margin;
}

void LCOScare::SetActorsVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible)
{
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			Actor->SetActorHiddenInGame(!bVisible);
			Actor->SetActorEnableCollision(bVisible);
		}
	}
}
