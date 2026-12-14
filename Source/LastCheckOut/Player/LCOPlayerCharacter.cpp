#include "Player/LCOPlayerCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Player/LCOPlayerController.h"
#include "Core/LCOGameSettingsSubsystem.h"
#include "Player/LCOPlayerInteractionComponent.h"
#include "Player/LCOStaminaComponent.h"
#include "Player/LCOCameraOcclusionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "AI/SuspicionComponent.h"
#include "QuickSlot/LCOQuickSlotComponent.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Interaction/LCOHidingComponent.h"
#include "InputActionValue.h"
#include "Player/LCOSenseComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Player/LCOFootstepComponent.h"
#include "Components/SpotLightComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/CollisionProfile.h"
#include "Camera/PlayerCameraManager.h"
#include "Interaction/LCOInteractComponent.h"
#include "Interaction/LCOContainer.h"
#include "Interaction/LCODoor.h"
#include "Animation/AnimSequence.h"
#include "Item/LCOFieldItem.h"
#include "Animation/AnimInstance.h"
#include "NPC/LCONPCBase.h"
#include "LODSyncInterface.h"
#include "UI/LCOMonologueSubsystem.h"
#include "UI/LCODialogueSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "UObject/ConstructorHelpers.h"

ALCOPlayerCharacter::ALCOPlayerCharacter()
{
	// 달리기 상태, 시야각 갱신용
	PrimaryActorTick.bCanEverTick = true;

	// 충돌 캡슐 반지름: 엔진 기본 42는 몸보다 넓어서 방 안 물건 사이를 못 지나감 → 어깨 폭에 맞춰 줄임
	GetCapsuleComponent()->InitCapsuleSize(32.f, 96.f);
	// 스프링암: 3인칭일 때 거리 확보, 1인칭일 때는 길이 0
	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->SetRelativeLocation(FVector(0.f, 0.f, CameraPivotHeight));
	SpringArm->bUsePawnControlRotation = true;
	// 손전등 (눈 높이 스프링암 시작점에 부착, 기본 꺼짐)(Camera->bUsePawnControlRotation =
	// 1인칭 손전등 팔 (카메라에 부착, 내 화면에서만 보임, 기본 숨김)
	FlashlightArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FlashlightArmsMesh"));
	FlashlightArmsMesh->SetupAttachment(Camera);
	FlashlightArmsMesh->SetOnlyOwnerSee(true);
	FlashlightArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FlashlightArmsMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FlashlightArmsMesh->CastShadow = false;
	FlashlightArmsMesh->SetVisibility(false);

	// 1인칭 손전등 팔이 들고 있는 손전등 모델
	FirstPersonFlashlightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonFlashlightMesh"));
	FirstPersonFlashlightMesh->SetupAttachment(FlashlightArmsMesh, TEXT("hand_r"));
	FirstPersonFlashlightMesh->SetOnlyOwnerSee(true);
	FirstPersonFlashlightMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonFlashlightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonFlashlightMesh->CastShadow = false;
	FirstPersonFlashlightMesh->SetVisibility(false);
	FlashlightComponent = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	FlashlightComponent->SetupAttachment(SpringArm);
	FlashlightComponent->SetRelativeLocation(FlashlightOffset);
	FlashlightComponent->Intensity = 5000.f;
	FlashlightComponent->AttenuationRadius = 1500.f;
	FlashlightComponent->InnerConeAngle = 15.f;
	FlashlightComponent->OuterConeAngle = 28.f;
	FlashlightComponent->SetVisibility(false);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	CameraOcclusionComponent = CreateDefaultSubobject<ULCOCameraOcclusionComponent>(TEXT("CameraOcclusion"));
	CameraCaptureComponent = CreateDefaultSubobject<ULCOCameraCaptureComponent>(TEXT("CameraCapture"));
	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("Inventory"));
	InteractionComponent = CreateDefaultSubobject<ULCOPlayerInteractionComponent>(TEXT("PlayerInteraction"));
	StaminaComponent = CreateDefaultSubobject<ULCOStaminaComponent>(TEXT("Stamina"));
	SenseComponent = CreateDefaultSubobject<ULCOSenseComponent>(TEXT("Sense"));
	SuspicionComponent = CreateDefaultSubobject<USuspicionComponent>(TEXT("SuspicionComponent"));
	QuickSlotComponent = CreateDefaultSubobject<ULCOQuickSlotComponent>(TEXT("QuickSlot"));
	HidingComponent = CreateDefaultSubobject<ULCOHidingComponent>(TEXT("Hiding"));
	FootstepComponent = CreateDefaultSubobject<ULCOFootstepComponent>(TEXT("Footstep"));
	// 1인칭 전용 몸 메시 (내 화면에서만 보임, 3인칭 메시 포즈를 복사)
	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FirstPersonMesh->CastShadow = false; // 그림자는 3인칭 메시가 담당
	// 1인칭 메시는 별도 시야각 / 크기로 그려서 벽에 팔이 파묻히지 않게 함
	Camera->bEnableFirstPersonFieldOfView = true;
	Camera->bEnableFirstPersonScale = true;
	HeldCameraMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldCameraMesh"));
	HeldCameraMesh->SetupAttachment(GetMesh());
	HeldCameraMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldCameraMesh->SetVisibility(false);
	// 1인칭용 카메라 그림자 (내 화면에서는 숨기고 그림자만, 기본 숨김)
	HeldCameraShadowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldCameraShadowMesh"));
	HeldCameraShadowMesh->SetupAttachment(GetMesh());
	HeldCameraShadowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeldCameraShadowMesh->SetOwnerNoSee(true);
	HeldCameraShadowMesh->bCastHiddenShadow = true;
	HeldCameraShadowMesh->SetVisibility(false);
	// 손전등 모델 (손 카메라와 같은 방식으로 손에 부착, 기본 숨김)
	FlashlightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlashlightMesh"));
	FlashlightMesh->SetupAttachment(GetMesh());
	FlashlightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlashlightMesh->SetVisibility(false);
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	// 1인칭에서 메시를 숨겨도 그림자는 보이도록
	GetMesh()->bCastHiddenShadow = true;

	// 외형 메시 (메타휴먼 등). 메시는 BP에서 지정, 지정 안 하면 아무것도 안 그려짐
	AppearanceBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("AppearanceBody"));
	AppearanceBody->SetupAttachment(GetMesh());
	AppearanceBody->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	AppearanceBody->bCastHiddenShadow = true;

	// 얼굴은 원래 메시에 바로 붙임 (ABP_Face가 붙어 있는 부모 메시에서 머리 / 목 자세를 복사하기 때문)
	AppearanceFace = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("AppearanceFace"));
	AppearanceFace->SetupAttachment(GetMesh());
	AppearanceFace->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	AppearanceFace->bCastHiddenShadow = true;

	AppearanceOutfit = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("AppearanceOutfit"));
	AppearanceOutfit->SetupAttachment(GetMesh());
	AppearanceOutfit->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	AppearanceOutfit->bCastHiddenShadow = true;

	// 1인칭용 외형 (1인칭 메시와 같은 방식: 내 화면에서만, 1인칭 시야각 / 크기로 그림, 그림자 없음)
	FirstPersonAppearanceBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonAppearanceBody"));
	FirstPersonAppearanceOutfit = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonAppearanceOutfit"));
	for (USkeletalMeshComponent* FirstPersonPart : { FirstPersonAppearanceBody.Get(), FirstPersonAppearanceOutfit.Get() })
	{
		FirstPersonPart->SetupAttachment(FirstPersonMesh);
		FirstPersonPart->SetOnlyOwnerSee(true);
		FirstPersonPart->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		FirstPersonPart->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		FirstPersonPart->CastShadow = false;
	}

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);

	// 제자리 회전 애니메이션 기본값 (45 / 90 / 135 / 180, BP에서 바꿀 수 있음)
	auto LoadTurnAnims = [](const TCHAR* Prefix, const TCHAR* Side, TArray<TObjectPtr<UAnimSequence>>& OutAnims)
	{
		for (const TCHAR* Angle : { TEXT("045"), TEXT("090"), TEXT("135"), TEXT("180") })
		{
			const FString Path = FString::Printf(TEXT("/Game/Characters/Player/Anims/TurnInPlace/%s_%s_%s.%s_%s_%s"), Prefix, Angle, Side, Prefix, Angle, Side);
			ConstructorHelpers::FObjectFinder<UAnimSequence> Finder(*Path);
			if (Finder.Succeeded())
			{
				OutAnims.Add(Finder.Object);
			}
		}
	};
	LoadTurnAnims(TEXT("M_Neutral_Stand_Turn"), TEXT("L"), StandTurnLeftAnims);
	LoadTurnAnims(TEXT("M_Neutral_Stand_Turn"), TEXT("R"), StandTurnRightAnims);
	LoadTurnAnims(TEXT("M_Neutral_Crouch_Idle_Turn"), TEXT("L"), CrouchTurnLeftAnims);
	LoadTurnAnims(TEXT("M_Neutral_Crouch_Idle_Turn"), TEXT("R"), CrouchTurnRightAnims);
}

void ALCOPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 그래픽 설정이 바뀔 수 있으므로 1초마다 확인 (바뀔 때만 적용)
	GetWorldTimerManager().SetTimer(HairCardsFallbackTimer, this, &ThisClass::RefreshHairCardsFallback, 1.f, true, 0.f);

	// 웅크리기 설정 (BP에서 바꾼 값 반영)
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(CrouchedHalfHeight);
	// 서 있을 때 가속 / 감속 기억 (웅크렸다 일어날 때 복구용)
	StandingMaxAcceleration = GetCharacterMovement()->MaxAcceleration;
	StandingBrakingDeceleration = GetCharacterMovement()->BrakingDecelerationWalking;

	// 상호작용 트레이스(GetPawnViewLocation)가 웅크렸을 때도 카메라 높이와 맞도록
	CrouchedEyeHeight = CrouchedCameraPivotHeight;

	CurrentCameraHeight = CameraPivotHeight;

	// BP에서 바꾼 값 반영
	UpdateMoveSpeed();
	Camera->SetFieldOfView(DefaultFOV);
	// 1인칭 팔 시야각 / 크기 (BP 값 반영)
	Camera->SetFirstPersonFieldOfView(FirstPersonArmsFOV);
	Camera->SetFirstPersonScale(FirstPersonArmsScale);
	FirstPersonMesh->HideBoneByName(TEXT("neck_01"), EPhysBodyOp::PBO_None);

	QuickSlotComponent->OnCameraEquipChanged.AddDynamic(this, &ALCOPlayerCharacter::HandleCameraEquipChanged);
	QuickSlotComponent->OnUVLightChanged.AddDynamic(this, &ALCOPlayerCharacter::HandleUVLightChanged);
	// 좌클릭 촬영 결과 → 찍는 몽타주 (퀵슬롯이 Capture를 호출하면 결과 델리게이트로 받음)
	CameraCaptureComponent->OnPhotoCaptured.AddDynamic(this, &ALCOPlayerCharacter::HandlePhotoCaptured);
	CameraCaptureComponent->OnCaptureFailed.AddDynamic(this, &ALCOPlayerCharacter::HandleCaptureFailed);
	// 외형 메시 연결 (시점 설정 전에 해야 1인칭 표시 처리가 같이 적용됨)
	SetupAppearanceMeshes();
	SetViewMode(DefaultViewMode);
	
	// 감각 사용 횟수 초기화는 SenseComponent::BeginPlay에서

	// 버프 포스트 프로세스 등록 (강도 0으로 시작)
	MoveSpeedBuffPostProcessMID = CreateBuffPostProcess(MoveSpeedBuffPostProcessMaterial);
	// 숨을 때 진행 중이던 행동 정리
	HidingComponent->OnHidingChanged.AddUniqueDynamic(this, &ALCOPlayerCharacter::HandleHidingChanged);
	// BP에서 바꾼 위치 반영, 시작은 꺼짐
	FlashlightComponent->SetRelativeLocation(FlashlightOffset);
	// 1인칭 손전등 팔 애니메이션 (항상 재생해 두고, 켜져 있을 때만 보임)
	if (FlashlightArmsAnim)
	{
		FlashlightArmsMesh->PlayAnimation(FlashlightArmsAnim, true);
	}
	SetFlashlightOn(false);
}

void ALCOPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	UpdateSprint(DeltaSeconds);
	UpdateBuffEffects(DeltaSeconds);
	UpdateConversationTarget();
	UpdateConversationFocus(DeltaSeconds);
	UpdateCameraFOV(DeltaSeconds);
	UpdateHeadBob(DeltaSeconds);
	UpdateFlashlight();
	UpdateContainerFocus(DeltaSeconds);
	// 몸 메시를 벽에서 밀어낸 뒤에 머리 높이를 읽도록 먼저
	UpdateMeshWallPush(DeltaSeconds);
	UpdateCameraHeight(DeltaSeconds);
	UpdateContainerCrouch();
	UpdatePendingCrouch();
	UpdateFirstPersonArms();
	UpdateTurnInPlace(DeltaSeconds);
	// 카메라를 든 팔을 화면 안쪽으로 (손 카메라 위치가 정해진 다음 다가가는 연출이 그걸 보고 따라가도록 먼저)
	UpdateCameraHoldView(DeltaSeconds);
	// 카메라 위치가 다 정해진 뒤에 손에 든 카메라 쪽으로 옮기는 연출을 덧붙임
	UpdateViewfinderZoomIn(DeltaSeconds);
	// 1인칭 손 카메라 위치 / 회전 보정 (게임 실행 중 디테일 패널에서 값을 바꾸면 바로 반영)
	if (bCameraEquipped)
	{
		UpdateHeldCameraOffset();
	}
}

void ALCOPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		UE_LOG(LogTemp, Error, TEXT("[LCOPlayerCharacter] EnhancedInputComponent not found"));
		return;
	}

	if (MoveAction)
	{
		EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ALCOPlayerCharacter::Move);
	}

	if (LookAction)
	{
		EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &ALCOPlayerCharacter::Look);
	}

	if (SprintAction)
	{
		// 누르고 있는 동안 달리기
		EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &ALCOPlayerCharacter::StartSprint);
		EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &ALCOPlayerCharacter::StopSprint);
	}

	if (InteractAction)
	{
		EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &ALCOPlayerCharacter::Interact);
	}

#if !UE_BUILD_SHIPPING
	if (ToggleViewAction)
	{
		EIC->BindAction(ToggleViewAction, ETriggerEvent::Started, this, &ALCOPlayerCharacter::ToggleView);
	}
#endif

	// 촬영 입력은 LCOQuickSlotComponent::HandleCapturePressed에서만 처리 (중복 바인딩으로 Capture()가 두 번 호출되던 문제 수정)
	if (CrouchAction)
	{
		EIC->BindAction(CrouchAction, ETriggerEvent::Started, this, &ALCOPlayerCharacter::CrouchPressed);
		EIC->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ALCOPlayerCharacter::CrouchReleased);
	}
	if (SenseAction)
	{
		// 떼면 취소 (IA에 Hold 트리거가 들어가 있어도 동작하도록 Canceled도 연결)
		EIC->BindAction(SenseAction, ETriggerEvent::Started, this, &ALCOPlayerCharacter::SensePressed);
		EIC->BindAction(SenseAction, ETriggerEvent::Completed, this, &ALCOPlayerCharacter::SenseReleased);
		EIC->BindAction(SenseAction, ETriggerEvent::Canceled, this, &ALCOPlayerCharacter::SenseReleased);
	}

	SetupGamepadInput(*EIC);
}

void ALCOPlayerCharacter::SetupGamepadInput(UEnhancedInputComponent& Input)
{
	RemoveGamepadInput();
	const APlayerController* PC = Cast<APlayerController>(Controller);
	UEnhancedInputLocalPlayerSubsystem* Subsystem = PC
		? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer())
		: nullptr;
	if (!Subsystem)
	{
		return;
	}

	GamepadMappingContext = NewObject<UInputMappingContext>(this);
	GamepadInputSubsystem = Subsystem;
	const auto MapStick = [this](const FKey& Key)
	{
		UInputAction* Action = NewObject<UInputAction>(GamepadMappingContext);
		Action->ValueType = EInputActionValueType::Axis2D;
		UInputModifierDeadZone* DeadZone = NewObject<UInputModifierDeadZone>(GamepadMappingContext);
		DeadZone->Type = EDeadZoneType::Radial;
		DeadZone->LowerThreshold = 0.22f;
		GamepadMappingContext->MapKey(Action, Key).Modifiers.Add(DeadZone);
		return Action;
	};

	const UInputAction* GamepadMove = MapStick(EKeys::Gamepad_Left2D);
	Input.BindAction(GamepadMove, ETriggerEvent::Triggered, this, &ThisClass::MoveWithGamepad);
	Input.BindAction(GamepadMove, ETriggerEvent::Completed, this, &ThisClass::StopGamepadMove);
	Input.BindAction(GamepadMove, ETriggerEvent::Canceled, this, &ThisClass::StopGamepadMove);

	const UInputAction* GamepadLook = MapStick(EKeys::Gamepad_Right2D);
	Input.BindAction(GamepadLook, ETriggerEvent::Triggered, this, &ThisClass::LookWithGamepad);

	UInputAction* GamepadSprint = NewObject<UInputAction>(GamepadMappingContext);
	GamepadButtonActions.Add(TEXT("Sprint"), GamepadSprint);
	Input.BindAction(GamepadSprint, ETriggerEvent::Started, this, &ThisClass::StartGamepadSprint);
	Input.BindAction(GamepadSprint, ETriggerEvent::Completed, this, &ThisClass::StopGamepadSprint);
	Input.BindAction(GamepadSprint, ETriggerEvent::Canceled, this, &ThisClass::StopGamepadSprint);

	if (InteractAction)
	{
		GamepadButtonActions.Add(TEXT("Interact"), InteractAction);
	}
	if (CrouchAction)
	{
		GamepadButtonActions.Add(TEXT("Crouch"), CrouchAction);
	}
	if (SenseAction)
	{
		GamepadButtonActions.Add(TEXT("Sense"), SenseAction);
	}

	QuickSlotComponent->BindGamepadInput(Input, *GamepadMappingContext, GamepadButtonActions);
	RefreshGamepadBindings();
	Subsystem->AddMappingContext(GamepadMappingContext, 0);
	if (ULCOGameSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<ULCOGameSettingsSubsystem>())
	{
		Settings->OnGamepadBindingsChanged.AddUObject(this, &ThisClass::RefreshGamepadBindings);
	}
}

void ALCOPlayerCharacter::RefreshGamepadBindings()
{
	QuickSlotComponent->CancelWheel();
	for (const auto& Entry : GamepadButtonActions)
	{
		GamepadMappingContext->UnmapAllKeysFromAction(Entry.Value);
		GamepadMappingContext->MapKey(Entry.Value, ULCOGameSettingsSubsystem::GetGamepadKeyForWorld(this, Entry.Key));
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = GamepadInputSubsystem.Get())
	{
		Subsystem->RequestRebuildControlMappings();
	}
}

void ALCOPlayerCharacter::RemoveGamepadInput()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (ULCOGameSettingsSubsystem* Settings = GI->GetSubsystem<ULCOGameSettingsSubsystem>())
		{
			Settings->OnGamepadBindingsChanged.RemoveAll(this);
		}
	}
	GamepadButtonActions.Reset();
	if (GamepadMappingContext && GamepadInputSubsystem.IsValid())
	{
		GamepadInputSubsystem->RemoveMappingContext(GamepadMappingContext);
	}
	GamepadInputSubsystem.Reset();
	GamepadMappingContext = nullptr;
	StopGamepadMove();
}

void ALCOPlayerCharacter::UnPossessed()
{
	QuickSlotComponent->CancelWheel();
	RemoveGamepadInput();
	Super::UnPossessed();
}

void ALCOPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveGamepadInput();
	Super::EndPlay(EndPlayReason);
}

void ALCOPlayerCharacter::MoveWithGamepad(const FInputActionValue& Value)
{
	bGamepadMoveActive = true;
	Move(Value);
}

void ALCOPlayerCharacter::StopGamepadMove()
{
	bGamepadMoveActive = false;
}

void ALCOPlayerCharacter::LookWithGamepad(const FInputActionValue& Value)
{
	if (ALCOPlayerController* PC = Cast<ALCOPlayerController>(Controller))
	{
		constexpr float DegreesPerSecond = 150.f;
		const FVector2D Delta = Value.Get<FVector2D>() * (DegreesPerSecond * GetWorld()->GetDeltaSeconds() * LookSensitivity);
		PC->AddGamepadLookInput(Delta.X, Delta.Y * (bInvertLookY ? -1.f : 1.f));
	}
}

void ALCOPlayerCharacter::StartGamepadSprint()
{
	bGamepadSprint = true;
}

void ALCOPlayerCharacter::StopGamepadSprint()
{
	bGamepadSprint = false;
}

// ---------- 이동 / 시점 입력 ----------

void ALCOPlayerCharacter::Move(const FInputActionValue& Value)
{
	if (!Controller)
	{
		return;
	}

	// 수납장 여는 / 찾는 / 닫는 동작 중에는 못 움직임 (닫는 동작이 끝나면 EndContainerLooting에서 풀림)
	// 수납장이 사라졌고 재생 중인 동작도 없으면 갇히지 않게 그냥 움직임
	if (bLootingContainer)
	{
		const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (OpenedContainer.IsValid() || (AnimInstance && AnimInstance->IsAnyMontagePlaying()))
		{
			return;
		}
	}

	const FVector2D Input = Value.Get<FVector2D>();

	// 카메라가 바라보는 방향(Yaw) 기준으로 이동
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	AddMovementInput(Forward, Input.Y);
	AddMovementInput(Right, Input.X);
}

void ALCOPlayerCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Input = Value.Get<FVector2D>();
	AddControllerYawInput(Input.X * LookSensitivity);
	AddControllerPitchInput(Input.Y * LookSensitivity * (bInvertLookY ? -1.f : 1.f));
}

// ---------- 제자리 회전 ----------

namespace LCOTurnInPlace
{
	// 회전 애니메이션 root 본의 Yaw
	float GetRootYaw(const UAnimSequence* Anim, float Time)
	{
		return Anim->ExtractRootTrackTransform(FAnimExtractContext(static_cast<double>(Time)), nullptr).Rotator().Yaw;
	}
}

const ALCOPlayerCharacter* ULCOTurnInPlaceAnimLibrary::GetOwnerCharacter(const UObject* AnimContext)
{
	const UAnimInstance* AnimInstance = Cast<UAnimInstance>(AnimContext);
	return AnimInstance ? Cast<ALCOPlayerCharacter>(AnimInstance->GetOwningActor()) : nullptr;
}

float ULCOTurnInPlaceAnimLibrary::GetAnimTurnYawOffset(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	return Character ? Character->TurnYawOffset : 0.f;
}

FRotator ULCOTurnInPlaceAnimLibrary::GetAnimTurnRootRotation(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	return Character ? FRotator(0.f, Character->TurnYawOffset * Character->TurnInPlaceRootYawSign, 0.f) : FRotator::ZeroRotator;
}

FRotator ULCOTurnInPlaceAnimLibrary::GetAnimTurnSpineRotation(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	if (!Character)
	{
		return FRotator::ZeroRotator;
	}
	// spine_01 / 02 / 03 세 개가 나눠서 비틂
	return FRotator(0.f, -Character->TurnYawOffset * Character->TurnInPlaceRootYawSign * Character->TurnInPlaceSpineTwistRatio / 3.f, 0.f);
}

bool ULCOTurnInPlaceAnimLibrary::GetAnimIsTurningInPlace(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	return Character && Character->bTurningInPlace;
}

UAnimSequenceBase* ULCOTurnInPlaceAnimLibrary::GetAnimTurnSequence(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	return Character ? Character->CurrentTurnAnim.Get() : nullptr;
}

float ULCOTurnInPlaceAnimLibrary::GetAnimTurnTime(const UObject* AnimContext)
{
	const ALCOPlayerCharacter* Character = GetOwnerCharacter(AnimContext);
	return Character ? Character->TurnTime : 0.f;
}

void ALCOPlayerCharacter::UpdateTurnInPlace(float DeltaSeconds)
{
	const float ActorYaw = GetActorRotation().Yaw;
	if (!bTurnBodyYawInitialized)
	{
		TurnBodyYaw = ActorYaw;
		bTurnBodyYawInitialized = true;
	}

	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	const bool bCanTurnInPlace = bEnableTurnInPlace
		&& MoveComp->IsMovingOnGround()
		&& MoveComp->Velocity.Size2D() <= TurnInPlaceMaxSpeed
		&& MoveComp->GetCurrentAcceleration().IsNearlyZero()
		&& !(AnimInstance && AnimInstance->IsAnyMontagePlaying())
		&& !bLootingContainer
		&& !(HidingComponent && HidingComponent->IsHiding());

	if (!bCanTurnInPlace)
	{
		// 움직이거나 다른 동작 중이면 다리를 몸 방향으로 맞춤
		bTurningInPlace = false;
		TurnBodyYaw = FMath::RInterpTo(FRotator(0.f, TurnBodyYaw, 0.f), FRotator(0.f, ActorYaw, 0.f), DeltaSeconds, TurnInPlaceAlignSpeed).Yaw;
	}
	else if (bTurningInPlace && CurrentTurnAnim && bTurnAnimCrouched != bIsCrouched)
	{
		// 회전 도중 일어서거나 앉으면 회전 애니메이션을 끊고 바로 자세를 바꿈 (남은 각도는 다음 회전이 이어서 처리)
		bTurningInPlace = false;
	}
	else if (bTurningInPlace && CurrentTurnAnim)
	{
		// 애니메이션 root 회전 진행도에 맞춰 다리 방향을 돌림 (발 디딤과 몸 회전이 맞게)
		TurnTime += DeltaSeconds * TurnInPlacePlayRate;
		const float Length = CurrentTurnAnim->GetPlayLength();
		const float Alpha = Length > KINDA_SMALL_NUMBER ? FMath::Clamp(TurnTime / Length, 0.f, 1.f) : 1.f;
		float Progress = Alpha;
		if (TurnProgressCurve.Num() >= 2)
		{
			const float Index = Alpha * (TurnProgressCurve.Num() - 1);
			const int32 I0 = FMath::FloorToInt(Index);
			const int32 I1 = FMath::Min(I0 + 1, TurnProgressCurve.Num() - 1);
			Progress = FMath::Lerp(TurnProgressCurve[I0], TurnProgressCurve[I1], Index - I0);
		}
		TurnBodyYaw = TurnStartBodyYaw + TurnAngle * Progress;
		if (Alpha >= 1.f)
		{
			bTurningInPlace = false;
		}
		else if (Progress >= 0.98f)
		{
			// 몸은 다 돌았고 자세 정리 구간: 그 사이 화면을 더 돌렸으면 바로 다음 회전
			const float Diff = FRotator::NormalizeAxis(ActorYaw - TurnBodyYaw);
			if (FMath::Abs(Diff) >= TurnInPlaceThreshold)
			{
				StartTurnInPlace(Diff);
			}
		}
	}
	else
	{
		bTurningInPlace = false;
		// 화면이 다리보다 일정 각도 이상 돌아가면 발을 옮기며 회전
		const float Diff = FRotator::NormalizeAxis(ActorYaw - TurnBodyYaw);
		if (FMath::Abs(Diff) >= TurnInPlaceThreshold)
		{
			StartTurnInPlace(Diff);
		}
	}

	// 상체가 너무 비틀어지면 다리를 끌고 감
	float Offset = FRotator::NormalizeAxis(TurnBodyYaw - ActorYaw);
	const float ClampedOffset = FMath::Clamp(Offset, -TurnInPlaceMaxTwist, TurnInPlaceMaxTwist);
	if (ClampedOffset != Offset)
	{
		const float Push = ClampedOffset - Offset;
		TurnBodyYaw += Push;
		TurnStartBodyYaw += Push;
		Offset = ClampedOffset;
	}
	TurnBodyYaw = FRotator::NormalizeAxis(TurnBodyYaw);
	TurnYawOffset = Offset;
}

void ALCOPlayerCharacter::StartTurnInPlace(float InTurnAngle)
{
	const bool bRight = InTurnAngle > 0.f;
	const TArray<TObjectPtr<UAnimSequence>>& Anims = bIsCrouched
		? (bRight ? CrouchTurnRightAnims : CrouchTurnLeftAnims)
		: (bRight ? StandTurnRightAnims : StandTurnLeftAnims);

	// 각도에 가장 가까운 애니메이션 (45 / 90 / 135 / 180 순서)
	const int32 Index = Anims.Num() > 0 ? FMath::Clamp(FMath::RoundToInt(FMath::Abs(InTurnAngle) / 45.f) - 1, 0, Anims.Num() - 1) : INDEX_NONE;
	UAnimSequence* Anim = Anims.IsValidIndex(Index) ? Anims[Index].Get() : nullptr;
	if (!Anim)
	{
		// 애니메이션이 없으면 다리만 바로 맞춤
		TurnBodyYaw += InTurnAngle;
		return;
	}

	CurrentTurnAnim = Anim;
	TurnTime = 0.f;
	TurnStartBodyYaw = TurnBodyYaw;
	TurnAngle = InTurnAngle;
	bTurningInPlace = true;
	bTurnAnimCrouched = bIsCrouched;

	// root 회전 진행 곡선 (0 ~ 1). 180도 넘게 도는 애니메이션도 이어지도록 조금씩 누적
	constexpr int32 NumSamples = 31;
	const float Length = Anim->GetPlayLength();
	TArray<float> Accumulated;
	Accumulated.Reserve(NumSamples);
	Accumulated.Add(0.f);
	float PrevYaw = LCOTurnInPlace::GetRootYaw(Anim, 0.f);
	float Total = 0.f;
	for (int32 i = 1; i < NumSamples; ++i)
	{
		const float Yaw = LCOTurnInPlace::GetRootYaw(Anim, Length * i / (NumSamples - 1));
		Total += FRotator::NormalizeAxis(Yaw - PrevYaw);
		PrevYaw = Yaw;
		Accumulated.Add(Total);
	}

	TurnProgressCurve.Reset(NumSamples);
	for (int32 i = 0; i < NumSamples; ++i)
	{
		// root 회전이 거의 없는 애니메이션이면 부드러운 곡선으로 대신함
		TurnProgressCurve.Add(FMath::Abs(Total) > 5.f
			? Accumulated[i] / Total
			: FMath::SmoothStep(0.f, 1.f, static_cast<float>(i) / (NumSamples - 1)));
	}
}

void ALCOPlayerCharacter::StartSprint()
{
	bWantsToSprint = true;
}

void ALCOPlayerCharacter::StopSprint()
{
	bWantsToSprint = false;
}

void ALCOPlayerCharacter::UpdateSprint(float DeltaSeconds)
{
	const float HorizontalSpeed = GetVelocity().Size2D();
	const bool bOnGround = GetCharacterMovement()->IsMovingOnGround();
	const bool bCanSprint = !bIsCrouched && !IsMoveInputIgnored() && StaminaComponent->CanSprint();
	SetSprinting((bWantsToSprint || bGamepadSprint) && HorizontalSpeed > MinSprintVelocity && bOnGround && bCanSprint);
	if (!bIsSprinting)
	{
		return;
	}

	const float EffectiveWalkSpeed = GetModifiedMoveSpeed(WalkSpeed);
	const float SprintSpeedGain = GetModifiedMoveSpeed(SprintSpeed) - EffectiveWalkSpeed;
	// Allow for small velocity fluctuations at walking speed and ramp up the cost as the player accelerates.
	constexpr float DrainStartFraction = 0.04f;
	constexpr float FullDrainFraction = 0.85f;
	const float SpeedGainFraction = SprintSpeedGain > UE_SMALL_NUMBER
		? (HorizontalSpeed - EffectiveWalkSpeed) / SprintSpeedGain
		: 0.f;
	const float DrainScale = FMath::GetMappedRangeValueClamped(
		FVector2f(DrainStartFraction, FullDrainFraction), FVector2f(0.f, 1.f), SpeedGainFraction);
	StaminaComponent->UpdateSprintDrain(DrainScale, DeltaSeconds);
}

void ALCOPlayerCharacter::SetSprinting(bool bNewSprinting)
{
	if (bIsSprinting == bNewSprinting)
	{
		return;
	}

	bIsSprinting = bNewSprinting;

	UpdateMoveSpeed();
	if (!bIsSprinting)
	{
		StaminaComponent->UpdateSprintDrain(0.f, 0.f);
	}

	OnSprintStateChanged.Broadcast(bIsSprinting);

	if (bIsSprinting)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Sprint"));
		OnSprintStarted.Broadcast();
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Walk"));
		OnWalkStarted.Broadcast();
	}
}

void ALCOPlayerCharacter::Interact()
{
	if (QuickSlotComponent->IsUsingGamepadWheel())
	{
		return;
	}

	// 메뉴(아이템, 수첩, 옵션)가 열려 있으면 상호작용 막기
	const ALCOPlayerController* PC = Cast<ALCOPlayerController>(Controller);
	if (PC && (PC->IsInUIMode() || PC->IsActionRestricted()))
	{
		return;
	}

	// 숨어 있으면 바라보는 대상과 상관없이 밖으로 나오기 (옷장 안에서 트레이스가 컴포넌트에 안 닿는 경우 대비)
	if (HidingComponent->IsHiding())
	{
		HidingComponent->ExitHiding();
		return;
	}

	// 상호작용 전에 바라보는 대상의 상태를 기억 (실제로 상태가 바뀌었을 때만 동작 재생)
	const ULCOInteractComponent* Target = InteractionComponent->GetFocusedComponent();
	AActor* TargetActor = Target ? Target->GetOwner() : nullptr;

	const ALCODoor* Door = Cast<ALCODoor>(TargetActor);
	const bool bDoorWasOpen = Door && Door->IsOpen();

	const ALCOFieldItem* FieldItem = Cast<ALCOFieldItem>(TargetActor);
	const bool bItemWasPickedUp = FieldItem && FieldItem->IsPickedUp();

	ALCOContainer* Container = Cast<ALCOContainer>(TargetActor);
	const bool bContainerWasOpen = Container && Container->IsOpen();

	if (!InteractionComponent->TryInteract())
	{
		return;
	}

	// 수납장을 열면 아이템 꺼내기 알림을 구독 (UI에서 아이템을 꺼낼 때마다 줍는 동작)
	if (Container)
	{
		Container->OnItemTakenDelegate.AddUniqueDynamic(this, &ALCOPlayerCharacter::HandleContainerItemTaken);
	}

	// 문이 열리거나 닫혔으면 문 여는 동작
	if (Door && bDoorWasOpen != Door->IsOpen())
	{
		PlayDoorOpenMontage();
	}
	// 아이템을 실제로 주웠으면 줍는 동작 (인벤토리가 꽉 차서 실패하면 재생 안 함)
	else if (FieldItem && !bItemWasPickedUp && FieldItem->IsPickedUp())
	{
		PlayPickupMontage();
	}
	// 닫혀 있던 수납장이 열렸으면 그 수납장 종류에 맞는 여는 동작 (잠겨서 안 열리면 재생 안 함)
	else if (Container && !bContainerWasOpen && Container->IsOpen())
	{
		PlayContainerOpenMontage(Container);
	}
}

void ALCOPlayerCharacter::ToggleView()
{
#if !UE_BUILD_SHIPPING
	// 카메라를 든 동안(뷰파인더)에는 시점 전환 막기
	if (IsActionBlocked() || bCameraEquipped)
	{
		return;
	}

	SetViewMode(ViewMode == ELCOViewMode::FirstPerson ? ELCOViewMode::ThirdPerson : ELCOViewMode::FirstPerson);
#endif
}
// ---------- 카메라 ----------

void ALCOPlayerCharacter::SetViewMode(ELCOViewMode NewMode)
{
	ViewMode = NewMode;
	const bool bFirstPerson = (NewMode == ELCOViewMode::FirstPerson);

	// BP에서 바꾼 카메라 높이 반영
	ApplyCameraHeight();
	SpringArm->TargetArmLength = bFirstPerson ? 0.f : ThirdPersonArmLength;
	SpringArm->SocketOffset = bFirstPerson ? FVector::ZeroVector : ThirdPersonSocketOffset;
	SpringArm->bDoCollisionTest = !bFirstPerson;

	// 3인칭에서만 카메라가 살짝 늦게 따라오도록 (1인칭은 머리에 고정)
	SpringArm->bEnableCameraLag = !bFirstPerson;
	SpringArm->CameraLagSpeed = ThirdPersonCameraLagSpeed;

	// 1인칭: 몸이 카메라 방향으로 즉시 회전
	// 3인칭: 몸이 카메라 방향으로 부드럽게 회전 (배그 방식, 회전 속도는 RotationRate)
	bUseControllerRotationYaw = bFirstPerson;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = !bFirstPerson;

	// 1인칭: 1인칭 메시(팔)만 내 화면에 보이고, 3인칭 메시는 숨김 (그림자는 3인칭 메시가 계속 담당)
	GetMesh()->SetOwnerNoSee(bFirstPerson);
	FirstPersonMesh->SetVisibility(bFirstPerson);
	UpdateAppearanceVisibility(bFirstPerson);

	// 손 카메라를 시점에 맞는 손에 부착
	AttachHeldCamera();
	UpdateFlashlightVisuals();
	UpdateViewfinderVisuals();
	// 1인칭에서는 내 몸 가림 처리 끄기 (그림자가 디더로 깨지는 문제 방지)
	CameraOcclusionComponent->SetSelfOcclusionEnabled(!bFirstPerson);
}

void ALCOPlayerCharacter::UpdateCameraFOV(float DeltaSeconds)
{
	// 평상시 / 달리기 FOV에 이동속도 버프 FOV를 더함 (버프 시작 / 종료 시 MoveSpeedBuffAlpha로 서서히)
	float TargetFOV = (bIsSprinting ? SprintFOV : DefaultFOV) + MoveSpeedBuffFOV * MoveSpeedBuffAlpha;

	// 감각 홀드 중에는 진행도에 따라 줌인 (발동 / 취소되면 진행도가 0이 되어 원래 FOV로 풀림)
	const float SenseZoomAlpha = FMath::InterpEaseInOut(0.f, 1.f, GetSenseHoldProgress(), 2.f);
	TargetFOV -= SenseZoomFOV * SenseZoomAlpha;
	// 카메라 뷰파인더: 들면 서서히 줌인 (카메라 안으로 들어가는 느낌), 내리면 원래대로
	// 손에 든 카메라 쪽으로 다가가는 동안에도 같이 줌인 (빨려 들어가는 느낌)
	// 1인칭으로 손 카메라에 다가가는 연출이 있으면 그 진행도에 맞춰 같이 줌 (위치와 줌이 따로 놀지 않게)
	if (bSyncViewfinderFOVWithZoomIn && bZoomIntoHeldCamera && ViewMode == ELCOViewMode::FirstPerson)
	{
		ViewfinderAlpha = FMath::SmoothStep(0.f, 1.f, ViewfinderZoomInAlpha);
	}
	else
	{
		ViewfinderAlpha = FMath::FInterpTo(ViewfinderAlpha, (bInViewfinder || bEnteringViewfinder) ? 1.f : 0.f, DeltaSeconds, ViewfinderZoomSpeed);
	}
	TargetFOV -= ViewfinderZoomFOV * ViewfinderAlpha;
	// 뷰파인더 안에서 휠 / 십자키로 조절한 줌아웃 (뷰파인더를 나가면 0으로)
	ViewfinderZoomOutAlpha = FMath::FInterpTo(ViewfinderZoomOutAlpha, bInViewfinder ? ViewfinderZoomOutTarget : 0.f,
		DeltaSeconds, ViewfinderZoomOutSpeed);
	TargetFOV += (ViewfinderZoomOutAlpha >= 0.f ? ViewfinderZoomOutMaxFOV : ViewfinderZoomInMaxFOV) * ViewfinderZoomOutAlpha * ViewfinderAlpha;
	
	// 대화 중 살짝 줌인, 끝나면 원래대로
	ConversationAlpha = FMath::FInterpTo(ConversationAlpha, ConversationTarget.IsValid() ? 1.f : 0.f, DeltaSeconds, ConversationTurnSpeed);
	TargetFOV -= ConversationZoomFOV * ConversationAlpha;

	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, TargetFOV, DeltaSeconds, FOVInterpSpeed));
}

void ALCOPlayerCharacter::SetLookSensitivity(float NewSensitivity)
{
	LookSensitivity = FMath::Clamp(NewSensitivity, 0.1f, 5.f);
}

void ALCOPlayerCharacter::SetInvertLookY(bool bInvert)
{
	bInvertLookY = bInvert;
}

// ---------- 스태미나 ----------

void ALCOPlayerCharacter::SetStamina(int32 NewStamina)
{
	StaminaComponent->SetCurrentStamina(NewStamina);
}

void ALCOPlayerCharacter::RestoreStamina(int32 Amount)
{
	StaminaComponent->RestoreStamina(Amount);
}

void ALCOPlayerCharacter::ConsumeStamina(int32 Amount)
{
	StaminaComponent->ConsumeStamina(Amount);
}

void ALCOPlayerCharacter::SetMaxStamina(int32 NewMaxStamina, bool bFillToMax)
{
	StaminaComponent->SetMaxStamina(NewMaxStamina, bFillToMax);
}

int32 ALCOPlayerCharacter::GetCurrentStamina() const
{
	return StaminaComponent->GetCurrentStamina();
}

int32 ALCOPlayerCharacter::GetMaxStamina() const
{
	return StaminaComponent->GetMaxStamina();
}

float ALCOPlayerCharacter::GetStaminaPercent() const
{
	return StaminaComponent->GetStaminaPercent();
}

int32 ALCOPlayerCharacter::GetStaminaPercentInt() const
{
	return StaminaComponent->GetStaminaPercentInt();
}

// ---------- 버프 ----------

void ALCOPlayerCharacter::UpdateMoveSpeed()
{
	GetCharacterMovement()->MaxWalkSpeed = GetModifiedMoveSpeed(bIsSprinting ? SprintSpeed : WalkSpeed);
	GetCharacterMovement()->MaxWalkSpeedCrouched = GetModifiedMoveSpeed(CrouchSpeed);
}

float ALCOPlayerCharacter::GetModifiedMoveSpeed(float BaseSpeed) const
{
	return BaseSpeed * PermanentMoveSpeedMultiplier + MoveSpeedBonus;
}

void ALCOPlayerCharacter::SetPermanentMoveSpeedMultiplier(float Multiplier)
{
	PermanentMoveSpeedMultiplier = FMath::Max(1.0f, Multiplier);
	UpdateMoveSpeed();
}

bool ALCOPlayerCharacter::ApplyMoveSpeedBuff(float Amount, float Duration, FName SourceID)
{
	if (Amount <= 0.f || Duration <= 0.f || !GetWorld()) return false;
	FTimedBuffEntry* Entry = MoveSpeedBuffs.FindByPredicate([SourceID](const FTimedBuffEntry& Buff) { return Buff.SourceID == SourceID; });
	if (Entry) *Entry = {SourceID, Amount, GetWorld()->GetTimeSeconds() + Duration};
	else MoveSpeedBuffs.Add({SourceID, Amount, GetWorld()->GetTimeSeconds() + Duration});
	RefreshTimedBuffs();
	return true;
}

bool ALCOPlayerCharacter::ApplyStaminaRegenBuff(float Multiplier, float Duration, FName SourceID)
{
	if (Multiplier <= 1.f || Duration <= 0.f || !GetWorld() || !StaminaComponent) return false;
	FTimedBuffEntry* Entry = StaminaRegenBuffs.FindByPredicate([SourceID](const FTimedBuffEntry& Buff) { return Buff.SourceID == SourceID; });
	if (Entry) *Entry = {SourceID, Multiplier, GetWorld()->GetTimeSeconds() + Duration};
	else StaminaRegenBuffs.Add({SourceID, Multiplier, GetWorld()->GetTimeSeconds() + Duration});
	RefreshTimedBuffs();
	return true;
}

void ALCOPlayerCharacter::RefreshTimedBuffs()
{
	const double Now = GetWorld()->GetTimeSeconds();
	MoveSpeedBuffs.RemoveAll([Now](const FTimedBuffEntry& Buff) { return Buff.EndTime <= Now; });
	StaminaRegenBuffs.RemoveAll([Now](const FTimedBuffEntry& Buff) { return Buff.EndTime <= Now; });
	float Bonus = 0.f;
	for (const FTimedBuffEntry& Buff : MoveSpeedBuffs) Bonus = FMath::Max(Bonus, Buff.Amount);
	if (MoveSpeedBonus != Bonus)
	{
		MoveSpeedBonus = Bonus;
		UpdateMoveSpeed();
	}
	if (StaminaComponent) StaminaComponent->SetTimedRegenMultiplier(GetStaminaRegenBuffMultiplier());
}

void ALCOPlayerCharacter::EndMoveSpeedBuff()
{
	MoveSpeedBuffs.Reset();
	RefreshTimedBuffs();
}

float ALCOPlayerCharacter::GetBuffRemainingTime(const TArray<FTimedBuffEntry>& Buffs, double Now)
{
	float Amount = 0.f;
	double EndTime = Now;
	for (const FTimedBuffEntry& Buff : Buffs)
	{
		if (Buff.EndTime <= Now) continue;
		if (Buff.Amount > Amount) { Amount = Buff.Amount; EndTime = Buff.EndTime; }
		else if (Buff.Amount == Amount) EndTime = FMath::Max(EndTime, Buff.EndTime);
	}
	return static_cast<float>(EndTime - Now);
}

bool ALCOPlayerCharacter::IsStaminaRegenBuffActive() const
{
	return GetStaminaRegenBuffRemainingTime() > 0.f;
}

float ALCOPlayerCharacter::GetStaminaRegenBuffRemainingTime() const
{
	return GetBuffRemainingTime(StaminaRegenBuffs, GetWorld()->GetTimeSeconds());
}

float ALCOPlayerCharacter::GetStaminaRegenBuffMultiplier() const
{
	float Multiplier = 1.f;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FTimedBuffEntry& Buff : StaminaRegenBuffs)
		if (Buff.EndTime > Now) Multiplier = FMath::Max(Multiplier, Buff.Amount);
	return Multiplier;
}

bool ALCOPlayerCharacter::ApplyMaxStaminaBuff(int32 Amount, float Duration)
{
	if (Amount <= 0 || Duration <= 0.f)
	{
		return false;
	}

	// 버프가 없을 때의 최대치를 기억 (버프 중 다시 사용해도 원래 값 유지)
	if (!IsMaxStaminaBuffActive())
	{
		BaseMaxStamina = StaminaComponent->GetMaxStamina();
	}

	MaxStaminaBonus = Amount;
	StaminaComponent->SetMaxStamina(BaseMaxStamina + MaxStaminaBonus);

	// 늘어난 만큼 바로 채워줌
	StaminaComponent->RestoreStamina(Amount);

	GetWorldTimerManager().SetTimer(MaxStaminaBuffTimer, this, &ALCOPlayerCharacter::EndMaxStaminaBuff, Duration, false);

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] MaxStaminaBuff +%d for %.1fs"), Amount, Duration);
	return true;
}

void ALCOPlayerCharacter::EndMaxStaminaBuff()
{
	MaxStaminaBonus = 0;

	// 원래 최대치로 복구 (현재 스태미나가 더 많으면 최대치에 맞춰 잘림)
	StaminaComponent->SetMaxStamina(BaseMaxStamina);

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] MaxStaminaBuff End"));
}

void ALCOPlayerCharacter::RefreshHairCardsFallback()
{
	static IConsoleVariable* StrandsCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.HairStrands.Strands"));
	const bool bStrandsEnabled = !StrandsCVar || StrandsCVar->GetInt() != 0;
	// strands 켜짐: 원래 외형 고정 단계(AppearanceGroomForcedLOD), 꺼짐: 카드 단계
	const int32 WantedLOD = bStrandsEnabled ? AppearanceGroomForcedLOD : HairCardsFallbackLOD;
	if (WantedLOD == AppliedHairForcedLOD) return;
	AppliedHairForcedLOD = WantedLOD;

	// 그리는 단계만 바꾸면 그 단계 데이터가 안 올라와 있어 안 보임 → 불러오는 단계(Streamed)도 같이 고정
	// (SetupAppearanceMeshes와 같은 LOD 동기화 인터페이스 사용)
	TArray<UActorComponent*> Components;
	GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (!Component || Component->IsA<USkinnedMeshComponent>()) continue;
		if (Component->GetClass()->GetFName() != FName(TEXT("GroomComponent"))) continue;
		if (ILODSyncInterface* LODSync = Cast<ILODSyncInterface>(Component))
		{
			LODSync->SetForceStreamedLOD(WantedLOD);
			LODSync->SetForceRenderedLOD(WantedLOD);
		}
		if (UFunction* SetForcedLOD = Component->FindFunction(FName(TEXT("SetForcedLOD"))))
		{
			struct FSetForcedLODParams { int32 CurrLOD; } Params{ WantedLOD };
			Component->ProcessEvent(SetForcedLOD, &Params);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Hair forced LOD = %d (strands %s)"), WantedLOD, bStrandsEnabled ? TEXT("on") : TEXT("off"));
}

bool ALCOPlayerCharacter::HasTimedBuffFromSource(FName SourceID) const
{
	const UWorld* World = GetWorld();
	if (!World || SourceID.IsNone()) return false;
	const double Now = World->GetTimeSeconds();
	auto IsActiveFromSource = [SourceID, Now](const FTimedBuffEntry& Buff) { return Buff.SourceID == SourceID && Buff.EndTime > Now; };
	return MoveSpeedBuffs.ContainsByPredicate(IsActiveFromSource) || StaminaRegenBuffs.ContainsByPredicate(IsActiveFromSource);
}

bool ALCOPlayerCharacter::IsMoveSpeedBuffActive() const
{
	return GetMoveSpeedBuffRemainingTime() > 0.f;
}

bool ALCOPlayerCharacter::IsMaxStaminaBuffActive() const
{
	return GetWorldTimerManager().IsTimerActive(MaxStaminaBuffTimer);
}

float ALCOPlayerCharacter::GetMoveSpeedBuffRemainingTime() const
{
	return GetBuffRemainingTime(MoveSpeedBuffs, GetWorld()->GetTimeSeconds());
}

float ALCOPlayerCharacter::GetMaxStaminaBuffRemainingTime() const
{
	return FMath::Max(0.f, GetWorldTimerManager().GetTimerRemaining(MaxStaminaBuffTimer));
}

int32 ALCOPlayerCharacter::GetBaseMaxStamina() const
{
	// 최대 스태미나 버프 중이면 버프 적용 전 최대치
	return IsMaxStaminaBuffActive() ? BaseMaxStamina : StaminaComponent->GetMaxStamina();
}

bool ALCOPlayerCharacter::IsMovingAtSprintSpeed() const
{
	constexpr float SpeedTolerance = 5.f;
	return bIsSprinting && GetVelocity().Size2D() > GetModifiedMoveSpeed(WalkSpeed) + SpeedTolerance;
}

void ALCOPlayerCharacter::UpdateBuffEffects(float DeltaSeconds)
{
	RefreshTimedBuffs();
	const float BlendSpeed = 1.f / BuffEffectBlendTime;

	// 달리다 멈추면 바로 끄지 않고 짧게 사라지게
	constexpr float SprintStopFadeOutTime = 0.4f;
	const float NewMoveSpeedAlpha = IsMovingAtSprintSpeed()
		? FMath::FInterpConstantTo(MoveSpeedBuffAlpha, IsMoveSpeedBuffActive() ? 1.f : 0.f, DeltaSeconds, BlendSpeed)
		: FMath::FInterpConstantTo(MoveSpeedBuffAlpha, 0.f, DeltaSeconds, 1.f / SprintStopFadeOutTime);
	if (NewMoveSpeedAlpha != MoveSpeedBuffAlpha)
	{
		MoveSpeedBuffAlpha = NewMoveSpeedAlpha;
		ApplyBuffPostProcess(MoveSpeedBuffPostProcessMID, MoveSpeedBuffAlpha * MoveSpeedBuffPostProcessIntensity);
	}

	const float NewMaxStaminaAlpha = FMath::FInterpConstantTo(MaxStaminaBuffAlpha, IsStaminaRegenBuffActive() ? 1.f : 0.f, DeltaSeconds, BlendSpeed);
	if (NewMaxStaminaAlpha != MaxStaminaBuffAlpha)
	{
		MaxStaminaBuffAlpha = NewMaxStaminaAlpha;
	}
}

UMaterialInstanceDynamic* ALCOPlayerCharacter::CreateBuffPostProcess(UMaterialInterface* Material)
{
	if (!Material)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, this);
	MID->SetScalarParameterValue(BuffPostProcessIntensityParam, 0.f);

	// 버프가 없을 때는 꺼 둠 (Weight 0이면 렌더링에서 제외)
	Camera->PostProcessSettings.AddBlendable(MID, 0.f);
	return MID;
}

void ALCOPlayerCharacter::ApplyBuffPostProcess(UMaterialInstanceDynamic* MID, float Intensity)
{
	if (!MID)
	{
		return;
	}

	// 강도는 머티리얼 파라미터로 조절 (블렌더블이 하나뿐이면 Weight로는 강도가 바뀌지 않음)
	MID->SetScalarParameterValue(BuffPostProcessIntensityParam, Intensity);

	// 강도 0이면 블렌더블을 꺼서 머티리얼 연산 생략
	for (FWeightedBlendable& Blendable : Camera->PostProcessSettings.WeightedBlendables.Array)
	{
		if (Blendable.Object == MID)
		{
			Blendable.Weight = Intensity > 0.f ? 1.f : 0.f;
			break;
		}
	}
}

// ---------- 카메라 촬영 ----------

void ALCOPlayerCharacter::TakePhoto()
{
	// 메뉴가 열려 있거나 숨어 있으면 막기
	if (IsActionBlocked())
	{
		return;
	}

	// 카메라를 들고 있을 때만 촬영 (맨손 촬영 방지)
	if (!bCameraEquipped)
	{
		return;
	}

	if (!CameraCaptureComponent->Capture())
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Capture failed (대상 없음 / 필름 없음 / 이미 촬영)"));
	}
}

void ALCOPlayerCharacter::HandleCameraEquipChanged(bool bEquipped)
{
	bCameraEquipped = bEquipped;
	HeldCameraMesh->SetVisibility(bEquipped);
	UpdateHeldCameraShadow();

	// 뷰파인더는 눈에 대는 화면이라 1인칭으로 들어가고, 내리면 원래 시점으로 복귀
	if (bEquipped)
	{
		ViewModeBeforeCamera = ViewMode;
		if (ViewMode != ELCOViewMode::FirstPerson)
		{
			SetViewMode(ELCOViewMode::FirstPerson);
		}
	}
	else if (ViewMode != ViewModeBeforeCamera)
	{
		SetViewMode(ViewModeBeforeCamera);
	}

	// 먼저 카메라를 눈앞으로 드는 동작을 보여주고, 다 들면 뷰파인더로 들어감. 내릴 때는 바로 나옴
	GetWorldTimerManager().ClearTimer(ViewfinderTimerHandle);
	if (bEquipped && CameraRaiseTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(ViewfinderTimerHandle, this, &ALCOPlayerCharacter::EnterViewfinder, CameraRaiseTime, false);
	}
	else if (bEquipped)
	{
		EnterViewfinder();
	}
	else
	{
		// 뷰파인더 화면에서 내리면 짧게 검은 화면에서 밝아지게 (UI가 갑자기 사라지는 걸 가림)
		// 다가가는 도중 어두워지던 중이면 그것도 같이 풀어줌
		if ((bInViewfinder || bViewfinderDipStarted) && ViewfinderExitFadeTime > 0.f)
		{
			const APlayerController* PC = Cast<APlayerController>(GetController());
			if (PC && PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, ViewfinderExitFadeTime, FLinearColor::Black);
			}
		}
		else if (bViewfinderDipStarted)
		{
			const APlayerController* PC = Cast<APlayerController>(GetController());
			if (PC && PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StopCameraFade();
			}
		}
		bViewfinderDipStarted = false;

		// 다가가는 연출 도중에 내려도 바로 멈추고 원래 눈 위치로 빠짐
		bEnteringViewfinder = false;
		SetInViewfinder(false);
	}

	UpdateViewfinderVisuals();
	UpdateFlashlightVisuals();

	if (UAnimMontage* Montage = bEquipped ? CameraEquipMontage : CameraUnequipMontage)
	{
		PlayAnimMontage(Montage);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Camera %s"), bEquipped ? TEXT("Equipped") : TEXT("Unequipped"));
}

void ALCOPlayerCharacter::HandleUVLightChanged(bool bOn)
{
	bUVLightOn = bOn;
	UpdateFlashlightVisuals();
}

void ALCOPlayerCharacter::HandlePhotoCaptured(FName CaptureID, UTexture2D* PhotoImage, FText PhotoTitle, FText PhotoDescription)
{
	PlayCameraShootMontage();
}

void ALCOPlayerCharacter::HandleCaptureFailed(ELCOCameraCaptureResult Result)
{
	// 셔터는 눌렀는데 대상이 없거나 이미 찍은 경우도 찍는 동작은 보여줌 (대기 시간 / 오류는 제외)
	if (Result == ELCOCameraCaptureResult::NoTarget || Result == ELCOCameraCaptureResult::AlreadyCaptured)
	{
		PlayCameraShootMontage();
	}
}

void ALCOPlayerCharacter::PlayCameraShootMontage()
{
	if (!bCameraEquipped || !CameraShootMontage)
	{
		return;
	}

	// 연타해도 처음부터 다시 재생되지 않게
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && AnimInstance->Montage_IsPlaying(CameraShootMontage))
	{
		return;
	}

	PlayAnimMontage(CameraShootMontage);
}

void ALCOPlayerCharacter::PlayDoorOpenMontage()
{
	if (!DoorOpenMontage || bCameraEquipped)
	{
		return;
	}
	PlayAnimMontage(DoorOpenMontage);
}

void ALCOPlayerCharacter::PlayPickupMontage()
{
	// 카메라를 들고 있을 때는 재생 안 함
	if (bCameraEquipped)
	{
		return;
	}

	UAnimMontage* Montage = (bIsCrouched && CrouchPickupMontage) ? CrouchPickupMontage.Get() : PickupMontage.Get();
	if (Montage)
	{
		PlayAnimMontage(Montage);
	}
}
void ALCOPlayerCharacter::HandleContainerItemTaken(ALCOContainer* Container, AActor* Interactor, FName ItemID, int32 Quantity)
{
	// 내가 꺼낸 것만 (다른 대상이 꺼낸 알림은 무시)
	if (Interactor != this)
	{
		return;
	}

	// 이 수납장 전용 꺼내는 몽타주가 있으면 그걸 재생
	UAnimMontage* TakeMontage = (Container && !bCameraEquipped) ? FindContainerMontage(ContainerTakeMontages, Container) : nullptr;
	if (TakeMontage)
	{
		PlayAnimMontage(TakeMontage);
		return;
	}

	// 없으면 일반 줍기 (앉아 있으면 앉아서 줍는 몽타주)
	PlayPickupMontage();
}

void ALCOPlayerCharacter::PlayContainerOpenMontage(ALCOContainer* Container)
{
	if (!Container || bCameraEquipped)
	{
		return;
	}

	// 닫힐 때 닫는 동작을 재생하려고 기억
	OpenedContainer = Container;

	// 이 수납장 BP를 목록에서 찾음 (없으면 부모 BP 쪽으로 올라가며 찾음)
	for (UClass* Class = Container->GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (const TObjectPtr<UAnimMontage>* Found = ContainerOpenMontages.Find(Class))
		{
			// 앉아서 여는 수납장이면 실제로 웅크리기 (닫는 동작이 끝날 때까지 앉은 자세 유지)
			if (CrouchOnOpenContainers.Contains(Class) && !bIsCrouched)
			{
				Crouch();
				bCrouchedForContainer = true;
			}

			// 전신 루팅 동작 시작: 1인칭에서는 보정 릭을 끄고 카메라가 숙인 머리를 따라가게 (UpdateContainerFocus)
			bLootingContainer = true;

			if (*Found)
			{
				PlayAnimMontage(*Found);
			}
			return;
		}
	}
}

void ALCOPlayerCharacter::UpdateContainerCrouch()
{
	// 내가 연 수납장이 없으면 할 일 없음
	ALCOContainer* Container = OpenedContainer.Get();
	if (!Container)
	{
		return;
	}
	// 아직 열려 있으면 (UI 보는 중) 다른 동작이 없을 때 찾는 동작 재생
	// (여는 / 꺼내는 동작이 끝나서 빠지기 시작하면 바로 이어서 재생)
	if (Container->IsOpen())
	{
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && !AnimInstance->GetCurrentActiveMontage() && !bCameraEquipped)
		{
			if (UAnimMontage* SearchMontage = FindContainerMontage(ContainerSearchMontages, Container))
			{
				PlayAnimMontage(SearchMontage);
			}
		}
		return;
	}

	// 닫힘 → 찾는 동작 멈추고 닫는 동작 재생
	OpenedContainer.Reset();

	if (UAnimMontage* SearchMontage = FindContainerMontage(ContainerSearchMontages, Container))
	{
		StopAnimMontage(SearchMontage);
	}

	UAnimMontage* CloseMontage = bCameraEquipped ? nullptr : FindContainerMontage(ContainerCloseMontages, Container);
	if (CloseMontage && PlayAnimMontage(CloseMontage) > 0.f)
	{
		// 닫는 동작이 끝난 뒤에 일어서기 / 1인칭 복귀
		if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
		{
			FOnMontageEnded EndDelegate;
			EndDelegate.BindUObject(this, &ALCOPlayerCharacter::HandleContainerCloseMontageEnded);
			AnimInstance->Montage_SetEndDelegate(EndDelegate, CloseMontage);
			return;
		}
	}

	// 닫는 동작이 없으면 바로 정리
	EndContainerLooting();
}

UAnimMontage* ALCOPlayerCharacter::FindContainerMontage(const TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>>& Montages, const ALCOContainer* Container) const
{
	if (!Container)
	{
		return nullptr;
	}

	for (UClass* Class = Container->GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (const TObjectPtr<UAnimMontage>* Found = Montages.Find(Class))
		{
			return *Found;
		}
	}
	return nullptr;
}

void ALCOPlayerCharacter::HandleContainerCloseMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	// 끝까지 재생됐든 다른 몽타주에 끊겼든 루팅 정리
	EndContainerLooting();
}

void ALCOPlayerCharacter::EndContainerLooting()
{
	// 루팅 동작 끝 → 1인칭 몸 따라가기 해제 (UpdateContainerFocus에서 부드럽게 원래대로)
	bLootingContainer = false;

	// 수납장 때문에 웅크렸으면 일어서기 (위가 막혀 있으면 엔진이 알아서 일어설 수 있을 때 일어섬)
	if (bCrouchedForContainer)
	{
		bCrouchedForContainer = false;
		UnCrouch();
	}
}

void ALCOPlayerCharacter::UpdateContainerFocus(float DeltaSeconds)
{
	// 내가 연 수납장이 열려 있을 때만 시점 돌리기
	const ALCOContainer* Container = OpenedContainer.Get();
	if (!bFocusOnOpenContainer || !Controller || !Container || !Container->IsOpen())
	{
		return;
	}

	// 바라볼 위치: 수납장 충돌 크기의 중심 (+ 높이 보정)
	FVector Origin;
	FVector Extent;
	Container->GetActorBounds(true, Origin, Extent);
	const FVector FocusLocation = Origin + FVector(0.f, 0.f, ContainerFocusHeightOffset);

	// 카메라에서 수납장을 바라보는 방향으로 천천히 회전 (대화 시점 고정과 같은 방식)
	const FRotator DesiredRotation = (FocusLocation - Camera->GetComponentLocation()).Rotation();
	const FRotator NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), DesiredRotation, DeltaSeconds, ContainerFocusTurnSpeed);
	Controller->SetControlRotation(NewRotation);
}
// ---------- 웅크리기 ----------

void ALCOPlayerCharacter::CrouchPressed()
{
	// 메뉴가 열려 있거나 숨어 있으면 막기
	if (IsActionBlocked())
	{
		return;
	}

	// 줍는 동작 중이면 바로 바꾸지 않고 기억해 뒀다가 줍기가 끝나면 적용
	// (앉아서 줍는 도중 일어서면 몽타주 자세와 섞여 팔이 만세하듯 올라가는 문제 방지. 한 번 더 누르면 취소)
	// [2026-12-15] 줍는 동작을 끊고 바로 적용 (bCancelPickupOnCrouchInput = false면 아래 예전 방식)
	if (bCancelPickupOnCrouchInput && IsPlayingPickupMontage())
	{
		StopPickupMontage();
		bHasPendingCrouch = false;
	}
	if (IsPlayingPickupMontage())
	{
		const bool bCurrentTarget = bHasPendingCrouch ? bPendingCrouchState : GetCharacterMovement()->bWantsToCrouch;
		const bool bNewTarget = bToggleCrouch ? !bCurrentTarget : true;
		bHasPendingCrouch = (bNewTarget != GetCharacterMovement()->bWantsToCrouch);
		bPendingCrouchState = bNewTarget;
		return;
	}

	// 연타 방지: 바로 전에 눌렀으면 무시 (앉았다 일어났다가 촐싹거리지 않게)
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Now - LastCrouchToggleTime < CrouchToggleCooldown)
	{
		return;
	}
	LastCrouchToggleTime = Now;

	// 토글: 웅크리려는 중이면 일어서기, 아니면 웅크리기
	// (bWantsToCrouch 기준이라 천장에 막혀 못 일어서는 중에 누르면 다시 웅크림으로 취소됨)
	if (bToggleCrouch && GetCharacterMovement()->bWantsToCrouch)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void ALCOPlayerCharacter::CrouchReleased()
{
	// 누르고 있는 동안만 웅크리는 방식일 때만 뗄 때 일어섬
	if (!bToggleCrouch)
	{
		// [2026-12-15] 줍는 동작을 끊고 바로 일어섬 (끄면 아래 예전 방식)
		if (bCancelPickupOnCrouchInput && IsPlayingPickupMontage())
		{
			StopPickupMontage();
		}
		// 줍는 중이면 줍기가 끝난 뒤 일어섬
		if (IsPlayingPickupMontage())
		{
			bHasPendingCrouch = GetCharacterMovement()->bWantsToCrouch;
			bPendingCrouchState = false;
			return;
		}
		bHasPendingCrouch = false;
		UnCrouch();
	}
}

void ALCOPlayerCharacter::StopPickupMontage()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!AnimInstance)
	{
		return;
	}
	for (UAnimMontage* Montage : { PickupMontage.Get(), CrouchPickupMontage.Get() })
	{
		if (Montage && AnimInstance->Montage_IsPlaying(Montage))
		{
			AnimInstance->Montage_Stop(PickupCancelBlendOutTime, Montage);
		}
	}
}

bool ALCOPlayerCharacter::IsPlayingPickupMontage() const
{
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!AnimInstance)
	{
		return false;
	}

	for (UAnimMontage* Montage : { PickupMontage.Get(), CrouchPickupMontage.Get() })
	{
		const FAnimMontageInstance* Instance = Montage ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
		if (Instance && !Instance->IsStopped())
		{
			return true;
		}
	}
	return false;
}

void ALCOPlayerCharacter::UpdateMeshWallPush(float DeltaSeconds)
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	UWorld* World = GetWorld();
	if (!MeshComponent || !World)
	{
		return;
	}

	const FTransform ActorTransform = GetActorTransform();
	const FVector AppliedWorld = ActorTransform.TransformVectorNoScale(AppliedMeshWallPush);

	// 밀어내야 할 양: 캡슐 중심(뼈 높이)에서 각 뼈까지 수평으로 선을 그어, 벽에 막히면 벽 앞(여유만큼)까지 당김
	// 뼈 위치는 이미 밀어낸 양을 빼서 원래 위치 기준으로 계산 (매 프레임 새로 계산해서 흔들리지 않음)
	FVector TargetWorld = FVector::ZeroVector;
	if (bPushMeshFromWallsWhileCrouched && bIsCrouched)
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LCOMeshWallPush), false, this);
		const FVector Center = GetActorLocation();
		for (const FName& Bone : WallPushBones)
		{
			if (!MeshComponent->DoesSocketExist(Bone))
			{
				continue;
			}

			const FVector BoneLocation = MeshComponent->GetSocketLocation(Bone) - AppliedWorld;
			const FVector Start(Center.X, Center.Y, BoneLocation.Z);
			const FVector Direction = (BoneLocation - Start).GetSafeNormal2D();
			if (Direction.IsNearlyZero())
			{
				continue;
			}

			const FVector End = BoneLocation + Direction * WallPushBoneMargin;
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, QueryParams) || Hit.ImpactNormal.Z > 0.7f)
			{
				continue;
			}

			// 바닥은 무시, 벽까지 들어간 만큼 반대로
			FVector Push = Hit.Location - End;
			Push.Z = 0.f;
			if (Push.SizeSquared() > TargetWorld.SizeSquared())
			{
				TargetWorld = Push;
			}
		}
		TargetWorld = TargetWorld.GetClampedToMaxSize(WallPushMaxDistance);
	}

	if (TargetWorld.IsNearlyZero() && AppliedMeshWallPush.IsNearlyZero(0.01f))
	{
		return;
	}

	// 부드럽게 옮김 (앞뒤 / 좌우만 바꿈. 위아래는 웅크리기 처리가 메시 높이를 직접 정해서 건드리지 않음)
	const FVector NewWorld = FMath::VInterpTo(AppliedWorld, TargetWorld, DeltaSeconds, WallPushInterpSpeed);
	FVector NewLocal = ActorTransform.InverseTransformVectorNoScale(NewWorld);
	NewLocal.Z = 0.f;
	if (NewLocal.IsNearlyZero(0.01f) && TargetWorld.IsNearlyZero())
	{
		NewLocal = FVector::ZeroVector;
	}

	MeshComponent->SetRelativeLocation(MeshComponent->GetRelativeLocation() - AppliedMeshWallPush + NewLocal);
	AppliedMeshWallPush = NewLocal;
}

void ALCOPlayerCharacter::UpdatePendingCrouch()
{
	if (!bHasPendingCrouch || IsPlayingPickupMontage())
	{
		return;
	}

	// 줍기가 끝남(빠지기 시작) → 눌러 둔 대로 웅크리기 / 일어서기
	bHasPendingCrouch = false;
	LastCrouchToggleTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (IsActionBlocked())
	{
		return;
	}

	if (bPendingCrouchState)
	{
		Crouch();
	}
	else
	{
		UnCrouch();
	}
}

void ALCOPlayerCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// 캡슐이 줄면서 중심이 아래로 내려가므로, 카메라가 뚝 떨어지지 않게 보정 → 이후 Tick에서 부드럽게 내려감
	CurrentCameraHeight += ScaledHalfHeightAdjust;
	ApplyCameraHeight();
	LastCrouchChangeTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	// 웅크린 동안은 가속 / 감속을 느리게 (방향 전환 시 옆걸음 애니메이션이 촐싹거리지 않게)
	if (CrouchMaxAcceleration > 0.f)
	{
		GetCharacterMovement()->MaxAcceleration = CrouchMaxAcceleration;
	}
	if (CrouchBrakingDeceleration > 0.f)
	{
		GetCharacterMovement()->BrakingDecelerationWalking = CrouchBrakingDeceleration;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Crouch"));
	OnCrouchStateChanged.Broadcast(true);
}

void ALCOPlayerCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// 캡슐이 커지면서 중심이 위로 올라가므로, 카메라가 뚝 튀지 않게 보정 → 이후 Tick에서 부드럽게 올라감
	CurrentCameraHeight -= ScaledHalfHeightAdjust;
	ApplyCameraHeight();
	LastCrouchChangeTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	// 서 있을 때 가속 / 감속으로 복구 (BeginPlay 전에 불리는 경우 대비해 0이면 건드리지 않음)
	if (StandingMaxAcceleration > 0.f)
	{
		GetCharacterMovement()->MaxAcceleration = StandingMaxAcceleration;
	}
	if (StandingBrakingDeceleration > 0.f)
	{
		GetCharacterMovement()->BrakingDecelerationWalking = StandingBrakingDeceleration;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] UnCrouch"));
	OnCrouchStateChanged.Broadcast(false);
}

void ALCOPlayerCharacter::UpdateCameraHeight(float DeltaSeconds)
{
	// 1인칭 몸 따라가기 진행도 (웅크림 / 수납장 루팅 중 1, 아니면 0. 3인칭에서는 쓰지 않음)
	const bool bFollowBody = ViewMode == ELCOViewMode::FirstPerson && (bLootingContainer || (bFollowBodyWhileCrouched && bIsCrouched));
	BodyFollowAlpha = FMath::FInterpTo(BodyFollowAlpha, bFollowBody ? 1.f : 0.f, DeltaSeconds, BodyFollowBlendSpeed);

	float TargetHeight = bIsCrouched ? CrouchedCameraPivotHeight : CameraPivotHeight;

	// 1인칭: 애니메이션 머리 뼈 높이를 따라감 (앉아도 눈이 실제 머리에 있어서 손 / 다리가 코앞에 오지 않음)
	// 단, 헤드밥이 꺼져 있고(설정 > 화면 흔들림 끔) 웅크림·루팅 중이 아니면 고정 눈높이(위 CameraPivotHeight)를 그대로 씀
	// → 걷기 애니메이션의 머리 위아래 움직임이 카메라에 실리지 않음. 켜기/끄기·웅크림 전환은 아래 FInterpTo로 부드럽게 이어짐
	if (bFirstPersonFollowHead && ViewMode == ELCOViewMode::FirstPerson && GetMesh()->DoesSocketExist(FirstPersonHeadBone))
	{
		const FVector HeadLocation = GetMesh()->GetSocketLocation(FirstPersonHeadBone);
		if (bHeadBobEnabled || bFollowBody)
		{
			TargetHeight = (HeadLocation - GetActorLocation()).Z + FirstPersonEyeOffset;
		}

		// 몸 따라가기용 머리 앞뒤 / 좌우 위치 (몸 기준). 애니메이션이 바뀔 때 머리가 휙 넘어가도 카메라가 튀지 않게 부드럽게 따라감
		// 좌우는 기본으로 따라가지 않음 (웅크려 A / D를 번갈아 누르면 좌우로 크게 흔들려서)
		const FVector HeadLocal = GetActorTransform().InverseTransformPosition(HeadLocation);
		const FVector TargetHeadOffset(HeadLocal.X, bBodyFollowSideways ? HeadLocal.Y : 0.f, 0.f);
		// [2026-12-15] 웅크림(루팅 제외)은 더 천천히 따라감 (수정 전: 항상 BodyFollowHeadInterpSpeed)
		const float HeadFollowSpeed = (bIsCrouched && !bLootingContainer) ? CrouchBodyFollowHeadInterpSpeed : BodyFollowHeadInterpSpeed;
		SmoothedHeadOffset = bHeadOffsetInitialized
			? FMath::VInterpTo(SmoothedHeadOffset, TargetHeadOffset, DeltaSeconds, HeadFollowSpeed)
			: TargetHeadOffset;
		bHeadOffsetInitialized = true;
	}

	// 화면 흔들림 끔 + 웅크림(루팅 아님): 머리 높이를 아주 느리게 따라감 → 웅크려 걸을 때의 짧은 위아래 흔들림은 걸러지고,
	// 크게 차이 나면(웅크리기 시작 등) 평소 속도로 따라가서 눈이 몸 안으로 들어가지 않음. 루팅 중·흔들림 켬은 지금처럼
	float HeightInterpSpeed = CameraHeightInterpSpeed;
	// [2026-12-15] 앉기 / 일어서기 직후에는 더 천천히 (가볍고 빠르게 툭 내려가는 느낌 완화)
	if (GetWorld() && GetWorld()->GetTimeSeconds() - LastCrouchChangeTime < CrouchTransitionTime && !bLootingContainer)
	{
		HeightInterpSpeed = FMath::Min(HeightInterpSpeed, CrouchCameraHeightInterpSpeed);
	}
	if (!bHeadBobEnabled && bFollowBody && bIsCrouched && !bLootingContainer
		&& FMath::Abs(TargetHeight - CurrentCameraHeight) < StableCrouchEyeFastFollowDistance)
	{
		HeightInterpSpeed = FMath::Min(StableCrouchEyeInterpSpeed, CameraHeightInterpSpeed);
	}

	CurrentCameraHeight = FMath::FInterpTo(CurrentCameraHeight, TargetHeight, DeltaSeconds, HeightInterpSpeed);

	// [2026-12-15] 앉기 / 일어서기 직후 살짝 더 내려갔다 돌아옴 (무게감). 연타하면 마지막 전환 기준으로 다시 시작
	CrouchDipOffset = 0.f;
	if (GetWorld() && CrouchCameraDip > 0.f && !bLootingContainer)
	{
		const float T = (GetWorld()->GetTimeSeconds() - LastCrouchChangeTime) / CrouchCameraDipTime;
		if (T >= 0.f && T < 1.f)
		{
			CrouchDipOffset = -CrouchCameraDip * FMath::Sin(PI * T) * (1.f - T);
		}
	}
	ApplyCameraHeight();
}

void ALCOPlayerCharacter::ApplyCameraHeight()
{
	// 1인칭은 눈 위치를 살짝 앞으로 (몸 방향 기준이라 아래를 봐도 그대로)
	const bool bIsFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);
	const float DipOffset = bIsFirstPerson ? CrouchDipOffset : 0.f;
	// [2026-12-15] 아래를 볼수록 눈을 살짝 앞으로 (시선 pitch 0 → -80도에서 0 → LookDownForwardOffset)
	float LookDownPush = 0.f;
	if (bIsFirstPerson && LookDownForwardOffset > 0.f && Controller)
	{
		const float Pitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
		LookDownPush = LookDownForwardOffset * FMath::Clamp(-Pitch / 80.f, 0.f, 1.f);
	}
	FVector CameraLocation(bIsFirstPerson ? FirstPersonCameraForwardOffset + LookDownPush : 0.f, 0.f, CurrentCameraHeight + DipOffset);

	// 1인칭 몸 따라가기 (웅크림 / 수납장 루팅 중): 몸을 숙이는 동작을 따라 눈을 실제 머리의 앞뒤 / 좌우 위치로 옮김
	// (안 옮기면 카메라가 숙인 머리 뒤에 남아서 내 어깨 / 몸 안쪽이 보임)
	// (머리 위치는 UpdateCameraHeight에서 부드럽게 계산해 둔 값 사용)
	if (bIsFirstPerson && BodyFollowAlpha > KINDA_SMALL_NUMBER && bHeadOffsetInitialized)
	{
		// [2026-12-15] 웅크림(루팅 제외)은 앞뒤 이동을 CrouchBodyFollowForwardScale만큼만 (수정 전: 항상 그대로 = 1)
		const float ForwardScale = bLootingContainer ? 1.f : CrouchBodyFollowForwardScale;
		const FVector HeadCameraLocation(SmoothedHeadOffset.X * ForwardScale + FirstPersonCameraForwardOffset + LookDownPush, SmoothedHeadOffset.Y, CurrentCameraHeight + DipOffset);
		CameraLocation = FMath::Lerp(CameraLocation, HeadCameraLocation, BodyFollowAlpha);
	}

	// 1인칭 눈이 벽 안으로 들어가지 않게: 캡슐 중심(같은 높이)에서 눈 위치까지 구를 밀어 보고, 막히면 그 앞에서 멈춤
	// (웅크려 몸을 숙이면 머리가 캡슐 밖으로 나가서 벽에 붙으면 벽 너머가 보였음)
	UWorld* World = GetWorld();
	if (bIsFirstPerson && FirstPersonCameraWallProbeRadius > 0.f && World)
	{
		const FTransform ActorTransform = GetActorTransform();
		const FVector ProbeStart = ActorTransform.TransformPosition(FVector(0.f, 0.f, CameraLocation.Z));
		const FVector ProbeEnd = ActorTransform.TransformPosition(CameraLocation);
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LCOFirstPersonCameraWall), false, this);
		FHitResult Hit;
		if (World->SweepSingleByChannel(Hit, ProbeStart, ProbeEnd, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(FirstPersonCameraWallProbeRadius), QueryParams))
		{
			CameraLocation = ActorTransform.InverseTransformPosition(Hit.Location);
		}
	}

	SpringArm->SetRelativeLocation(CameraLocation);
}

// ---------- 외형 (메타휴먼 등) ----------

bool ALCOPlayerCharacter::HasAppearanceMesh() const
{
	return AppearanceBody && AppearanceBody->GetSkeletalMeshAsset() != nullptr;
}

void ALCOPlayerCharacter::SetupAppearanceMeshes()
{
	// 외형 몸이 비어 있으면 기존 Manny를 그대로 보여줌
	if (!HasAppearanceMesh())
	{
		return;
	}

	USkeletalMeshComponent* SourceMesh = GetMesh();

	// 원래 메시(Manny)는 화면 / 그림자에서 숨기고, 애니메이션은 계속 계산
	// (외형 메시 / 1인칭 메시 / 손 소켓 / 카메라 머리 따라가기가 전부 이 메시의 동작을 씀)
	SourceMesh->SetVisibility(false);
	SourceMesh->bCastHiddenShadow = false;
	SourceMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// 몸 / 옷: 원래 메시의 동작을 뼈 이름 기준으로 그대로 따라감
	AppearanceBody->SetLeaderPoseComponent(SourceMesh);
	if (AppearanceOutfit->GetSkeletalMeshAsset())
	{
		AppearanceOutfit->SetLeaderPoseComponent(SourceMesh);
	}

	// 얼굴: ABP_Face 같은 애니메이션 BP가 있으면 그걸 사용 (붙어 있는 원래 메시에서 머리 / 목 자세를 복사하고 표정 재생)
	// 없으면 몸과 같이 원래 메시 동작만 따라감
	if (AppearanceFace->GetSkeletalMeshAsset())
	{
		const bool bHasFaceAnim = AppearanceFace->GetAnimationMode() == EAnimationMode::AnimationBlueprint && AppearanceFace->GetAnimClass();
		if (!bHasFaceAnim)
		{
			AppearanceFace->SetLeaderPoseComponent(SourceMesh);
		}
	}

	// 머리카락 / 눈썹 등(Groom)의 디테일 단계 고정
	// (Groom 플러그인 모듈 없이 쓰려고 엔진의 LOD 동기화 인터페이스로 호출, 스켈레탈 메시는 제외)
	for (USkeletalMeshComponent* AppearanceRoot : { AppearanceFace.Get(), AppearanceBody.Get() })
	{
		TArray<USceneComponent*> AttachedComponents;
		AppearanceRoot->GetChildrenComponents(true, AttachedComponents);
		for (USceneComponent* Attached : AttachedComponents)
		{
			if (Attached->IsA<USkinnedMeshComponent>())
			{
				continue;
			}
			if (ILODSyncInterface* LODSync = Cast<ILODSyncInterface>(Attached))
			{
				LODSync->SetForceStreamedLOD(AppearanceGroomForcedLOD);
				LODSync->SetForceRenderedLOD(AppearanceGroomForcedLOD);
			}
		}
	}

	// 1인칭: 1인칭 메시(Manny)도 동작 계산용으로만 쓰고 숨김, 대신 같은 외형 몸 / 옷이 그 동작을 따라감
	// (보이고 숨기는 건 시점에 따라 UpdateAppearanceVisibility에서 처리)
	FirstPersonMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	FirstPersonMesh->SetVisibility(false);
	SetupFirstPersonAppearance(FirstPersonAppearanceBody, AppearanceBody);
	SetupFirstPersonAppearance(FirstPersonAppearanceOutfit, AppearanceOutfit);
}

void ALCOPlayerCharacter::SetupFirstPersonAppearance(USkeletalMeshComponent* Target, USkeletalMeshComponent* Source)
{
	// 원본이 비어 있으면 1인칭도 비움
	USkeletalMesh* SourceAsset = Source->GetSkeletalMeshAsset();
	if (!SourceAsset)
	{
		Target->SetSkeletalMeshAsset(nullptr);
		Target->SetVisibility(false);
		return;
	}

	// 같은 메시 / 같은 재질 (BP에서 재질을 바꿨으면 그것도 같이)
	Target->SetSkeletalMeshAsset(SourceAsset);
	for (int32 MaterialIndex = 0; MaterialIndex < Source->GetNumMaterials(); ++MaterialIndex)
	{
		Target->SetMaterial(MaterialIndex, Source->GetMaterial(MaterialIndex));
	}

	// 1인칭 메시 동작을 따라감 (1인칭 메시에서 숨긴 뼈도 그대로 숨겨짐)
	Target->SetLeaderPoseComponent(FirstPersonMesh);
	Target->SetVisibility(false);
}

void ALCOPlayerCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 에디터 뷰포트 / 레벨에 배치했을 때도 외형이 원래 메시와 겹쳐 보이지 않게
	SetupAppearanceMeshes();
}

void ALCOPlayerCharacter::UpdateAppearanceVisibility(bool bFirstPerson)
{
	if (!HasAppearanceMesh())
	{
		return;
	}

	// 외형 메시와 그 아래 붙은 것(머리카락 등 Groom 포함) 전부
	TArray<USceneComponent*> AppearanceComponents = { AppearanceBody, AppearanceFace, AppearanceOutfit };
	for (USceneComponent* Root : TArray<USceneComponent*>(AppearanceComponents))
	{
		TArray<USceneComponent*> AttachedComponents;
		Root->GetChildrenComponents(true, AttachedComponents);
		AppearanceComponents.Append(AttachedComponents);
	}

	// 1인칭: 내 화면에서 숨김 (팔 / 몸은 1인칭 외형이 보여줌), 그림자는 계속 보이게
	for (USceneComponent* Component : AppearanceComponents)
	{
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			Primitive->SetOwnerNoSee(bFirstPerson);
			Primitive->bCastHiddenShadow = true;
		}
	}

	// 1인칭 메시(Manny)는 그리지 않고, 1인칭일 때만 1인칭 외형 몸 / 옷을 보여줌
	FirstPersonMesh->SetVisibility(false);
	FirstPersonAppearanceBody->SetVisibility(bFirstPerson && FirstPersonAppearanceBody->GetSkeletalMeshAsset());
	FirstPersonAppearanceOutfit->SetVisibility(bFirstPerson && FirstPersonAppearanceOutfit->GetSkeletalMeshAsset());
}

// ---------- 감각(가칭) ----------

void ALCOPlayerCharacter::SetSenseCharges(int32 NewCharges)
{
	if (SenseComponent)
	{
		SenseComponent->SetSenseCharges(NewCharges);
	}
}

void ALCOPlayerCharacter::RestoreSenseCharges(int32 Amount)
{
	if (SenseComponent)
	{
		SenseComponent->RestoreSenseCharges(Amount);
	}
}

bool ALCOPlayerCharacter::CanUseSense() const
{
	return SenseComponent && SenseComponent->CanUseSense();
}

bool ALCOPlayerCharacter::IsSenseHolding() const
{
	return SenseComponent && SenseComponent->IsSenseHolding();
}

float ALCOPlayerCharacter::GetSenseHoldProgress() const
{
	return SenseComponent ? SenseComponent->GetSenseHoldProgress() : 0.f;
}

void ALCOPlayerCharacter::SensePressed()
{
	// 메뉴가 열려 있거나 숨어 있으면 막기
	if (IsActionBlocked() || !SenseComponent)
	{
		return;
	}

	SenseComponent->BeginSenseHold();
}

void ALCOPlayerCharacter::SenseReleased()
{
	// 홀드 시간 전에 떼면 취소
	if (SenseComponent)
	{
		SenseComponent->CancelSenseHold();
	}
}

// ---------- 숨기 ----------

bool ALCOPlayerCharacter::IsActionBlocked() const
{
	// 메뉴 열림 / 퍼즐 보기 / 숨는 중에는 웅크리기, 시점 전환, 촬영, 감각 막기 (F 상호작용은 별도 처리라 영향 없음)
	const ALCOPlayerController* PC = Cast<ALCOPlayerController>(Controller);
	if (PC && (PC->IsInUIMode() || PC->IsInPuzzleView() || PC->IsActionRestricted()
		|| PC->IsPhoneMenuOpen() || PC->IsContainerOpen() || PC->IsLoadingActive())) return true;
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const ULCODialogueSubsystem* Dialogue = LocalPlayer ? LocalPlayer->GetSubsystem<ULCODialogueSubsystem>() : nullptr;
	if (Dialogue && Dialogue->IsDialogueActive()) return true;
	return HidingComponent && HidingComponent->IsHiding();
}

void ALCOPlayerCharacter::HandleHidingChanged(bool bIsHiding, ALCOHidingSpot* HidingSpot)
{
	if (!bIsHiding)
	{
		return;
	}

	// 숨기 전에 누르고 있던 달리기 입력 초기화 (나오자마자 달리지 않도록)
	bWantsToSprint = false;
	SetSprinting(false);

	// 감각 홀드 중이었으면 취소
	if (SenseComponent)
	{
		SenseComponent->CancelSenseHold();
	}
}

// ---------- 1인칭 팔 ----------

void ALCOPlayerCharacter::AttachHeldCamera()
{
	const bool bFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);

	// BP에서 조정한 상대 위치 / 회전은 유지한 채 손만 바꿈
	USkeletalMeshComponent* HandMesh = bFirstPerson ? FirstPersonMesh.Get() : GetMesh();
	HeldCameraMesh->AttachToComponent(HandMesh, FAttachmentTransformRules::KeepRelativeTransform, HeldCameraSocket);

	// 1인칭에서는 팔과 같은 방식으로 그려야 손에 붙어 보임 (시야각 / 크기 동일)
	HeldCameraMesh->SetFirstPersonPrimitiveType(bFirstPerson ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
	HeldCameraMesh->SetOwnerNoSee(false);
	// 1인칭 카메라 메시는 그림자를 그림자용 메시에 맡김 (3인칭에서는 원래대로 직접 그림자)
	HeldCameraMesh->SetCastShadow(!bFirstPerson);
	// 시점에 맞게 보정값 적용 (1인칭만 보정, 3인칭은 BP 원래 위치)
	UpdateHeldCameraOffset();
	UpdateHeldCameraShadow();

	// 전신용 손전등 모델은 항상 3인칭 몸 손에 부착 (1인칭에서는 카메라에 붙은 손전등 팔이 대신 보여줌)
	FlashlightMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, FlashlightSocket);
	FlashlightMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);

	// 그림자를 꺼 둔 중이면 방금 다시 켜진 손 카메라 그림자도 끔
	if (bCharacterShadowHidden)
	{
		UpdateCharacterShadow();
	}
}

void ALCOPlayerCharacter::UpdateHeldCameraShadow()
{
	// 1인칭으로 카메라를 들고 있을 때만 (3인칭에서는 실제 카메라 메시가 직접 그림자를 그림)
	const bool bShow = bCameraEquipped && ViewMode == ELCOViewMode::FirstPerson;
	if (bShow)
	{
		// 메시 / 재질 / 손 기준 위치를 실제 카메라 메시와 똑같이 (BP에서 메시나 위치를 바꿔도 자동 반영)
		HeldCameraShadowMesh->SetStaticMesh(HeldCameraMesh->GetStaticMesh());
		for (int32 MaterialIndex = 0; MaterialIndex < HeldCameraMesh->GetNumMaterials(); ++MaterialIndex)
		{
			HeldCameraShadowMesh->SetMaterial(MaterialIndex, HeldCameraMesh->GetMaterial(MaterialIndex));
		}

		// 3인칭 몸의 같은 손 소켓에 붙임 (그림자는 실제 몸 위치 기준이라 3인칭 몸 손이 맞음)
		HeldCameraShadowMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HeldCameraSocket);
		HeldCameraShadowMesh->SetRelativeTransform(HeldCameraMesh->GetRelativeTransform());
	}

	// 숨겨도 그림자를 그리는 메시라(bCastHiddenShadow) 숨기기만 하면 맨손일 때도 카메라 그림자가 남음 → 그림자 옵션도 같이 끔
	HeldCameraShadowMesh->SetCastHiddenShadow(bShow);
	HeldCameraShadowMesh->SetVisibility(bShow);
}

// 카메라 든 팔이 이 시선 각도(도, 아래가 -)에서 보이던 모습으로 화면에 고정됨 (값 조정할 때 -20도로 내려다보며 맞춤)
static constexpr float CameraHoldReferencePitch = -20.f;

void ALCOPlayerCharacter::UpdateCameraHoldView(float DeltaSeconds)
{
	// BP에서 정한 1인칭 메시 원래 상대 위치를 처음 한 번 기억
	if (!bFirstPersonMeshBaseCaptured)
	{
		FirstPersonMeshBaseRelative = FirstPersonMesh->GetRelativeTransform();
		bFirstPersonMeshBaseCaptured = true;
	}

	// 1인칭으로 카메라를 든 동안만 옮김, 내리면 원래 자리로
	const bool bFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);
	const float TargetAlpha = (bFirstPerson && bCameraEquipped) ? 1.f : 0.f;
	const float PrevAlpha = CameraHoldViewAlpha;
	CameraHoldViewAlpha = FMath::FInterpTo(CameraHoldViewAlpha, TargetAlpha, DeltaSeconds, FirstPersonCameraHoldInterpSpeed);
	if (CameraHoldViewAlpha < 0.001f)
	{
		CameraHoldViewAlpha = 0.f;
	}

	// 다 내려왔으면 원래 위치로 한 번 돌려놓고 끝
	if (CameraHoldViewAlpha <= 0.f)
	{
		if (PrevAlpha > 0.f)
		{
			FirstPersonMesh->SetRelativeTransform(FirstPersonMeshBaseRelative);
		}
		CameraHoldCenterShift = 0.f;
		return;
	}

	// 눈 위치 / 바라보는 방향 기준 (헤드밥 / 뷰파인더 연출로 움직이기 전 위치라 서로 영향 없음)
	const USceneComponent* EyeParent = Camera->GetAttachParent();
	const FVector EyeLocation = EyeParent ? EyeParent->GetSocketLocation(Camera->GetAttachSocketName()) : Camera->GetComponentLocation();
	const FQuat ViewQuat = Camera->GetComponentQuat();

	// 원래 위치에서 시점 기준으로 회전(눈 중심) + 이동
	const float EasedAlpha = FMath::SmoothStep(0.f, 1.f, CameraHoldViewAlpha);
	const FTransform BaseWorld = FirstPersonMeshBaseRelative * GetMesh()->GetComponentTransform();
	const FQuat LocalRotation = FQuat::Slerp(FQuat::Identity, FirstPersonCameraHoldRotation.Quaternion(), EasedAlpha);
	const FQuat WorldRotation = ViewQuat * LocalRotation * ViewQuat.Inverse();

	// 팔 애니메이션에는 위아래 시선이 없어서, 아래를 보면 팔이 그대로 남아 팔꿈치가 화면 가운데로 꺾여 들어옴
	// 카메라를 든 동안에는 팔 전체를 시선 위아래만큼 눈 중심으로 돌려서 화면 속 팔 / 카메라 위치를 고정
	// (기준 각도에서 보이던 모습 그대로 유지)
	const FRotator ViewRotator = ViewQuat.Rotator();
	const float PitchDelta = FRotator::NormalizeAxis(ViewRotator.Pitch - CameraHoldReferencePitch) * EasedAlpha;
	const FQuat YawQuat = FRotator(0.f, ViewRotator.Yaw, 0.f).Quaternion();
	const FQuat PitchFollow = YawQuat * FRotator(PitchDelta, 0.f, 0.f).Quaternion() * YawQuat.Inverse();
	const FQuat TotalRotation = WorldRotation * PitchFollow;

	const FVector NewLocation = EyeLocation + TotalRotation.RotateVector(BaseWorld.GetLocation() - EyeLocation)
		+ ViewQuat.RotateVector(FirstPersonCameraHoldOffset * EasedAlpha);
	FirstPersonMesh->SetWorldLocationAndRotation(NewLocation, TotalRotation * BaseWorld.GetRotation());

	// 든 카메라를 화면 좌우 가운데로: 방금 옮긴 위치에서 카메라 메시 중심이 시점 기준 좌우로 얼마나 벗어났는지 재서 팔 전체를 그만큼 반대로 옮김
	// (1인칭 그리기 축소는 눈 기준이라 좌우 0이면 화면에서도 가운데)
	float TargetCenterShift = 0.f;
	if (bCameraEquipped && FirstPersonCameraHoldCenterAlpha > 0.f)
	{
		const float SideOffset = ViewQuat.UnrotateVector(HeldCameraMesh->Bounds.Origin - EyeLocation).Y;
		TargetCenterShift = -SideOffset * FirstPersonCameraHoldCenterAlpha;
	}
	CameraHoldCenterShift = FMath::FInterpTo(CameraHoldCenterShift, TargetCenterShift, DeltaSeconds, FirstPersonCameraHoldInterpSpeed);
	if (!FMath::IsNearlyZero(CameraHoldCenterShift))
	{
		FirstPersonMesh->AddWorldOffset(ViewQuat.GetRightVector() * CameraHoldCenterShift * EasedAlpha);
	}
}

void ALCOPlayerCharacter::UpdateHeldCameraOffset()
{
	// BP에서 정한 원래 상대 위치를 처음 한 번 기억 (보정값은 항상 이 위에 새로 계산해서 누적되지 않음)
	if (!bHeldCameraBaseCaptured)
	{
		HeldCameraBaseRelative = HeldCameraMesh->GetRelativeTransform();
		bHeldCameraBaseCaptured = true;
	}

	FTransform Target = HeldCameraBaseRelative;
	const bool bHasOffset = !FirstPersonHeldCameraOffset.IsNearlyZero() || !FirstPersonHeldCameraRotation.IsNearlyZero();
	if (ViewMode == ELCOViewMode::FirstPerson && bHasOffset)
	{
		// 메시 피벗이 아니라 메시 가운데를 기준으로 돌림 (피벗이 멀리 있어도 크게 원을 그리며 날아가지 않음)
		FVector Pivot = FVector::ZeroVector;
		if (const UStaticMesh* CameraStaticMesh = HeldCameraMesh->GetStaticMesh())
		{
			Pivot = CameraStaticMesh->GetBounds().Origin;
		}

		const FQuat AdjustRotation = FirstPersonHeldCameraRotation.Quaternion();
		const FTransform Adjust(AdjustRotation, Pivot - AdjustRotation.RotateVector(Pivot) + FirstPersonHeldCameraOffset);
		Target = Adjust * HeldCameraBaseRelative;
	}

	// 값이 바뀌었을 때만 적용
	if (!HeldCameraMesh->GetRelativeTransform().Equals(Target, 0.001f))
	{
		HeldCameraMesh->SetRelativeTransform(Target);
		if (HeldCameraShadowMesh->IsVisible())
		{
			HeldCameraShadowMesh->SetRelativeTransform(Target);
		}
	}
}
// ---------- 헤드밥 ----------

void ALCOPlayerCharacter::UpdateHeadBob(float DeltaSeconds)
{
	const bool bFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);
	const bool bMoving = GetVelocity().SizeSquared2D() > FMath::Square(MinSprintVelocity)
		&& GetCharacterMovement()->IsMovingOnGround();
	const bool bShouldBob = bHeadBobEnabled && bFirstPerson && bMoving;

	// 상태별 목표 빈도 / 크기
	float TargetFrequency = WalkBobFrequency;
	float TargetAmplitude = WalkBobAmplitude;
	if (bIsCrouched)
	{
		TargetFrequency = CrouchBobFrequency;
		TargetAmplitude = CrouchBobAmplitude;
	}
	else if (bIsSprinting)
	{
		// 달리기는 걷기보다 확실히 크게 (BP 달리기 크기가 걷기와 비슷해도 최소 SprintBobMinWalkRatio 배)
		TargetFrequency = SprintBobFrequency;
		TargetAmplitude = FMath::Max(SprintBobAmplitude, WalkBobAmplitude * SprintBobMinWalkRatio);
	}

	// 걷기 → 달리기 등 상태가 바뀔 때도 부드럽게
	CurrentBobFrequency = FMath::FInterpTo(CurrentBobFrequency, TargetFrequency, DeltaSeconds, BobBlendSpeed);
	CurrentBobAmplitude = FMath::FInterpTo(CurrentBobAmplitude, TargetAmplitude, DeltaSeconds, BobBlendSpeed);
	HeadBobAlpha = FMath::FInterpTo(HeadBobAlpha, bShouldBob ? 1.f : 0.f, DeltaSeconds, BobBlendSpeed);

	// 흔들림이 꺼져 있을 때는 진행하지 않음 (다시 걸으면 이어서 흔들림)
	if (HeadBobAlpha > KINDA_SMALL_NUMBER)
	{
		HeadBobTime += DeltaSeconds * CurrentBobFrequency;
	}

	// 위아래: 걸음마다 1번 / 좌우: 두 걸음마다 1번
	const float Vertical = FMath::Sin(HeadBobTime * 2.f * PI) * CurrentBobAmplitude;
	const float Side = FMath::Sin(HeadBobTime * PI) * CurrentBobAmplitude * BobSideRatio;

	Camera->SetRelativeLocation(FVector(0.f, Side, Vertical) * HeadBobAlpha);

	// 달릴 때만: 걸음에 맞춰 좌우로 기울고(좌우 흔들림과 같은 박자) 위아래로 끄덕임(위아래 흔들림과 같은 박자)
	const bool bSprintBob = bShouldBob && bIsSprinting && !bIsCrouched;
	SprintBobAlpha = FMath::FInterpTo(SprintBobAlpha, bSprintBob ? 1.f : 0.f, DeltaSeconds, BobBlendSpeed);
	const float Roll = FMath::Sin(HeadBobTime * PI) * SprintBobRollAngle * SprintBobAlpha;
	const float Pitch = FMath::Sin(HeadBobTime * 2.f * PI) * SprintBobPitchAngle * SprintBobAlpha;
	Camera->SetRelativeRotation(FRotator(Pitch, 0.f, Roll));
}

// ---------- 손전등 ----------

void ALCOPlayerCharacter::ToggleFlashlight()
{
	if (const ALCOPlayerController* ActionPC = Cast<ALCOPlayerController>(Controller))
		if (ActionPC->IsActionRestricted()) return;
	SetFlashlightOn(!bFlashlightOn);
}

void ALCOPlayerCharacter::SetFlashlightOn(bool bOn)
{
	ApplyFlashlightState(bOn, true);
}

void ALCOPlayerCharacter::ApplyFlashlightState(bool bOn, bool bPlayToggleSound)
{
	const bool bChanged = (bFlashlightOn != bOn);
	bFlashlightOn = bOn;

	FlashlightComponent->SetVisibility(bOn && !bFlashlightSuppressed);
	UpdateFlashlightVisuals();
	UpdateFlashlight();

	if (!bChanged)
	{
		return;
	}

	if (bPlayToggleSound && FlashlightToggleSound)
	{
		// 끌 때는 피치를 살짝 낮춰서 켜는 소리와 구분
		UGameplayStatics::PlaySoundAtLocation(this, FlashlightToggleSound, FlashlightComponent->GetComponentLocation(), 1.f, bOn ? 1.f : 0.85f);
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPlayerCharacter] Flashlight %s"), bOn ? TEXT("On") : TEXT("Off"));
	OnFlashlightToggled.Broadcast(bOn);
}

void ALCOPlayerCharacter::SetFlashlightSuppressed(bool bSuppressed)
{
	if (bFlashlightSuppressed == bSuppressed)
	{
		return;
	}
	bFlashlightSuppressed = bSuppressed;
	FlashlightComponent->SetVisibility(bFlashlightOn && !bFlashlightSuppressed);

	// 손전등에 붙은 다른 빛(UV 라이트 등)도 같이 끄고, 끈 것만 기억했다가 되돌린다
	if (bSuppressed)
	{
		TArray<USceneComponent*> AttachedComponents;
		FlashlightComponent->GetChildrenComponents(true, AttachedComponents);
		for (USceneComponent* Child : AttachedComponents)
		{
			ULightComponent* Light = Cast<ULightComponent>(Child);
			if (Light && Light->IsVisible())
			{
				Light->SetVisibility(false);
				SuppressedAttachedLights.Add(Light);
			}
		}
	}
	else
	{
		for (const TWeakObjectPtr<ULightComponent>& Light : SuppressedAttachedLights)
		{
			if (Light.IsValid())
			{
				Light->SetVisibility(true);
			}
		}
		SuppressedAttachedLights.Reset();
	}
}

void ALCOPlayerCharacter::UpdateFlashlight()
{
	if (!bFlashlightOn || !Controller)
	{
		return;
	}

	// 1인칭 / 3인칭 모두 화면이 바라보는 방향으로 비춤
	FlashlightComponent->SetWorldRotation(Controller->GetControlRotation());
}
void ALCOPlayerCharacter::UpdateFlashlightVisuals()
{
	const bool bFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);
	const bool bHoldingLight = IsHoldingLight();

	// 손전등 / UV 라이트를 들고 있을 때 1인칭 손전등 팔 표시 (카메라를 든 동안에는 숨김)
	const bool bShowArms = bHoldingLight && bFirstPerson && !bCameraEquipped;

	// 1인칭: 카메라에 붙은 손전등 팔 + 그 손의 모델 (자식까지 같이)
	FlashlightArmsMesh->SetVisibility(bShowArms, true);

	// 전신용 모델: 들고 있을 때 보이지만, 1인칭에서는 내 화면에서 숨김 (손전등 팔이 대신 보임)
	FlashlightMesh->SetVisibility(bHoldingLight);
	FlashlightMesh->SetOwnerNoSee(bFirstPerson);

	// 1인칭 전신 메시의 오른팔은 손전등 팔과 겹치지 않게 숨김
	if (bShowArms)
	{
		FirstPersonMesh->HideBoneByName(FlashlightArmBone, EPhysBodyOp::PBO_None);
	}
	else
	{
		FirstPersonMesh->UnHideBoneByName(FlashlightArmBone);
	}

	UpdateCharacterShadow();
}

void ALCOPlayerCharacter::UpdateViewfinderVisuals()
{
	// 뷰파인더 화면이면 손에 든 카메라를 내 화면에서 숨김
	HeldCameraMesh->SetOwnerNoSee(bInViewfinder);

	// 팔 숨김은 한 곳에서 처리
	UpdateFirstPersonArms();
	UpdateCharacterShadow();
}

void ALCOPlayerCharacter::UpdateCharacterShadow()
{
	const bool bHide = (bHideShadowInViewfinder && bInViewfinder) || (bHideShadowWhileHoldingLight && IsHoldingLight());

	if (!bHide)
	{
		if (!bCharacterShadowHidden)
		{
			return;
		}

		// 꺼 두었던 것만 다시 켬
		for (const TWeakObjectPtr<UPrimitiveComponent>& HiddenComponent : ShadowHiddenComponents)
		{
			if (UPrimitiveComponent* Primitive = HiddenComponent.Get())
			{
				Primitive->SetCastShadow(true);
			}
		}
		ShadowHiddenComponents.Reset();
		bCharacterShadowHidden = false;

		// 손 카메라는 그동안 시점이 바뀌었을 수 있어서 시점 기준으로 다시 맞춤 (1인칭은 그림자용 메시가 대신 그림자)
		HeldCameraMesh->SetCastShadow(ViewMode != ELCOViewMode::FirstPerson);
		return;
	}

	// 캐릭터에 붙은 것 중 그림자를 그리는 것을 전부 끔 (몸 / 얼굴 / 옷 / 머리카락 / 손 카메라 / 손전등 모델)
	// 이미 꺼 둔 상태에서 다시 불려도 그사이 새로 켜진 것만 추가로 끔
	TArray<UPrimitiveComponent*> Primitives;
	GetComponents<UPrimitiveComponent>(Primitives);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive && Primitive->CastShadow)
		{
			Primitive->SetCastShadow(false);
			ShadowHiddenComponents.AddUnique(Primitive);
		}
	}
	bCharacterShadowHidden = true;
}

void ALCOPlayerCharacter::UpdateFirstPersonArms()
{
	const bool bFirstPerson = (ViewMode == ELCOViewMode::FirstPerson);
	const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	const bool bPlayingMontage = AnimInstance && AnimInstance->IsAnyMontagePlaying();

	// 손에 든 카메라 쪽으로 어느 정도 다가가면 (들어갈 때 / 빠질 때 모두) 손가락이 화면 앞으로 튀어나와 보여서 숨김
	const bool bZoomedIntoCamera = bFirstPerson && ViewfinderZoomInAlpha >= ViewfinderHideArmsAlpha;

	// 숨기는 경우: 뷰파인더 화면 / 카메라 쪽으로 다가간 중 / 1인칭으로 웅크리고 가만히 있을 때 (줍기·여는 동작 중에는 보임)
	// [2026-12-15] 앉기 / 일어서기 직후에는 자세 전환이 끝날 즈음에 숨김 / 보임을 바꿈 (수정 전: bIsCrouched 바로 사용)
	const float SinceCrouchChange = GetWorld() ? GetWorld()->GetTimeSeconds() - LastCrouchChangeTime : 100.f;
	// 일어선 직후에는 숨겨져 있던 경우에만 잠깐 더 숨김 (짧게 앉았다 일어나 한 번도 안 숨겼으면 그대로 보임)
	bArmsCrouchHidden = bIsCrouched ? (SinceCrouchChange >= CrouchArmsHideDelay) : (bArmsCrouchHidden && SinceCrouchChange < StandArmsShowDelay);
	const bool bArmsCrouched = bArmsCrouchHidden;
	const bool bHide = bInViewfinder || bZoomedIntoCamera || (bHideArmsWhileCrouched && bFirstPerson && bArmsCrouched && !bPlayingMontage);

	// 상태가 바뀔 때만 처리
	if (bHide == bFirstPersonArmsHidden)
	{
		return;
	}
	bFirstPersonArmsHidden = bHide;

	if (bHide)
	{
		FirstPersonMesh->HideBoneByName(TEXT("clavicle_l"), EPhysBodyOp::PBO_None);
		FirstPersonMesh->HideBoneByName(TEXT("clavicle_r"), EPhysBodyOp::PBO_None);
	}
	else
	{
		FirstPersonMesh->UnHideBoneByName(TEXT("clavicle_l"));
		FirstPersonMesh->UnHideBoneByName(TEXT("clavicle_r"));
	}
}

// ---------- 대화 시점 ----------

void ALCOPlayerCharacter::BeginConversationFocus(AActor* Target)
{
	ConversationTarget = Target;
}

void ALCOPlayerCharacter::EndConversationFocus()
{
	ConversationTarget.Reset();
}
void ALCOPlayerCharacter::UpdateConversationTarget()
{
	// 이미 대화 대상이 있으면: 그 NPC가 대화를 끝냈을 때만 해제
	if (AActor* CurrentTarget = ConversationTarget.Get())
	{
		const ALCONPCBase* CurrentNPC = Cast<ALCONPCBase>(CurrentTarget);
		if (CurrentNPC && !CurrentNPC->IsInConversation())
		{
			EndConversationFocus();
		}
		return;
	}

	// 대화를 시작한 NPC 중 가장 가까운 NPC를 찾음 (F로 말 걸기 / 관리인에게 잡힘 / 청년 조우 모두 포함)
	ALCONPCBase* ClosestNPC = nullptr;
	float ClosestDistanceSquared = FMath::Square(ConversationFocusMaxDistance);
	for (TActorIterator<ALCONPCBase> It(GetWorld()); It; ++It)
	{
		if (!It->IsInConversation())
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestNPC = *It;
		}
	}

	if (ClosestNPC)
	{
		BeginConversationFocus(ClosestNPC);
	}
}

void ALCOPlayerCharacter::UpdateConversationFocus(float DeltaSeconds)
{
	AActor* Target = ConversationTarget.Get();
	if (!Target || !Controller)
	{
		return;
	}

	// 바라볼 위치: NPC 머리 뼈 (없으면 NPC 위치 + 높이)
	FVector FocusLocation = Target->GetActorLocation() + FVector(0.f, 0.f, ConversationFocusHeight);

	// 메타휴먼 NPC는 기본 Mesh(숨겨진 Manny)와 실제로 보이는 몸(Body / Face)이 따로 움직임
	// → 실제로 화면에 보이는 메시 중 머리 뼈가 있는 것을 우선 사용, 없으면 기본 Mesh
	const USkeletalMeshComponent* HeadMesh = nullptr;
	TArray<USkeletalMeshComponent*> TargetMeshes;
	Target->GetComponents<USkeletalMeshComponent>(TargetMeshes);
	for (const USkeletalMeshComponent* TargetMesh : TargetMeshes)
	{
		if (TargetMesh->IsVisible() && TargetMesh->GetSkeletalMeshAsset() && TargetMesh->DoesSocketExist(ConversationFocusBone))
		{
			HeadMesh = TargetMesh;
			break;
		}
	}
	if (!HeadMesh)
	{
		if (const ACharacter* TargetCharacter = Cast<ACharacter>(Target))
		{
			const USkeletalMeshComponent* DefaultMesh = TargetCharacter->GetMesh();
			if (DefaultMesh && DefaultMesh->DoesSocketExist(ConversationFocusBone))
			{
				HeadMesh = DefaultMesh;
			}
		}
	}
	if (HeadMesh)
	{
		// 머리 뼈는 목 위쪽(뒤통수 아래)이라 얼굴 높이로 살짝 올림
		FocusLocation = HeadMesh->GetSocketLocation(ConversationFocusBone) + FVector(0.f, 0.f, ConversationFocusBoneOffset);
	}

	// 카메라에서 NPC 얼굴을 바라보는 방향으로 천천히 회전 (몸은 PUBG식 회전으로 자동으로 따라 돎)
	const FRotator DesiredRotation = (FocusLocation - Camera->GetComponentLocation()).Rotation();
	const FRotator NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), DesiredRotation, DeltaSeconds, ConversationTurnSpeed);
	Controller->SetControlRotation(NewRotation);
}

void ALCOPlayerCharacter::EnterViewfinder()
{
	// 타이머 도중 카메라를 내렸으면 무시
	if (!bCameraEquipped)
	{
		return;
	}

	// 손에 든 카메라 쪽으로 다가가는 연출부터 (끝나면 UpdateViewfinderZoomIn에서 FinishEnterViewfinder 호출)
	// 1인칭에서만 (카메라를 들면 항상 1인칭으로 바뀌지만 혹시 모를 경우 대비)
	if (bZoomIntoHeldCamera && ViewMode == ELCOViewMode::FirstPerson)
	{
		bEnteringViewfinder = true;
		return;
	}

	// 다가가는 연출이 없을 때: 먼저 서서히 어두워졌다가(ViewfinderDipTime) 뷰파인더 화면으로 바뀌면서 서서히 밝아짐
	// (바로 검은 화면으로 뚝 바뀌지 않게)
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (ViewfinderDipTime > 0.f && PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, ViewfinderDipTime, FLinearColor::Black, false, true);
		bViewfinderDipStarted = true;
		GetWorldTimerManager().SetTimer(ViewfinderTimerHandle, this, &ALCOPlayerCharacter::FinishEnterViewfinder, ViewfinderDipTime, false);
		return;
	}

	FinishEnterViewfinder();
}

void ALCOPlayerCharacter::FinishEnterViewfinder()
{
	bEnteringViewfinder = false;

	// 타이머 / 연출 도중 카메라를 내렸으면 무시
	if (!bCameraEquipped)
	{
		return;
	}

	// 팔이 사라지는 순간을 짧은 암전으로 가림 (카메라에 눈을 대는 느낌)
	// 다가가는 끝부분에 이미 어두워졌으면 거기서 이어서 밝아짐
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC && PC->PlayerCameraManager)
	{
		if (ViewfinderFadeTime > 0.f)
		{
			PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, ViewfinderFadeTime, FLinearColor::Black);
		}
		else if (bViewfinderDipStarted)
		{
			PC->PlayerCameraManager->StopCameraFade();
		}
	}
	bViewfinderDipStarted = false;

	SetInViewfinder(true);
}

void ALCOPlayerCharacter::SetInViewfinder(bool bNewInViewfinder)
{
	if (bInViewfinder == bNewInViewfinder)
	{
		return;
	}

	bInViewfinder = bNewInViewfinder;
	// 카메라를 들 때마다 기본 줌에서 시작
	ViewfinderZoomOutTarget = 0.f;
	UpdateViewfinderVisuals();
	OnViewfinderChanged.Broadcast(bInViewfinder);
}

void ALCOPlayerCharacter::AdjustViewfinderZoom(float Direction)
{
	if (!bInViewfinder || FMath::IsNearlyZero(Direction))
	{
		return;
	}
	ViewfinderZoomOutTarget = FMath::Clamp(ViewfinderZoomOutTarget + FMath::Sign(Direction) * ViewfinderZoomOutStep, -1.f, 1.f);
}

void ALCOPlayerCharacter::UpdateViewfinderZoomIn(float DeltaSeconds)
{
	// 들어가는 중이거나 뷰파인더 안이면 카메라에 눈을 댄 쪽(1), 아니면 원래 눈 위치(0)
	const bool bTowardCamera = bEnteringViewfinder || bInViewfinder;
	const float Step = DeltaSeconds / (bTowardCamera ? ViewfinderZoomInTime : ViewfinderZoomOutTime);
	ViewfinderZoomInAlpha = FMath::Clamp(ViewfinderZoomInAlpha + (bTowardCamera ? Step : -Step), 0.f, 1.f);

	// 다가가는 끝부분에서 서서히 어두워짐 (뷰파인더 화면으로 바뀌는 순간이 뚝 끊기지 않게)
	if (bEnteringViewfinder && !bViewfinderDipStarted && ViewfinderDipTime > 0.f)
	{
		const float RemainingTime = (1.f - ViewfinderZoomInAlpha) * ViewfinderZoomInTime;
		if (RemainingTime <= ViewfinderDipTime)
		{
			const APlayerController* PC = Cast<APlayerController>(GetController());
			if (PC && PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, FMath::Max(RemainingTime, 0.01f), FLinearColor::Black, false, true);
				bViewfinderDipStarted = true;
			}
		}
	}

	// 다 다가갔으면 뷰파인더 화면으로
	if (bEnteringViewfinder && ViewfinderZoomInAlpha >= 1.f)
	{
		FinishEnterViewfinder();
	}

	if (ViewfinderZoomInAlpha <= 0.f || ViewMode != ELCOViewMode::FirstPerson || !Camera->GetAttachParent())
	{
		return;
	}

	// 눈을 갖다 댈 위치: 손에 든 카메라 메시 기준 위치에서 바라보는 방향으로 조금 뒤
	const FVector EyeTarget = HeldCameraMesh->GetComponentTransform().TransformPosition(ViewfinderEyeOffset)
		- Camera->GetForwardVector() * ViewfinderEyeDistance;

	// 이번 프레임에 계산된 원래 눈 위치(머리 높이 + 헤드밥)에서 그쪽으로 부드럽게 이동
	// (헤드밥이 매 프레임 카메라 상대 위치를 다시 정하므로 누적되지 않음)
	const float EasedAlpha = FMath::SmoothStep(0.f, 1.f, ViewfinderZoomInAlpha);
	const FVector WorldDelta = (EyeTarget - Camera->GetComponentLocation()) * EasedAlpha;
	const FTransform ParentTransform = Camera->GetAttachParent()->GetSocketTransform(Camera->GetAttachSocketName());
	Camera->SetRelativeLocation(Camera->GetRelativeLocation() + ParentTransform.InverseTransformVectorNoScale(WorldDelta));
}
TArray<FLCOTimedBuffSaveEntry> ALCOPlayerCharacter::CaptureTimedBuffs(bool bRegen) const
{
	TArray<FLCOTimedBuffSaveEntry> Result;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FTimedBuffEntry& Buff : (bRegen ? StaminaRegenBuffs : MoveSpeedBuffs))
	{
		if (Buff.EndTime <= Now) continue;
		FLCOTimedBuffSaveEntry Saved;
		Saved.SourceID = Buff.SourceID;
		Saved.Amount = Buff.Amount;
		Saved.RemainingTime = static_cast<float>(Buff.EndTime - Now);
		Result.Add(Saved);
	}
	return Result;
}

void ALCOPlayerCharacter::RestoreTimedBuffs(const TArray<FLCOTimedBuffSaveEntry>& Move, const TArray<FLCOTimedBuffSaveEntry>& Regen)
{
	MoveSpeedBuffs.Reset();
	StaminaRegenBuffs.Reset();
	for (const FLCOTimedBuffSaveEntry& Buff : Move) ApplyMoveSpeedBuff(Buff.Amount, Buff.RemainingTime, Buff.SourceID);
	for (const FLCOTimedBuffSaveEntry& Buff : Regen) ApplyStaminaRegenBuff(Buff.Amount, Buff.RemainingTime, Buff.SourceID);
	RefreshTimedBuffs();
}
