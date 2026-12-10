#include "QuickSlot/LCOQuickSlotComponent.h"
#include "Core/LCOAudio.h"

#include "UI/LCOQuickSlotWidget.h"
#include "UI/LCODialogueSubsystem.h"
#include "UI/LCOTutorialSubsystem.h"
#include "UI/LCOLoadingSubsystem.h"
#include "Interaction/LCOHidingComponent.h"
#include "Engine/GameInstance.h"
#include "Inventory/InventoryComponent.h"
#include "Item/ItemData.h"
#include "Player/LCOPlayerController.h"
#include "Player/LCOPlayerCharacter.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ULCOQuickSlotComponent::ULCOQuickSlotComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SlotItemIDs.Init(NAME_None, NumSlots);

	// 휠 소리 기본값 (캐릭터 BP가 이 칸을 덮어쓰지 않아 그대로 적용됨, BP에서 바꾸면 그 값이 우선)
	static ConstructorHelpers::FObjectFinder<USoundBase> WheelOpenFinder(
		TEXT("/Game/Audio/SFX/QuickSlot/SFX_QuickSlot_WheelOpen.SFX_QuickSlot_WheelOpen"));
	static ConstructorHelpers::FObjectFinder<USoundBase> WheelHoverFinder(
		TEXT("/Game/Audio/SFX/QuickSlot/SFX_QuickSlot_WheelHover.SFX_QuickSlot_WheelHover"));
	static ConstructorHelpers::FObjectFinder<USoundBase> WheelConfirmFinder(
		TEXT("/Game/Audio/SFX/QuickSlot/SFX_QuickSlot_WheelConfirm.SFX_QuickSlot_WheelConfirm"));
	if (WheelOpenFinder.Succeeded())
	{
		WheelOpenSound = WheelOpenFinder.Object;
	}
	if (WheelHoverFinder.Succeeded())
	{
		WheelHoverSound = WheelHoverFinder.Object;
	}
	if (WheelConfirmFinder.Succeeded())
	{
		WheelConfirmSound = WheelConfirmFinder.Object;
	}

	// UV 라이트 소리 기본값 (캐릭터 BP를 고치지 않아도 적용됨)
	UVLightSwitchSound = TSoftObjectPtr<USoundBase>(
		FSoftObjectPath(TEXT("/Game/Audio/SFX/Item/SFX_Item_FlashlightSwitch.SFX_Item_FlashlightSwitch")));
}

float ULCOQuickSlotComponent::GetWheelEntryAngle(int32 WheelIndex)
{
	// 위쪽 0도, 시계 방향. 맨손은 위쪽 가운데, 카메라는 그 왼쪽, 손전등은 오른쪽, 소비 칸은 손전등 다음부터 시계 방향
	if (WheelIndex < 0 || WheelIndex >= NumWheelEntries)
	{
		return 0.f;
	}

	const float Step = 360.f / NumWheelEntries;
	if (WheelIndex == WheelBareHandIndex)
	{
		return 0.f;
	}

	if (WheelIndex == WheelCameraIndex)
	{
		return 360.f - Step;
	}

	return Step * (WheelIndex - WheelFlashlightIndex + 1);
}

void ULCOQuickSlotComponent::BeginPlay()
{
	Super::BeginPlay();

	// BP에서 배열 크기를 바꿨어도 항상 NumSlots(5)칸 유지
	SlotItemIDs.SetNum(NumSlots);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] Owner가 Pawn이 아님 - 플레이어 캐릭터에 붙여주세요"));
		return;
	}

	BindOwnerEvents();

	// 시작 시 이미 들고 있는 소비 아이템도 등록
	AutoAssignFromInventory();

	// 빙의가 BeginPlay보다 늦을 수 있으므로 컨트롤러 변경도 감시
	OwnerPawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::HandleControllerChanged);
	TrySetupForController(OwnerPawn->GetController());
}

void ULCOQuickSlotComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 휠이 열린 채로 레벨이 끝나도 시간 배율이 남지 않도록
	if (bWheelOpen)
	{
		CloseWheel(false);
	}

	// UV 라이트 정리
	if (UVLightActor)
	{
		TGuardValue<bool> SuppressUVSound(bSuppressUVLightSound, true);
		SetUVLightEquipped(false);
		UVLightActor->Destroy();
		UVLightActor = nullptr;
	}

	if (APlayerController* PC = CachedPC.Get())
	{
		if (QuickSlotMappingContext)
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				Subsystem->RemoveMappingContext(QuickSlotMappingContext);
			}
		}
	}

	UnbindOwnerEvents();
	RemoveWidgets();
	Super::EndPlay(EndPlayReason);
}

void ULCOQuickSlotComponent::BindOwnerEvents()
{
	// 손전등이 켜지면 UV 라이트 끄기
	if (ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		Character->OnFlashlightToggled.AddUniqueDynamic(this, &ThisClass::HandleFlashlightToggled);

		// 뷰파인더에 들어간 시각 (촬영 대기용)
		Character->OnViewfinderChanged.AddUniqueDynamic(this, &ThisClass::HandleViewfinderChanged);
	}

	// 인벤토리 변경
	if (UInventoryComponent* Inventory = GetInventory())
	{
		Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::HandleInventoryChanged);
	}
}

void ULCOQuickSlotComponent::UnbindOwnerEvents()
{
	if (ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		Character->OnFlashlightToggled.RemoveDynamic(this, &ThisClass::HandleFlashlightToggled);
		Character->OnViewfinderChanged.RemoveDynamic(this, &ThisClass::HandleViewfinderChanged);
	}

	if (UInventoryComponent* Inventory = GetInventory())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::HandleInventoryChanged);
	}
}

void ULCOQuickSlotComponent::HandleInventoryChanged()
{
	// UV 라이트 아이템을 잃으면 끄기
	if (bUVLightOn && !HasUVLight())
	{
		SetUVLightEquipped(false);
	}

	if (!HasUVLight())
	{
		bUVModeSelected = false;
	}

	// 슬롯 구성이 바뀌면 NotifySlotsChanged 안에서 위젯도 갱신됨
	if (AutoAssignFromInventory())
	{
		NotifySlotsChanged();
		return;
	}

	RefreshWidgets();
}

bool ULCOQuickSlotComponent::AutoAssignFromInventory()
{
	const UInventoryComponent* Inventory = GetInventory();
	if (!Inventory)
	{
		return false;
	}

	bool bChanged = false;

	// 1. 수량이 없거나 퀵슬롯에 넣을 수 없는 아이템은 비움
	for (int32 i = 0; i < NumSlots; ++i)
	{
		if (!SlotItemIDs[i].IsNone()
			&& (Inventory->GetItemCount(SlotItemIDs[i]) <= 0 || !CanAssignItem(SlotItemIDs[i])))
		{
			SlotItemIDs[i] = NAME_None;
			bChanged = true;
		}
	}

	// 2. 등록 안 된 소비 아이템으로 빈 칸 채우기 (얻은 순서대로)
	for (const FInventorySlot& InvSlot : Inventory->InventorySlots)
	{
		if (InvSlot.ItemID.IsNone() || InvSlot.Quantity <= 0
			|| !CanAssignItem(InvSlot.ItemID)
			|| FindSlotOfItem(InvSlot.ItemID) != INDEX_NONE)
		{
			continue;
		}

		const int32 EmptyIndex = SlotItemIDs.IndexOfByKey(NAME_None);
		if (EmptyIndex == INDEX_NONE)
		{
			break;
		}

		SlotItemIDs[EmptyIndex] = InvSlot.ItemID;
		bChanged = true;

		UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] 자동 등록: %d번 슬롯 = %s"), EmptyIndex + 1, *InvSlot.ItemID.ToString());
	}

	return bChanged;
}

// ======================================================================
// 컨트롤러 / 입력 / 위젯 준비
// ======================================================================

void ULCOQuickSlotComponent::HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	TrySetupForController(NewController);
}

void ULCOQuickSlotComponent::TrySetupForController(AController* NewController)
{
	APlayerController* PC = Cast<APlayerController>(NewController);
	if (!PC || !PC->IsLocalController() || CachedPC.Get() == PC)
	{
		return;
	}

	CachedPC = PC;

	// 퀵슬롯 전용 IMC 등록
	if (QuickSlotMappingContext)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(QuickSlotMappingContext, MappingContextPriority);
		}
	}

	// 컨트롤러의 InputComponent에 바인딩 (PlayerController 파일 수정 없이)
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PC->InputComponent);
	if (EIC && QuickSlotAction)
	{
		EIC->BindAction(QuickSlotAction, ETriggerEvent::Started, this, &ThisClass::HandleWheelStarted);
		EIC->BindAction(QuickSlotAction, ETriggerEvent::Triggered, this, &ThisClass::HandleWheelTriggered);
		EIC->BindAction(QuickSlotAction, ETriggerEvent::Completed, this, &ThisClass::HandleWheelCompleted);
		EIC->BindAction(QuickSlotAction, ETriggerEvent::Canceled, this, &ThisClass::HandleWheelCanceled);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] QuickSlotAction 미지정 또는 EnhancedInputComponent 없음 - Q 휠 비활성"));
	}

	// 카메라를 든 상태에서만 동작하는 촬영 키
	if (EIC && CaptureAction)
	{
		EIC->BindAction(CaptureAction, ETriggerEvent::Started, this, &ThisClass::HandleCapturePressed);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] CaptureAction 미지정 - 카메라를 들어도 촬영 키 없음"));
	}

	// 마우스 휠: 일반 ↔ UV
	if (EIC && UVLightKeyAction)
	{
		EIC->BindAction(UVLightKeyAction, ETriggerEvent::Started, this, &ThisClass::HandleLightModeInput);
	}

	CreateWidgets(PC);
}

void ULCOQuickSlotComponent::CreateWidgets(APlayerController* PC)
{
	RemoveWidgets();

	if (!WheelWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] WheelWidgetClass가 비어 있음"));
		return;
	}

	WheelWidget = CreateWidget<ULCOQuickSlotWidget>(PC, WheelWidgetClass);
	if (WheelWidget)
	{
		WheelWidget->AddToViewport(WheelZOrder);
		WheelWidget->SetVisibility(ESlateVisibility::Collapsed);
		WheelWidget->RefreshSlots(this);
	}
}

void ULCOQuickSlotComponent::RemoveWidgets()
{
	if (WheelWidget)
	{
		WheelWidget->RemoveFromParent();
		WheelWidget = nullptr;
	}
}

// ======================================================================
// 슬롯 등록 / 조회
// ======================================================================

bool ULCOQuickSlotComponent::AssignSlot(int32 SlotIndex, FName ItemID)
{
	if (!IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	if (ItemID.IsNone())
	{
		if (!SlotItemIDs[SlotIndex].IsNone())
		{
			SlotItemIDs[SlotIndex] = NAME_None;
			NotifySlotsChanged();
		}
		return true;
	}

	// 소비 아이템만 등록 가능 (열쇠, 증거품, DataTable에 없는 아이템은 불가)
	if (!CanAssignItem(ItemID))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] 등록 불가 - 소비 아이템이 아님: %s"), *ItemID.ToString());
		return false;
	}

	// 같은 아이템이 다른 슬롯에 있으면 비움 (한 아이템은 한 슬롯에만)
	const int32 ExistingIndex = FindSlotOfItem(ItemID);
	if (ExistingIndex != INDEX_NONE && ExistingIndex != SlotIndex)
	{
		SlotItemIDs[ExistingIndex] = NAME_None;
	}

	SlotItemIDs[SlotIndex] = ItemID;
	NotifySlotsChanged();
	return true;
}

FName ULCOQuickSlotComponent::GetSlotItem(int32 SlotIndex) const
{
	return SlotItemIDs.IsValidIndex(SlotIndex) ? SlotItemIDs[SlotIndex] : NAME_None;
}

int32 ULCOQuickSlotComponent::FindSlotOfItem(FName ItemID) const
{
	return ItemID.IsNone() ? INDEX_NONE : SlotItemIDs.IndexOfByKey(ItemID);
}

int32 ULCOQuickSlotComponent::GetSlotItemCount(int32 SlotIndex) const
{
	const FName ItemID = GetSlotItem(SlotIndex);
	const UInventoryComponent* Inventory = GetInventory();
	return (Inventory && !ItemID.IsNone()) ? Inventory->GetItemCount(ItemID) : 0;
}

bool ULCOQuickSlotComponent::CanAssignItem(FName ItemID) const
{
	if (ItemID.IsNone())
	{
		return false;
	}

	const UInventoryComponent* Inventory = GetInventory();
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData)
	{
		return false;
	}

	// 효과가 있는 소비 아이템만 퀵슬롯 등록 허용
	return ItemData->ItemType == EItemType::Consumable && !ItemData->BuffEffects.IsEmpty();
}

UInventoryComponent* ULCOQuickSlotComponent::GetInventory() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr;
}

const FItemData* ULCOQuickSlotComponent::GetSlotItemData(int32 SlotIndex) const
{
	const FName ItemID = GetSlotItem(SlotIndex);
	const UInventoryComponent* Inventory = GetInventory();
	return (Inventory && !ItemID.IsNone()) ? Inventory->GetItemData(ItemID) : nullptr;
}

bool ULCOQuickSlotComponent::HasFlashlight() const
{
	const UInventoryComponent* Inventory = GetInventory();
	return Inventory && !FlashlightItemID.IsNone() && Inventory->HasItem(FlashlightItemID);
}

bool ULCOQuickSlotComponent::HasUVLight() const
{
	const UInventoryComponent* Inventory = GetInventory();
	return Inventory && !UVLightItemID.IsNone() && Inventory->HasItem(UVLightItemID);
}

bool ULCOQuickSlotComponent::IsAnyLightOn() const
{
	return bUVLightOn || IsFlashlightOn();
}

void ULCOQuickSlotComponent::NotifySlotsChanged()
{
	RefreshWidgets();
	OnQuickSlotsChanged.Broadcast();
}

void ULCOQuickSlotComponent::RefreshWidgets()
{
	if (WheelWidget)
	{
		WheelWidget->RefreshSlots(this);
	}
}

void ULCOQuickSlotComponent::PlayUISound(USoundBase* Sound) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySound2D(this, Sound, SoundVolume, 1.f, 0.f, nullptr, nullptr, true);
	}
}

void ULCOQuickSlotComponent::SetHUDHiddenByCutscene(bool bHidden)
{
	bWheelBlockedByCutscene = bHidden;

	if (bHidden && bWheelOpen)
	{
		CloseWheel(false);
	}
}

// ======================================================================
// 사용
// ======================================================================

bool ULCOQuickSlotComponent::UseSlotFromInput(int32 SlotIndex)
{
	if (IsQuickSlotInputBlocked()) return false;
	return UseSlot(SlotIndex);
}

bool ULCOQuickSlotComponent::UseSlot(int32 SlotIndex)
{
	if (IsActionRestricted()) return false;
	if (!IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	const FName ItemID = GetSlotItem(SlotIndex);
	if (ItemID.IsNone())
	{
		return false;
	}

	if (GetSlotItemCount(SlotIndex) <= 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] %d번 슬롯 아이템(%s) 보유 수량 없음"), SlotIndex + 1, *ItemID.ToString());
		return false;
	}

	// 실제 효과 적용과 소모는 인벤토리에서 처리
	UInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !Inventory->UseItem(ItemID))
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] %d번 슬롯 아이템(%s) 사용 불가"), SlotIndex + 1, *ItemID.ToString());
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] %d번 슬롯 사용: %s"), SlotIndex + 1, *ItemID.ToString());
	OnQuickSlotItemUsed.Broadcast(SlotIndex, ItemID);
	PlayItemUseSound(ItemID);

	// UI를 갱신한다.
	RefreshWidgets();
	return true;
}

bool ULCOQuickSlotComponent::UseItemFromInventory(FName ItemID)
{
	if (IsActionRestricted()) return false;
	UInventoryComponent* Inventory = GetInventory();
	if (ItemID.IsNone() || !Inventory || !Inventory->UseItem(ItemID))
	{
		return false;
	}

	OnQuickSlotItemUsed.Broadcast(INDEX_NONE, ItemID);
	PlayItemUseSound(ItemID);
	RefreshWidgets();
	return true;
}

void ULCOQuickSlotComponent::PlayItemUseSound(FName ItemID) const
{
	// 소비 아이템만 (손전등 등 장비는 자체 소리가 있음)
	const UInventoryComponent* Inventory = GetInventory();
	const FItemData* ItemData = Inventory ? Inventory->GetItemData(ItemID) : nullptr;
	if (!ItemData || ItemData->ItemType != EItemType::Consumable)
	{
		return;
	}

	// 아이템별 소리(DT_ItemData UseSound) → 없으면 공용 ItemUseSound
	const TSoftObjectPtr<USoundBase>& SoundRef = ItemData->UseSound.IsNull() ? ItemUseSound : ItemData->UseSound;
	if (SoundRef.IsNull())
	{
		return;
	}

	// 짧은 소리라 처음 한 번만 동기 로드 (이후에는 메모리에 있음)
	if (USoundBase* Sound = SoundRef.LoadSynchronous())
	{
		LCOAudio::PlayGameplaySound2D(this, Sound);
	}
}

bool ULCOQuickSlotComponent::UseWheelEntry(int32 WheelIndex)
{
	if (IsQuickSlotInputBlocked()) return false;
	// 맨손: 손에 든 것을 모두 내려놓음 (카메라 내림 + 손전등 / UV 라이트 끔)
	if (WheelIndex == WheelBareHandIndex)
	{
		const bool bHadSomething = bCameraEquipped || IsAnyLightOn();
		SetCameraEquipped(false);
		SetUVLightEquipped(false);
		SetFlashlightOn(false);
		RefreshWidgets();
		return bHadSomething;
	}

	if (WheelIndex == WheelCameraIndex)
	{
		const bool bWasEquipped = bCameraEquipped;
		SetCameraEquipped(!bCameraEquipped);
		return bWasEquipped != bCameraEquipped;
	}

	if (WheelIndex == WheelFlashlightIndex)
	{
		if (!HasFlashlight() && !HasUVLight())
		{
			return false;
		}

		// 휠을 연 동안 이미 마우스 휠로 모드를 바꿨으면 켜진 불은 그대로 둠
		if (bLightModeChangedInWheel && IsAnyLightOn())
		{
			return true;
		}

		ToggleLight();
		return true;
	}

	return UseSlotFromInput(WheelToSlotIndex(WheelIndex));
}

// ======================================================================
// Q 휠
// ======================================================================

void ULCOQuickSlotComponent::BindGamepadInput(UEnhancedInputComponent& Input, UInputMappingContext& Mapping,
	TMap<FName, TObjectPtr<UInputAction>>& ButtonActions)
{
	UInputAction* Wheel = NewObject<UInputAction>(&Mapping);
	ButtonActions.Add(TEXT("QuickSlot"), Wheel);
	Input.BindAction(Wheel, ETriggerEvent::Started, this, &ThisClass::HandleGamepadWheelStarted);
	Input.BindAction(Wheel, ETriggerEvent::Triggered, this, &ThisClass::HandleGamepadWheelTriggered);
	Input.BindAction(Wheel, ETriggerEvent::Completed, this, &ThisClass::HandleGamepadWheelCompleted);
	Input.BindAction(Wheel, ETriggerEvent::Canceled, this, &ThisClass::HandleGamepadWheelCanceled);

	UInputAction* Capture = NewObject<UInputAction>(&Mapping);
	ButtonActions.Add(TEXT("Capture"), Capture);
	Input.BindAction(Capture, ETriggerEvent::Started, this, &ThisClass::HandleCapturePressed);

	UInputAction* LightMode = NewObject<UInputAction>(&Mapping);
	ButtonActions.Add(TEXT("PadLight"), LightMode);
	Input.BindAction(LightMode, ETriggerEvent::Started, this, &ThisClass::HandleGamepadLightMode);
}

void ULCOQuickSlotComponent::HandleGamepadWheelStarted()
{
	const APlayerController* PC = CachedPC.Get();
	if (bWheelOpen || !PC)
	{
		return;
	}
	const FVector2D Stick(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY));
	bGamepadStickArmed = Stick.SizeSquared() < FMath::Square(0.45);
	OpenWheel(true);
}

void ULCOQuickSlotComponent::HandleGamepadWheelTriggered()
{
	if (!IsUsingGamepadWheel())
	{
		return;
	}
	const APlayerController* PC = CachedPC.Get();
	if (!PC || IsQuickSlotInputBlocked())
	{
		CancelWheel();
		return;
	}

	const FVector2D Stick(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY));
	const double StrengthSquared = Stick.SizeSquared();
	if (StrengthSquared < FMath::Square(0.30))
	{
		bGamepadStickArmed = true;
	}
	if (bGamepadStickArmed && StrengthSquared >= FMath::Square(0.45))
	{
		const int32 Index = GetWheelEntryForDirection(Stick);
		if (IsWheelEntryAvailable(Index))
		{
			UpdateWheelSelection(Index);
		}
	}
}

void ULCOQuickSlotComponent::HandleGamepadWheelCompleted()
{
	HandleGamepadWheelTriggered();
	if (IsUsingGamepadWheel())
	{
		CloseWheel(true);
	}
}

void ULCOQuickSlotComponent::HandleGamepadWheelCanceled()
{
	if (IsUsingGamepadWheel())
	{
		CancelWheel();
	}
}

void ULCOQuickSlotComponent::HandleGamepadLightMode()
{
	if (!IsUsingGamepadWheel())
	{
		HandleLightModeInput();
	}
}

bool ULCOQuickSlotComponent::IsWheelEntryAvailable(int32 WheelIndex) const
{
	if (WheelIndex == WheelBareHandIndex)
	{
		return true;
	}
	if (WheelIndex == WheelCameraIndex)
	{
		return !IsCameraBlocked();
	}
	if (WheelIndex == WheelFlashlightIndex)
	{
		return HasFlashlight() || HasUVLight();
	}
	return GetSlotItemCount(WheelToSlotIndex(WheelIndex)) > 0;
}

void ULCOQuickSlotComponent::HandleWheelStarted()
{
	if (IsUsingGamepadWheel()) return;
	if (IsQuickSlotInputBlocked()) return;
	if (bSuppressWheelUntilRelease)
	{
		return;
	}

	if (bCameraEquipped)
	{
		bSuppressWheelUntilRelease = true;
		CloseWheel(false);
		return;
	}

	OpenWheel();
}

void ULCOQuickSlotComponent::HandleWheelTriggered()
{
	if (IsUsingGamepadWheel()) return;
	if (IsQuickSlotInputBlocked())
	{
		// A camera-held Q press stays suppressed until its release, including when UI interrupts it.
		bSuppressWheelUntilRelease = bCameraEquipped;
		CloseWheel(false);
		return;
	}
	APlayerController* PC = CachedPC.Get();
	if (bSuppressWheelUntilRelease || !bWheelOpen || !PC)
	{
		return;
	}

	// 시점 입력은 막혀 있지만 마우스 이동량은 그대로 읽을 수 있음
	float DeltaX = 0.f;
	float DeltaY = 0.f;
	PC->GetInputMouseDelta(DeltaX, DeltaY);

	WheelCursor += FVector2D(DeltaX, DeltaY);
	if (WheelCursor.Size() > WheelCursorMaxRadius)
	{
		WheelCursor = WheelCursor.GetSafeNormal() * WheelCursorMaxRadius;
	}

	UpdateWheelSelection(WheelCursor.Size() >= SelectDeadZone ? GetWheelEntryForDirection(WheelCursor) : INDEX_NONE);
}

int32 ULCOQuickSlotComponent::GetWheelEntryForDirection(const FVector2D& Direction) const
{
	const double AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(Direction.X, Direction.Y));
	int32 NewIndex = INDEX_NONE;
	double BestDifference = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < NumWheelEntries; ++Index)
	{
		const double Difference = FMath::Abs(FMath::FindDeltaAngleDegrees(AngleDeg, static_cast<double>(GetWheelEntryAngle(Index))));
		if (Difference < BestDifference)
		{
			BestDifference = Difference;
			NewIndex = Index;
		}
	}
	return NewIndex;
}

void ULCOQuickSlotComponent::UpdateWheelSelection(int32 NewIndex)
{
	if (NewIndex != SelectedWheelIndex)
	{
		SelectedWheelIndex = NewIndex;

		if (NewIndex != INDEX_NONE)
		{
			PlayUISound(WheelHoverSound);
		}

		if (WheelWidget)
		{
			WheelWidget->SetSelectedIndex(SelectedWheelIndex);
		}
	}
}

void ULCOQuickSlotComponent::HandleWheelCompleted()
{
	if (IsUsingGamepadWheel())
	{
		bSuppressWheelUntilRelease = false;
		return;
	}
	if (IsQuickSlotInputBlocked())
	{
		bSuppressWheelUntilRelease = false;
		CloseWheel(false);
		return;
	}
	if (bSuppressWheelUntilRelease)
	{
		bSuppressWheelUntilRelease = false;
		return;
	}

	CloseWheel(true);
}

void ULCOQuickSlotComponent::HandleWheelCanceled()
{
	if (IsUsingGamepadWheel())
	{
		bSuppressWheelUntilRelease = false;
		return;
	}
	if (bSuppressWheelUntilRelease)
	{
		bSuppressWheelUntilRelease = false;
		return;
	}

	CloseWheel(false);
}

void ULCOQuickSlotComponent::OpenWheel(bool bFromGamepad)
{
	if (IsQuickSlotInputBlocked()) return;
	APlayerController* PC = CachedPC.Get();
	if (bWheelOpen || !PC || !WheelWidget)
	{
		return;
	}

	bGamepadWheel = bFromGamepad;
	bWheelOpen = true;
	bLightModeChangedInWheel = false;
	WheelCursor = FVector2D::ZeroVector;
	SelectedWheelIndex = INDEX_NONE;

	// 휠이 열린 동안 시점 고정 (SetIgnoreLookInput은 카운트 방식이라 닫을 때 false로 한 번 되돌림)
	PC->SetIgnoreLookInput(true);

	// 슬로우 모션
	UGameplayStatics::SetGlobalTimeDilation(this, WheelTimeDilation);

	WheelWidget->RefreshSlots(this);
	WheelWidget->SetSelectedIndex(INDEX_NONE);
	WheelWidget->ShowQuickSlot();

	PlayUISound(WheelOpenSound);
}

void ULCOQuickSlotComponent::CancelWheel()
{
	// 휠은 키를 누를 때(Started)만 열리므로, 키를 누른 채 메뉴를 닫아도 다시 열리지 않음 (다시 누르면 열림)
	CloseWheel(/*bUseSelected*/ false);
}

void ULCOQuickSlotComponent::CloseWheel(bool bUseSelected)
{
	if (!bWheelOpen)
	{
		return;
	}

	const bool bWasGamepadWheel = bGamepadWheel;
	bGamepadWheel = false;
	bWheelOpen = false;

	if (APlayerController* PC = CachedPC.Get())
	{
		PC->SetIgnoreLookInput(false);
	}

	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);

	if (WheelWidget)
	{
		WheelWidget->HideQuickSlot();
	}

	const int32 IndexToUse = SelectedWheelIndex;
	SelectedWheelIndex = INDEX_NONE;
	WheelCursor = FVector2D::ZeroVector;

	if (!bUseSelected)
	{
		return;
	}

	if (IndexToUse != INDEX_NONE)
	{
		if (bWasGamepadWheel && bCameraEquipped)
		{
			if (IndexToUse == WheelCameraIndex)
			{
				return;
			}
			SetCameraEquipped(false);
		}
		if (UseWheelEntry(IndexToUse))
		{
			PlayUISound(WheelConfirmSound);
		}
	}

	// 휠 가운데(선택 없음)에서 떼면 아무것도 하지 않고 닫힘
}

// ======================================================================
// 카메라
// ======================================================================

void ULCOQuickSlotComponent::SetCameraEquipped(bool bEquip)
{
	if (bEquip && IsActionRestricted()) return;
	if (bEquip && IsCameraBlocked())
	{
		return;
	}

	// 대화창이 열려 있으면 카메라를 들 수 없음
	if (bEquip)
	{
		const APawn* OwnerPawn = Cast<APawn>(GetOwner());
		const APlayerController* PlayerController = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
		const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
		const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
		if (Dialogue && Dialogue->IsDialogueActive())
		{
			return;
		}
	}

	if (bCameraEquipped == bEquip)
	{
		return;
	}

	bCameraEquipped = bEquip;
	UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] %s"), bCameraEquipped ? TEXT("카메라 들기 (촬영 모드)") : TEXT("맨손"));

	OnCameraEquipChanged.Broadcast(bCameraEquipped);
	RefreshWidgets();
}

void ULCOQuickSlotComponent::SetCameraBlocked(FName Reason, bool bBlocked)
{
	if (bBlocked)
	{
		CameraBlockReasons.Add(Reason);
		SetCameraEquipped(false);
	}
	else
	{
		CameraBlockReasons.Remove(Reason);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] Camera blocked: %s (%s)"), bBlocked ? TEXT("true") : TEXT("false"), *Reason.ToString());
}

void ULCOQuickSlotComponent::HandleCapturePressed()
{
	if (IsQuickSlotInputBlocked()) return;
	// 맨손 / 휠 열림 / 메뉴 열림 / 일시정지 중에는 무시
	if (!bCameraEquipped || bWheelOpen)
	{
		return;
	}

	// 카메라를 드는 중 / 뷰파인더에 막 들어와 화면이 아직 밝아지는 중에는 무시 (입력은 버림)
	if (!IsCaptureReady())
	{
		return;
	}

	// 결과(플래시 / 실패 문구)는 카메라 컴포넌트 델리게이트 → LCOCameraUISubsystem이 처리
	if (ULCOCameraCaptureComponent* CameraCapture = GetOwner() ? GetOwner()->FindComponentByClass<ULCOCameraCaptureComponent>() : nullptr)
	{
		CameraCapture->Capture();
	}
}

// ======================================================================
// 손전등 / UV 라이트
// ======================================================================

void ULCOQuickSlotComponent::SetFlashlightOn(bool bOn)
{
	if (ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		Character->SetFlashlightOn(bOn);
	}
}

bool ULCOQuickSlotComponent::IsFlashlightOn() const
{
	const ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner());
	return Character && Character->IsFlashlightOn();
}

ELCOHeldLightState ULCOQuickSlotComponent::CaptureHeldLightState() const
{
	if (IsUVLightOn())
	{
		return ELCOHeldLightState::UVOn;
	}
	if (IsFlashlightOn())
	{
		return ELCOHeldLightState::FlashlightOn;
	}
	return IsUVModeSelected() ? ELCOHeldLightState::OffWithUVSelected : ELCOHeldLightState::Off;
}

void ULCOQuickSlotComponent::RestoreHeldLightState(ELCOHeldLightState State)
{
	TGuardValue<bool> SuppressUVSound(bSuppressUVLightSound, true);
	if (ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner()))
	{
		Character->ApplyFlashlightState(State == ELCOHeldLightState::FlashlightOn, false);
	}
	SetUVLightEquipped(State == ELCOHeldLightState::UVOn);
	bUVModeSelected = (State == ELCOHeldLightState::UVOn || State == ELCOHeldLightState::OffWithUVSelected) && HasUVLight();
	RefreshWidgets();
}

void ULCOQuickSlotComponent::ToggleLight()
{
	if (IsQuickSlotInputBlocked()) return;
	// 켜져 있으면 끄기
	if (IsAnyLightOn())
	{
		SetUVLightEquipped(false);
		SetFlashlightOn(false);
		RefreshWidgets();
		return;
	}

	// 꺼져 있으면 마지막 모드로 켜기 (손전등만 있으면 일반, UV만 있으면 UV)
	const bool bUseUV = HasUVLight() && (bUVModeSelected || !HasFlashlight());
	if (bUseUV)
	{
		SetUVLightEquipped(true);
	}
	else if (HasFlashlight())
	{
		SetFlashlightOn(true);
	}

	RefreshWidgets();
}

void ULCOQuickSlotComponent::SwitchLightMode()
{
	if (IsQuickSlotInputBlocked()) return;
	if (!IsAnyLightOn() || !HasUVLight())
	{
		return;
	}

	if (bUVLightOn)
	{
		if (!HasFlashlight())
		{
			return;
		}

		{
			// UV → 일반: 일반 손전등 켜는 소리(캐릭터)만
			TGuardValue<bool> SuppressUVSound(bSuppressUVLightSound, true);
			SetUVLightEquipped(false);
		}
		SetFlashlightOn(true);
		bUVModeSelected = false;
	}
	else
	{
		// SetUVLightEquipped 안에서 일반 손전등은 꺼짐
		SetUVLightEquipped(true);
	}

	RefreshWidgets();
}

void ULCOQuickSlotComponent::HandleLightModeInput()
{
	if (IsQuickSlotInputBlocked()) return;
	// 휠이 열려 있을 때
	if (bWheelOpen)
	{
		if (HasUVLight() && HasFlashlight())
		{
			if (IsAnyLightOn())
			{
				// 불이 켜져 있으면 바로 일반 ↔ UV 전환 (bUVModeSelected도 같이 바뀜)
				SwitchLightMode();
				bLightModeChangedInWheel = true;
			}
			else
			{
				// 꺼져 있으면 모드만 바꿈 (손전등 칸에서 떼면 그 모드로 켜짐)
				bUVModeSelected = !bUVModeSelected;
				RefreshWidgets();
			}
		}
		return;
	}

	SwitchLightMode();
}

void ULCOQuickSlotComponent::SetUVLightEquipped(bool bOn)
{
	if (bOn == bUVLightOn)
	{
		return;
	}

	if (bOn)
	{
		// UV 라이트 아이템을 획득한 경우에만 켤 수 있음
		if (!HasUVLight())
		{
			return;
		}

		AActor* UVLight = GetOrSpawnUVLight();
		if (!UVLight)
		{
			return;
		}

		bUVLightOn = true;
		bUVModeSelected = true;

		// 일반 손전등은 끔 (손에는 하나만). 켜져 있었으면 캐릭터가 끄는 소리를 내므로 UV 소리는 생략
		const bool bFlashlightWasOn = IsFlashlightOn();
		SetFlashlightOn(false);

		// 모델 보이기 → 빛 켜기
		UVLight->SetActorHiddenInGame(false);
		CallUVLightSwitch(UVLight, true);

		if (!bFlashlightWasOn)
		{
			PlayUVLightSound(true);
		}
	}
	else
	{
		bUVLightOn = false;

		if (UVLightActor)
		{
			// 빛 끄기 → 모델까지 숨기기
			CallUVLightSwitch(UVLightActor, false);
			UVLightActor->SetActorHiddenInGame(true);
		}

		PlayUVLightSound(false);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOQuickSlot] UV 라이트 %s"), bUVLightOn ? TEXT("켜짐") : TEXT("꺼짐"));
	OnUVLightChanged.Broadcast(bUVLightOn);
}

void ULCOQuickSlotComponent::HandleFlashlightToggled(bool bFlashlightOn)
{
	// 일반 손전등이 켜지면 UV 라이트는 끔
	if (bFlashlightOn)
	{
		if (bUVLightOn)
		{
			// 캐릭터가 이미 켜는 소리를 냄
			TGuardValue<bool> SuppressUVSound(bSuppressUVLightSound, true);
			SetUVLightEquipped(false);
		}
		bUVModeSelected = false;
	}

	RefreshWidgets();
}

void ULCOQuickSlotComponent::HandleViewfinderChanged(bool bInViewfinder)
{
	// 실제 시간 기준 (휠 슬로우 모션 등 시간 배율과 무관)
	const UWorld* World = GetWorld();
	ViewfinderEnteredTime = (bInViewfinder && World) ? World->GetRealTimeSeconds() : -1.0;
}

bool ULCOQuickSlotComponent::IsCaptureReady() const
{
	// 플레이어 캐릭터가 아니면 예전처럼 바로 촬영
	const ALCOPlayerCharacter* Character = Cast<ALCOPlayerCharacter>(GetOwner());
	if (!Character)
	{
		return true;
	}

	// 카메라를 드는 중 (아직 뷰파인더 밖)
	if (!Character->IsInViewfinder())
	{
		return false;
	}

	// 이벤트를 받기 전부터 뷰파인더 안이었으면 막지 않음
	const UWorld* World = GetWorld();
	if (ViewfinderEnteredTime < 0.0 || !World)
	{
		return true;
	}

	return World->GetRealTimeSeconds() - ViewfinderEnteredTime >= CaptureReadyDelay;
}

AActor* ULCOQuickSlotComponent::GetOrSpawnUVLight()
{
	if (UVLightActor)
	{
		return UVLightActor;
	}

	if (!UVLightClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] UVLightClass(BP_UVFlashlight)가 비어 있음"));
		return nullptr;
	}

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Owner;
	SpawnParams.Instigator = Cast<APawn>(Owner);
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	UVLightActor = World->SpawnActor<AActor>(UVLightClass, Owner->GetActorTransform(), SpawnParams);
	if (!UVLightActor)
	{
		return nullptr;
	}

	UVLightActor->SetActorEnableCollision(false);

	// 캐릭터 손전등(Spot Light)과 같은 위치에 부착. 없으면 캐릭터 루트
	USceneComponent* AttachTarget = Owner->FindComponentByClass<USpotLightComponent>();
	if (!AttachTarget)
	{
		AttachTarget = Owner->GetRootComponent();
	}
	UVLightActor->AttachToComponent(AttachTarget, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	// 시작은 꺼진 상태 + 모델 숨김
	CallUVLightSwitch(UVLightActor, false);
	UVLightActor->SetActorHiddenInGame(true);
	return UVLightActor;
}

void ULCOQuickSlotComponent::PlayUVLightSound(bool bOn) const
{
	if (bSuppressUVLightSound || UVLightSwitchSound.IsNull())
	{
		return;
	}

	// 짧은 소리라 처음 한 번만 동기 로드
	if (USoundBase* Sound = UVLightSwitchSound.LoadSynchronous())
	{
		LCOAudio::PlayGameplaySound2D(this, Sound, 1.f, bOn ? UVLightOnPitch : UVLightOffPitch);
	}
}

void ULCOQuickSlotComponent::CallUVLightSwitch(AActor* UVLight, bool bOn) const
{
	if (!UVLight)
	{
		return;
	}

	// BP 함수 SetUVLightOn(bool) 찾아서 호출
	UFunction* SwitchFunction = UVLight->FindFunction(UVLightSwitchFunctionName);
	if (!SwitchFunction || SwitchFunction->NumParms != 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOQuickSlot] %s에 %s(bool) 함수가 없음"),
			*UVLight->GetName(), *UVLightSwitchFunctionName.ToString());
		return;
	}

	struct FSwitchParams
	{
		bool bOn;
	};

	FSwitchParams Params{ bOn };
	UVLight->ProcessEvent(SwitchFunction, &Params);
}

bool ULCOQuickSlotComponent::IsActionRestricted() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ALCOPlayerController* PC = Pawn ? Cast<ALCOPlayerController>(Pawn->GetController()) : nullptr;
	return PC && PC->IsActionRestricted();
}

// Shared gate for player-driven wheel, capture and light-mode input.
bool ULCOQuickSlotComponent::IsQuickSlotInputBlocked() const
{
	if (bWheelBlockedByCutscene || IsActionRestricted() || UGameplayStatics::IsGamePaused(this)) return true;
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const APlayerController* PlayerController = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : CachedPC.Get();
	if (!PlayerController || PlayerController->bShowMouseCursor) return true;
	if (const ALCOPlayerController* LCOPC = Cast<ALCOPlayerController>(PlayerController))
	{
		if (LCOPC->IsInUIMode() || LCOPC->IsInPuzzleView() || LCOPC->IsDialogueLogOpen()) return true;
	}
	const ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (Dialogue && Dialogue->IsDialogueActive()) return true;
	const UGameInstance* GameInstance = PlayerController->GetGameInstance();
	if (GameInstance)
	{
		const ULCOTutorialSubsystem* Tutorial = GameInstance->GetSubsystem<ULCOTutorialSubsystem>();
		if (Tutorial && Tutorial->IsTutorialOpen()) return true;
		const ULCOLoadingSubsystem* Loading = GameInstance->GetSubsystem<ULCOLoadingSubsystem>();
		if (Loading && Loading->IsLoading()) return true;
	}
	const ULCOHidingComponent* Hiding = OwnerPawn ? OwnerPawn->FindComponentByClass<ULCOHidingComponent>() : nullptr;
	return Hiding && Hiding->IsHiding();
}
