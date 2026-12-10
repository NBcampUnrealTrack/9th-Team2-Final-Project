#include "UI/LCOCameraUISubsystem.h"

#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/LCOPlayerCharacter.h"
#include "UI/LCOCameraUIWidget.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "UObject/UObjectGlobals.h"

void ULCOCameraUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		TryCreateCameraUI(LocalPlayer->GetPlayerController(GetWorld()));
	}
}

void ULCOCameraUISubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	CleanupCameraUI();

	Super::Deinitialize();
}

void ULCOCameraUISubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);

	CleanupCameraUI();
	TryCreateCameraUI(NewPlayerController);
}

// ---------- 맵 이동 ----------

void ULCOCameraUISubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (CameraUIWidget && CameraUIWidget->GetWorld() == World)
	{
		CleanupCameraUI();
	}
}

void ULCOCameraUISubsystem::HandlePostLoadMapWithWorld(UWorld* LoadedWorld)
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		TryCreateCameraUI(LocalPlayer->GetPlayerController(LoadedWorld));
	}
}

// ---------- 생성 / 정리 ----------

void ULCOCameraUISubsystem::TryCreateCameraUI(APlayerController* PlayerController)
{
	if (!PlayerController || !PlayerController->IsLocalPlayerController())
	{
		return;
	}

	if (!ShouldCreateForWorld(PlayerController->GetWorld()))
	{
		return;
	}

	// 이미 같은 컨트롤러용으로 만들어져 있으면 바인딩만 갱신
	if (CameraUIWidget && CameraUIWidget->GetOwningPlayer() == PlayerController)
	{
		BindToPlayerController(PlayerController);
		return;
	}

	CleanupCameraUI();

	if (CameraUIWidgetClass.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOCameraUISubsystem] CameraUIWidgetClass 미설정 - DefaultGame.ini 확인"));
		return;
	}

	TSubclassOf<ULCOCameraUIWidget> LoadedClass = CameraUIWidgetClass.LoadSynchronous();
	if (!LoadedClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOCameraUISubsystem] CameraUIWidgetClass 로드 실패: %s"), *CameraUIWidgetClass.ToString());
		return;
	}

	CameraUIWidget = CreateWidget<ULCOCameraUIWidget>(PlayerController, LoadedClass);
	if (!CameraUIWidget)
	{
		return;
	}

	// 항상 화면에 올려두고, 내용(팝업/문구)만 위젯 안에서 보이기/숨기기
	CameraUIWidget->AddToViewport(ViewportZOrder);

	BindToPlayerController(PlayerController);
}

void ULCOCameraUISubsystem::CleanupCameraUI()
{
	UnbindFromCameraComponent();
	UnbindFromPlayerController();

	if (!CameraUIWidget)
	{
		return;
	}

	CameraUIWidget->RemoveFromParent();
	CameraUIWidget = nullptr;
}

// ---------- 바인딩 ----------

void ULCOCameraUISubsystem::BindToPlayerController(APlayerController* PlayerController)
{
	if (BoundPlayerController.Get() != PlayerController)
	{
		UnbindFromPlayerController();
	}

	if (!PlayerController)
	{
		return;
	}

	// 캐릭터가 바뀌면(리스폰 / 맵 이동 후 빙의) 다시 바인딩
	PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	PlayerController->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	BoundPlayerController = PlayerController;

	BindToPawn(PlayerController->GetPawn());
}

void ULCOCameraUISubsystem::UnbindFromPlayerController()
{
	if (APlayerController* PlayerController = BoundPlayerController.Get())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}

	BoundPlayerController = nullptr;
}

void ULCOCameraUISubsystem::BindToPawn(APawn* Pawn)
{
	ULCOCameraCaptureComponent* CameraComponent = Pawn ? Pawn->FindComponentByClass<ULCOCameraCaptureComponent>() : nullptr;
	ULCOQuickSlotComponent* QuickSlotComponent = Pawn ? Pawn->FindComponentByClass<ULCOQuickSlotComponent>() : nullptr;
	ALCOPlayerCharacter* PlayerCharacter = Cast<ALCOPlayerCharacter>(Pawn);

	if (BoundCameraComponent.Get() == CameraComponent && BoundQuickSlotComponent.Get() == QuickSlotComponent
		&& BoundPlayerCharacter.Get() == PlayerCharacter)
	{
		return;
	}

	UnbindFromCameraComponent();

	if (CameraComponent)
	{
		CameraComponent->OnPhotoCaptured.AddDynamic(this, &ThisClass::HandlePhotoCaptured);
		CameraComponent->OnCaptureFailed.AddDynamic(this, &ThisClass::HandleCaptureFailed);
		BoundCameraComponent = CameraComponent;
	}

	// 카메라 내리기 (퀵슬롯 휠 카메라 / 맨손) → 촬영 모드 바로 숨김
	if (QuickSlotComponent)
	{
		QuickSlotComponent->OnCameraEquipChanged.AddDynamic(this, &ThisClass::HandleCameraEquipChanged);
		BoundQuickSlotComponent = QuickSlotComponent;
	}

	// 촬영 모드 표시는 뷰파인더에 완전히 들어간 뒤 (카메라 메시로 줌인해 들어가는 연출이 끝난 다음)
	if (PlayerCharacter)
	{
		PlayerCharacter->OnViewfinderChanged.AddDynamic(this, &ThisClass::HandleViewfinderChanged);
		BoundPlayerCharacter = PlayerCharacter;
	}

	if (CameraUIWidget)
	{
		const bool bInViewfinder = PlayerCharacter ? PlayerCharacter->IsInViewfinder()
			: (QuickSlotComponent && QuickSlotComponent->IsCameraEquipped());
		CameraUIWidget->SetCameraMode(bInViewfinder);
	}
}

void ULCOCameraUISubsystem::UnbindFromCameraComponent()
{
	if (ULCOCameraCaptureComponent* CameraComponent = BoundCameraComponent.Get())
	{
		CameraComponent->OnPhotoCaptured.RemoveDynamic(this, &ThisClass::HandlePhotoCaptured);
		CameraComponent->OnCaptureFailed.RemoveDynamic(this, &ThisClass::HandleCaptureFailed);
	}

	if (ULCOQuickSlotComponent* QuickSlotComponent = BoundQuickSlotComponent.Get())
	{
		QuickSlotComponent->OnCameraEquipChanged.RemoveDynamic(this, &ThisClass::HandleCameraEquipChanged);
	}

	if (ALCOPlayerCharacter* PlayerCharacter = BoundPlayerCharacter.Get())
	{
		PlayerCharacter->OnViewfinderChanged.RemoveDynamic(this, &ThisClass::HandleViewfinderChanged);
	}

	BoundCameraComponent = nullptr;
	BoundQuickSlotComponent = nullptr;
	BoundPlayerCharacter = nullptr;
}

void ULCOCameraUISubsystem::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindToPawn(NewPawn);
}

// ---------- 카메라 이벤트 → 위젯 ----------

void ULCOCameraUISubsystem::HandlePhotoCaptured(FName CaptureID, UTexture2D* PhotoImage, FText PhotoTitle, FText PhotoDescription)
{
	if (CameraUIWidget)
	{
		// 실사진이 완성된 뒤 호출됨 (사진 밝기에 맞춘 플래시 + 필름 감는 중)
		// 사진 팝업은 띄우지 않음 → "수첩에 기록됨" 알림(LCONotificationSubsystem)이 대신 알려 줌
		CameraUIWidget->PlayCaptureFlash(true);
	}
}

void ULCOCameraUISubsystem::HandleCaptureFailed(ELCOCameraCaptureResult Result)
{
	if (CameraUIWidget)
	{
		// 셔터는 눌린 경우 (대상 없음 / 이미 찍음)는 연출만 (캐릭터 촬영 동작과 같은 기준)
		if (Result == ELCOCameraCaptureResult::NoTarget || Result == ELCOCameraCaptureResult::AlreadyCaptured)
		{
			CameraUIWidget->PlayCaptureFlash(false);
		}
		CameraUIWidget->ShowCaptureFailed(Result);
	}
}

void ULCOCameraUISubsystem::HandleCameraEquipChanged(bool bEquipped)
{
	if (!CameraUIWidget)
	{
		return;
	}

	// 들 때는 뷰파인더 진입(HandleViewfinderChanged)까지 기다림. 플레이어 캐릭터가 아니면 예전처럼 바로 켬
	if (!bEquipped || !BoundPlayerCharacter.IsValid())
	{
		CameraUIWidget->SetCameraMode(bEquipped);
	}
}

void ULCOCameraUISubsystem::HandleViewfinderChanged(bool bInViewfinder)
{
	if (CameraUIWidget)
	{
		CameraUIWidget->SetCameraMode(bInViewfinder);

		// 뷰파인더에 들어갈 때만 줌 소리 (처음 붙을 때 상태 맞추기는 이 함수를 거치지 않아 소리 없음)
		if (bInViewfinder)
		{
			CameraUIWidget->PlayZoomSound();
		}
	}
}

// ---------- 내부 ----------

bool ULCOCameraUISubsystem::ShouldCreateForWorld(const UWorld* World) const
{
	if (!World || !World->IsGameWorld())
	{
		return false;
	}

	const FString MapName = UWorld::RemovePIEPrefix(World->GetMapName());
	if (MapName.IsEmpty())
	{
		return false;
	}

	for (const FName& ExcludedMapName : ExcludedMapNames)
	{
		if (MapName.Equals(ExcludedMapName.ToString(), ESearchCase::IgnoreCase))
		{
			return false;
		}
	}

	return true;
}
