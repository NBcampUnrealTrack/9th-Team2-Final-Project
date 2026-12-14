#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CameraCapture/LCOCameraCaptureComponent.h"
#include "Player/LCOSenseComponent.h"
#include "LCOPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UInventoryComponent;
class ULCOPlayerInteractionComponent;
class ULCOStaminaComponent;
class USuspicionComponent;
class ULCOQuickSlotComponent;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class ULCOCameraCaptureComponent;
class ULCOCameraOcclusionComponent;
class ULCOHidingComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UAnimMontage;
class ALCOHidingSpot;
class ALCOContainer;
class ULCOFootstepComponent;
class USpotLightComponent;
class ULightComponent;
class USoundBase;
class UAnimationAsset;
class UAnimSequence;
class UAnimSequenceBase;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOMoveStateChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOSprintStateChanged, bool, bIsSprinting);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOCrouchStateChanged, bool, bIsCrouching);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOFlashlightToggled, bool, bIsOn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOViewfinderChanged, bool, bInViewfinder);

// Save/carry format uses remaining time, independent of world time origin.
USTRUCT()
struct FLCOTimedBuffSaveEntry
{
	GENERATED_BODY()
	UPROPERTY() FName SourceID;
	UPROPERTY() float Amount = 0.f;
	UPROPERTY() float RemainingTime = 0.f;
};

enum class ELCOHeldLightState : uint8
{
	Off,
	OffWithUVSelected,
	FlashlightOn,
	UVOn
};

UENUM(BlueprintType)
enum class ELCOViewMode : uint8
{
	FirstPerson  UMETA(DisplayName = "First Person"),
	ThirdPerson  UMETA(DisplayName = "Third Person")
};

// 플레이어 캐릭터
// 이동(WASD), 시점(마우스), 달리기(Shift, 스태미나 소모), 상호작용(F), 1인칭/3인칭 전환(V), 촬영(좌클릭) 담당
// 메뉴 입력(아이템, 수첩, 옵션)은 ALCOPlayerController에서 처리
UCLASS()
class LASTCHECKOUT_API ALCOPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

	
public:

	ALCOPlayerCharacter();

	// 웅크리기 방식 (true: 누를 때마다 전환, false: 누르고 있는 동안만). 튜토 카드 표시용
	bool IsToggleCrouch() const { return bToggleCrouch; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void UnPossessed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	bool IsCameraEquipped() const { return bCameraEquipped; }
	// 카메라를 다 들고 뷰파인더 화면에 들어가 있는지 (드는 중에는 false)
	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	bool IsInViewfinder() const { return bInViewfinder; }

	// 뷰파인더 줌 조절 (+ = 줌아웃, - = 줌인). 마우스 휠 / 패드 십자키 위아래 (LCOPlayerController::InputKey)
	void AdjustViewfinderZoom(float Direction);

	// 뷰파인더에 들어가거나 나올 때 (카메라 UI 표시용)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Camera")
	FOnLCOViewfinderChanged OnViewfinderChanged;
	// ---------- 시점 ----------

	// 시점 변경 (컷신, 특정 구역에서 강제 전환할 때도 사용)
	UFUNCTION(BlueprintCallable, Category = "LCO|Camera")
	void SetViewMode(ELCOViewMode NewMode);

	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	ELCOViewMode GetViewMode() const { return ViewMode; }

	// 마우스 감도 배율 (1 = 기본, 0.1 ~ 5). 설정 UI에서 호출
	UFUNCTION(BlueprintCallable, Category = "LCO|Camera")
	void SetLookSensitivity(float NewSensitivity);

	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	float GetLookSensitivity() const { return LookSensitivity; }

	// 마우스 상하 반전. 설정 UI에서 호출
	UFUNCTION(BlueprintCallable, Category = "LCO|Camera")
	void SetInvertLookY(bool bInvert);

	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	bool IsInvertLookY() const { return bInvertLookY; }

	// ---------- 컴포넌트 접근 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|Inventory")
	UInventoryComponent* GetInventory() const { return InventoryComponent; }

	UFUNCTION(BlueprintPure, Category = "LCO|Interaction")
	ULCOPlayerInteractionComponent* GetInteraction() const { return InteractionComponent; }
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stamina")
	TObjectPtr<ULCOStaminaComponent> StaminaComponent;

	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	ULCOStaminaComponent* GetStamina() const { return StaminaComponent; }

	// 직감(감각) 능력 (사용 횟수 / 홀드 / 발동 / 이벤트는 컴포넌트가 담당)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sense")
	TObjectPtr<ULCOSenseComponent> SenseComponent;

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	ULCOSenseComponent* GetSenseComponent() const { return SenseComponent; }
	
	// ---------- 손전등 ----------

	// 손전등 켜기 / 끄기 전환 (인벤토리 UseEquipment에서 호출). 아이템 소모 없음
	UFUNCTION(BlueprintCallable, Category = "LCO|Flashlight")
	void ToggleFlashlight();

	// 손전등 상태 직접 설정 (컷신, 맵 이동 복원 등)
	UFUNCTION(BlueprintCallable, Category = "LCO|Flashlight")
	void SetFlashlightOn(bool bOn);

	void ApplyFlashlightState(bool bOn, bool bPlayToggleSound);

	UFUNCTION(BlueprintPure, Category = "LCO|Flashlight")
	bool IsFlashlightOn() const { return bFlashlightOn; }

	// 켜짐 상태는 그대로 두고 빛만 잠깐 끈다 (퍼즐 확대 보기처럼 전용 조명을 쓰는 동안)
	UFUNCTION(BlueprintCallable, Category = "LCO|Flashlight")
	void SetFlashlightSuppressed(bool bSuppressed);

	// ---------- 대화 시점 ----------

	// NPC와 대화를 시작할 때 시점을 그 NPC 얼굴 쪽으로 천천히 돌려서 고정 (NPC 대화 시작 시 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|Conversation")
	void BeginConversationFocus(AActor* Target);

	// 대화가 끝나면 시점 고정 해제
	UFUNCTION(BlueprintCallable, Category = "LCO|Conversation")
	void EndConversationFocus();
	
	// 손전등 또는 UV 라이트를 들고 있는지 (손 모양 / 팔 자세 표시용)
	UFUNCTION(BlueprintPure, Category = "LCO|Flashlight")
	bool IsHoldingLight() const { return bFlashlightOn || bUVLightOn; }

	// 손전등이 켜지거나 꺼질 때 (UI, 사운드 등)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Flashlight")
	FOnLCOFlashlightToggled OnFlashlightToggled;
	
	UFUNCTION(BlueprintPure, Category = "LCO|Footstep")
	ULCOFootstepComponent* GetFootstep() const { return FootstepComponent; }

	// 1인칭 헤드밥 켜기 / 끄기 (멀미 옵션, 설정 UI에서 호출)
	UFUNCTION(BlueprintCallable, Category = "LCO|Camera")
	void SetHeadBobEnabled(bool bEnabled) { bHeadBobEnabled = bEnabled; }

	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	bool IsHeadBobEnabled() const { return bHeadBobEnabled; }

	UFUNCTION(BlueprintPure, Category = "LCO|Suspicion")
	USuspicionComponent* GetSuspicion() const { return SuspicionComponent; }
	
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	ULCOQuickSlotComponent* GetQuickSlot() const { return QuickSlotComponent; }

	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	ULCOCameraCaptureComponent* GetCameraCapture() const { return CameraCaptureComponent; }
	
	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
   	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	// 1인칭 메시 보정 릭(CtrlRig_FPWarp) 강도 0 ~ 1 (ABP_FP_Copy의 Control Rig 노드 Alpha에 연결)
	// 웅크렸을 때 / 수납장 루팅 중에는 0 → 1인칭 메시가 3인칭 메시 자세를 그대로 따라감 (몸이 위로 늘어나지 않음)
	UFUNCTION(BlueprintPure, Category = "LCO|Camera")
	float GetFirstPersonWarpAlpha() const { return 1.f - BodyFollowAlpha; }

	UFUNCTION(BlueprintPure, Category = "LCO|Hiding")
	ULCOHidingComponent* GetHiding() const { return HidingComponent; }

	// ---------- 이동 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|Movement")
	bool IsSprinting() const { return bIsSprinting; }
	bool IsMovingAtSprintSpeed() const;
	
	UFUNCTION(BlueprintPure, Category = "LCO|Movement")
	bool IsCrouching() const { return bIsCrouched; }

	// 제자리 회전 값은 아래 ULCOTurnInPlaceAnimLibrary로 ABP에서 읽음
	friend class ULCOTurnInPlaceAnimLibrary;

	// ACharacter: 실제로 웅크리기 / 일어서기가 끝났을 때 엔진이 호출
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	// ---------- 스태미나 (UI / 아이템에서 캐릭터를 통해 바로 사용) ----------

	// 현재 스태미나 직접 설정
	UFUNCTION(BlueprintCallable, Category = "LCO|Stamina")
	void SetStamina(int32 NewStamina);

	// 회복 (캔커피 등)
	UFUNCTION(BlueprintCallable, Category = "LCO|Stamina")
	void RestoreStamina(int32 Amount);

	// 소모
	UFUNCTION(BlueprintCallable, Category = "LCO|Stamina")
	void ConsumeStamina(int32 Amount);

	// 최대 스태미나 변경
	UFUNCTION(BlueprintCallable, Category = "LCO|Stamina")
	void SetMaxStamina(int32 NewMaxStamina, bool bFillToMax = false);

	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	int32 GetCurrentStamina() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	int32 GetMaxStamina() const;

	// 0.0 ~ 1.0 (프로그레스바용)
	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	float GetStaminaPercent() const;

	// 0 ~ 100 (텍스트 "75%" 표시용)
	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	int32 GetStaminaPercentInt() const;

	// ---------- 버프 (아이템 사용 시 InventoryComponent::UseItem에서 호출) ----------

	// 일정 시간 이동속도 증가 (걷기 / 달리기 모두 +Amount)
	// 같은 SourceID는 시간 갱신. 서로 다른 출처는 독립 만료되며 가장 큰 수치만 적용
	UFUNCTION(BlueprintCallable, Category = "LCO|Buff")
	bool ApplyMoveSpeedBuff(float Amount, float Duration, FName SourceID = NAME_None);
	UFUNCTION(BlueprintCallable, Category = "LCO|Buff")
	bool ApplyStaminaRegenBuff(float Multiplier, float Duration, FName SourceID);
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	bool IsStaminaRegenBuffActive() const;
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetStaminaRegenBuffRemainingTime() const;
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetStaminaRegenBuffEffectAlpha() const { return MaxStaminaBuffAlpha; }
	float GetStaminaRegenBuffMultiplier() const;
	TArray<FLCOTimedBuffSaveEntry> CaptureTimedBuffs(bool bRegen) const;
	void RestoreTimedBuffs(const TArray<FLCOTimedBuffSaveEntry>& Move, const TArray<FLCOTimedBuffSaveEntry>& Regen);

	// 일정 시간 최대 스태미나 증가 (+Amount, 늘어난 만큼 즉시 회복)
	// 이미 적용 중이면 수치와 시간을 새로 덮어씀 (중첩 X). Amount, Duration이 0 이하면 실패
	UFUNCTION(BlueprintCallable, Category = "LCO|Buff")
	bool ApplyMaxStaminaBuff(int32 Amount, float Duration);

	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	bool IsMoveSpeedBuffActive() const;

	// 이 출처(아이템 ID)의 이동속도 / 스태미나 회복 버프가 아직 남아 있는지
	bool HasTimedBuffFromSource(FName SourceID) const;

	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	bool IsMaxStaminaBuffActive() const;

	// 남은 시간(초). 버프가 없으면 0 (UI 표시용)
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetMoveSpeedBuffRemainingTime() const;

	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetMaxStaminaBuffRemainingTime() const;
	
	// 현재 적용 중인 버프 수치. 버프가 없으면 0 (맵 이동 시 버프 유지용, LCOGameMode에서 사용)
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetMoveSpeedBuffAmount() const { return MoveSpeedBonus; }

	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	int32 GetMaxStaminaBuffAmount() const { return MaxStaminaBonus; }
	
		// 버프 화면 효과 진행도 0 ~ 1 (시작 / 종료 시 BuffEffectBlendTime 동안 서서히 변함). BP 추가 연출용
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetMoveSpeedBuffEffectAlpha() const { return MoveSpeedBuffAlpha; }

	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetMaxStaminaBuffEffectAlpha() const { return MaxStaminaBuffAlpha; }

	// 최대 스태미나 버프를 뺀 기본 최대 스태미나 (감각 사용 조건 / 소모량 기준)
	UFUNCTION(BlueprintPure, Category = "LCO|Stamina")
	int32 GetBaseMaxStamina() const;

	// ---------- 감각(가칭) ----------
	// 실제 처리는 SenseComponent. 아래 함수는 기존 호출 코드(인벤토리 / 세이브 / BP)가 그대로 동작하도록 남긴 전달용

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	int32 GetCurrentSenseCharges() const { return SenseComponent ? SenseComponent->GetCurrentSenseCharges() : 0; }

	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	int32 GetMaxSenseCharges() const { return SenseComponent ? SenseComponent->GetMaxSenseCharges() : 0; }

	// 사용 횟수 회복 (최대 횟수 초과 불가). 세이브 시 전체 회복은 GetMaxSenseCharges()를 넘기면 됨
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void RestoreSenseCharges(int32 Amount);
	
	// 사용 횟수를 정확한 값으로 설정 (0 ~ 최대 횟수로 보정). 맵 이동 / 이어하기 복원용
	UFUNCTION(BlueprintCallable, Category = "LCO|Sense")
	void SetSenseCharges(int32 NewCharges);

	// 지금 사용할 수 있는지 (남은 횟수 1 이상 + 스태미나가 기본 최대치 이상). UI 아이콘 활성화 등
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool CanUseSense() const;

	// Tab 홀드 중인지
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	bool IsSenseHolding() const;

	// 홀드 진행도 0 ~ 1 (게이지 UI용, 홀드 중이 아니면 0)
	UFUNCTION(BlueprintPure, Category = "LCO|Sense")
	float GetSenseHoldProgress() const;

	// ---------- 이벤트 ----------

	// 걷기 → 달리기로 바뀔 때 (발소리, 숨소리, UI 등)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Movement")
	FOnLCOMoveStateChanged OnSprintStarted;

	// 달리기 → 걷기로 바뀔 때 (Shift 뗌, 스태미나 소진, 멈춤)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Movement")
	FOnLCOMoveStateChanged OnWalkStarted;

	// 달리기 상태가 바뀔 때 (true: 달리기 시작, false: 걷기로 복귀)
	UPROPERTY(BlueprintAssignable, Category = "LCO|Movement")
	FOnLCOSprintStateChanged OnSprintStateChanged;
	
	// 웅크리기 상태가 바뀔 때 (true: 웅크림, false: 일어섬) - AI 감지, UI, 사운드 등
	UPROPERTY(BlueprintAssignable, Category = "LCO|Movement")
	FOnLCOCrouchStateChanged OnCrouchStateChanged;
	
	// 감각 이벤트(OnSenseChargesChanged / OnSenseUsed / OnSenseDenied)는 SenseComponent에 있음

	// -------------------------------------------------------------------------------------------------------
	
	// 영구 이동속도 배율
	float PermanentMoveSpeedMultiplier = 1.0f;

	UFUNCTION(BlueprintCallable, Category = "LCO|Buff")
	void SetPermanentMoveSpeedMultiplier(float Multiplier);
	
	// 영구 이동속도 배율 (기본 1.0). 맵 이동 / 이어하기 저장용
	UFUNCTION(BlueprintPure, Category = "LCO|Buff")
	float GetPermanentMoveSpeedMultiplier() const { return PermanentMoveSpeedMultiplier; }

protected:
	virtual void BeginPlay() override;
	// 에디터 뷰포트에서도 외형 메시가 원래 메시를 따라가게 (원래 메시와 겹쳐 보이지 않게)
	virtual void OnConstruction(const FTransform& Transform) override;

	// ---------- 입력 처리 ----------
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint();
	void StopSprint();
	void Interact();
	void ToggleView();

	// 카메라 촬영 (CameraCapture 컴포넌트로 전달)
	void TakePhoto();
	
	// 메뉴가 열려 있거나 숨어 있어서 행동(웅크리기, 시점 전환, 촬영, 감각)을 막아야 하는지
	bool IsActionBlocked() const;

	// 숨기 / 나오기 시 캐릭터 상태 정리 (HidingComponent의 OnHidingChanged에 바인딩)
	UFUNCTION()
	void HandleHidingChanged(bool bIsHiding, ALCOHidingSpot* HidingSpot);
	
	// 퀵슬롯에서 카메라를 들거나 내릴 때 (메시 표시 + 몽타주)
	UFUNCTION()
	void HandleCameraEquipChanged(bool bEquipped);
	
	// 퀵슬롯에서 UV 라이트를 켜거나 끌 때 (손 모양 표시)
	UFUNCTION()
	void HandleUVLightChanged(bool bOn);
	
	
	// 촬영 성공 / 실패 시 (좌클릭) 찍는 몽타주 재생
	UFUNCTION()
	void HandlePhotoCaptured(FName CaptureID, UTexture2D* PhotoImage, FText PhotoTitle, FText PhotoDescription);

	UFUNCTION()
	void HandleCaptureFailed(ELCOCameraCaptureResult Result);

	// 카메라 찍는 몽타주 재생 (카메라를 들고 있을 때만, 재생 중이면 무시)
	void PlayCameraShootMontage();
	// 닫힌 문을 열었을 때 문 여는 몽타주 재생
	void PlayDoorOpenMontage();
	// 아이템을 주웠을 때 줍는 동작 재생 (앉아 있으면 앉아서 줍는 동작)
	void PlayPickupMontage();
	// 줍기 몽타주(서서 / 앉아서)가 재생 중인지 (빠지기 시작했으면 false)
	bool IsPlayingPickupMontage() const;
	// 줍는 몽타주를 부드럽게 끊음 (앉기 / 일어서기 입력이 들어왔을 때)
	void StopPickupMontage();
	// 웅크렸을 때 발이 벽에 박히지 않게 몸 메시를 밀어냄
	void UpdateMeshWallPush(float DeltaSeconds);
	// 줍는 동안 눌러 둔 웅크리기 / 일어서기를 줍기가 끝나면 적용
	void UpdatePendingCrouch();
	// 수납장 UI에서 아이템을 꺼냈을 때 줍는 동작 재생
	UFUNCTION()
	void HandleContainerItemTaken(ALCOContainer* Container, AActor* Interactor, FName ItemID, int32 Quantity);
	
	// 수납장을 열었을 때 그 수납장 종류에 맞는 여는 동작 재생
	void PlayContainerOpenMontage(ALCOContainer* Container);
	// 내가 연 수납장이 닫히면 닫는 동작 재생, 수납장 때문에 웅크렸으면 동작이 끝난 뒤 일어서기
	void UpdateContainerCrouch();
	// 수납장 BP별 몽타주 목록에서 이 수납장에 맞는 몽타주 찾기 (없으면 부모 BP 쪽으로 올라가며 찾음)
	UAnimMontage* FindContainerMontage(const TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>>& Montages, const ALCOContainer* Container) const;
	// 닫는 몽타주가 끝났을 때 (루팅 정리)
	void HandleContainerCloseMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	// 수납장 루팅이 끝났을 때 (웅크렸으면 일어서기, 1인칭 몸 따라가기 해제)
	void EndContainerLooting();
	// 수납장 루팅 중 1인칭 처리: 몸 따라가기 진행도 갱신 + 시점을 수납장 쪽으로 돌리기
	void UpdateContainerFocus(float DeltaSeconds);
	
	// 웅크리기 입력
	void CrouchPressed();
	void CrouchReleased();

	// 웅크리기 / 일어서기에 맞춰 카메라 높이를 부드럽게 변경
	void UpdateCameraHeight(float DeltaSeconds);
	void ApplyCameraHeight();
	// 외형 메시가 들어 있는지 (Body에 메시가 있으면 외형 사용)
	bool HasAppearanceMesh() const;
	// 외형 메시가 원래 메시 동작을 따라가게 묶고, 원래 메시는 숨김 (BeginPlay / 에디터 미리보기에서)
	void SetupAppearanceMeshes();
	// 1인칭 외형 메시 하나를 원본 외형 메시와 같은 모양으로 만들고 1인칭 메시를 따라가게 묶음
	void SetupFirstPersonAppearance(USkeletalMeshComponent* Target, USkeletalMeshComponent* Source);
	// 시점에 맞게 외형 메시 표시 (1인칭: 내 화면에서 숨김, 그림자는 유지)
	void UpdateAppearanceVisibility(bool bFirstPerson);
	// 시점에 맞는 메시의 손에 손 카메라 부착 (1인칭: 1인칭 메시 / 3인칭: 3인칭 메시)
	void AttachHeldCamera();
	// 1인칭일 때 손에 든 카메라 그림자용 메시 표시 갱신 (메시 / 위치를 HeldCameraMesh와 맞춤)
	void UpdateHeldCameraShadow();
	// 시점 / 손전등 상태에 맞게 손전등 팔, 모델 표시 갱신
	void UpdateFlashlightVisuals();
	// 카메라를 들고 1인칭이면(뷰파인더) 내 화면에서 팔 / 손 카메라 숨김
	void UpdateViewfinderVisuals();
	// 뷰파인더 / 손전등 / UV 라이트 상태에 맞게 캐릭터 그림자 끄고 켜기
	void UpdateCharacterShadow();
	// 1인칭 팔 숨김 (뷰파인더 화면 / 웅크리고 가만히 있을 때 숨김, 줍기·여는 동작 중에는 보임)
	void UpdateFirstPersonArms();
	// 카메라를 다 들었을 때 뷰파인더로 들어감 (타이머로 호출). 손에 든 카메라로 다가가는 연출이 켜져 있으면 연출부터 시작
	void EnterViewfinder();
	// 다가가는 연출이 끝났을 때 실제로 뷰파인더 화면에 들어감 (짧은 암전 + 상태 변경)
	void FinishEnterViewfinder();
	// 손에 든 카메라 쪽으로 시점이 다가가고 / 빠지는 연출 (Tick 마지막에 호출)
	void UpdateViewfinderZoomIn(float DeltaSeconds);
	// 1인칭 손 카메라에 위치 / 회전 보정을 적용 (BP에서 정한 원래 상대 위치 기준, 3인칭에서는 원래 위치)
	void UpdateHeldCameraOffset();
	// 1인칭으로 카메라를 든 동안 팔 전체를 FirstPersonCameraHoldOffset / Rotation 만큼 옮김 (들고 내릴 때 부드럽게)
	void UpdateCameraHoldView(float DeltaSeconds);
	// 뷰파인더 상태 변경 (팔 숨김 / 이벤트 알림)
	void SetInViewfinder(bool bNewInViewfinder);
	// 대화를 시작한 NPC를 찾아서 시점 고정, 대화가 끝나면 해제
	void UpdateConversationTarget();
	// 대화 중이면 시점을 대화 상대 얼굴 쪽으로 부드럽게 돌림
	void UpdateConversationFocus(float DeltaSeconds);
	// 달리기 조건(Shift, 이동 중, 지면, 스태미나)을 확인해서 상태 갱신
	void UpdateSprint(float DeltaSeconds);
	void SetSprinting(bool bNewSprinting);
	// 현재 상태(걷기 / 달리기 + 이동속도 버프)에 맞게 MaxWalkSpeed 갱신
	void UpdateMoveSpeed();
	float GetModifiedMoveSpeed(float BaseSpeed) const;
	void EndMoveSpeedBuff();
	void EndMaxStaminaBuff();
	// 달리기 상태에 맞춰 시야각을 부드럽게 변경
	void UpdateCameraFOV(float DeltaSeconds);
	// 1인칭 걷기 / 달리기 / 웅크리기 시 카메라 흔들림
	void UpdateHeadBob(float DeltaSeconds);
	// 켜져 있을 때 손전등을 바라보는 방향으로 회전
	void UpdateFlashlight();
	// 버프 활성 여부에 맞춰 화면 효과 진행도를 보간하고 포스트 프로세스에 반영
	void UpdateBuffEffects(float DeltaSeconds);
	// BP에서 지정한 머티리얼로 MID를 만들어 카메라 포스트 프로세스에 등록 (머티리얼이 없으면 nullptr)
	UMaterialInstanceDynamic* CreateBuffPostProcess(UMaterialInterface* Material);
	void ApplyBuffPostProcess(UMaterialInstanceDynamic* MID, float Intensity);

	// 감각 입력 (Tab 홀드). 누르면 SenseComponent 홀드 시작, 홀드 시간 전에 떼면 취소
	void SensePressed();
	void SenseReleased();
	
	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	// 3인칭 카메라 가림 처리 (벽에 붙으면 내 몸 숨김, 카메라를 가리는 NPC 숨김)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<ULCOCameraOcclusionComponent> CameraOcclusionComponent;

	// 카메라 촬영 (필름 소모, 사진 획득 이벤트)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<ULCOCameraCaptureComponent> CameraCaptureComponent;

	// LCODoor가 FindComponentByClass로 열쇠를 확인하므로 반드시 필요
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<ULCOPlayerInteractionComponent> InteractionComponent;
	

	// 의심도 (AI 담당). FindComponentByClass로도 찾을 수 있음
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Suspicion")
	TObjectPtr<USuspicionComponent> SuspicionComponent;
	
	// 발소리 + AI 청각 소음
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Footstep")
	TObjectPtr<ULCOFootstepComponent> FootstepComponent;
	
	// 퀵슬롯 (Q 휠). 입력 / 위젯은 BP에서 이 컴포넌트에 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "QuickSlot")
	TObjectPtr<ULCOQuickSlotComponent> QuickSlotComponent;
	
	// 숨기 (옷장 등 LCOHidingSpot과 상호작용). 숨은 상태에서는 상호작용 키가 나오기로 동작
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hiding")
	TObjectPtr<ULCOHidingComponent> HidingComponent;
	
	// 1인칭 전용 몸 메시 (내 화면에서만 보임). ABP_FP_Copy로 3인칭 메시 포즈를 복사해서 팔이 보이게 함
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	// ---------- 외형 (메타휴먼 등) ----------
	// 원래 메시(Manny)는 애니메이션 / 소켓 / 카메라 계산용으로 숨겨 두고, 아래 외형 메시가 그 동작을 그대로 따라감
	// Body에 스켈레탈 메시를 넣지 않으면 외형 기능은 꺼지고 기존 Manny가 그대로 보임

	// 외형 몸 (예: SKM_EricRead_BodyMesh). 원래 메시 동작을 그대로 따라감 (Leader Pose)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	TObjectPtr<USkeletalMeshComponent> AppearanceBody;

	// 외형 얼굴 (예: SKM_EricRead_FaceMesh). Anim Class에 ABP_Face를 넣으면 얼굴 애니메이션 사용, 비우면 원래 메시 동작만 따라감
	// 머리카락 / 눈썹 / 속눈썹 등 Groom은 BP에서 이 컴포넌트 아래에 붙이면 됨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	TObjectPtr<USkeletalMeshComponent> AppearanceFace;

	// 외형 옷 (예: EricRead_Outfits). 원래 메시 동작을 그대로 따라감 (Leader Pose)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	TObjectPtr<USkeletalMeshComponent> AppearanceOutfit;

	// 1인칭용 외형 몸 / 옷 (내 화면에서만 보임). 메시는 위 Body / Outfit을 시작할 때 자동으로 복사하므로 BP에서 넣을 필요 없음
	// 1인칭 메시(Manny) 동작을 따라가고, 1인칭 메시에서 숨긴 뼈(머리 / 팔 / 손전등 팔)도 그대로 숨겨짐
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	TObjectPtr<USkeletalMeshComponent> FirstPersonAppearanceBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	TObjectPtr<USkeletalMeshComponent> FirstPersonAppearanceOutfit;

	// 외형 얼굴 / 몸 아래 붙은 머리카락 / 눈썹 등(Groom)의 디테일 단계 고정 (0 = 가장 높은 단계, -1 = 거리에 따라 자동)
	// 메타휴먼 원본 BP의 LODSync가 없어서 자동으로 두면 조금만 멀어져도 머리카락이 사라짐
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mesh|Appearance")
	int32 AppearanceGroomForcedLOD = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UStaticMeshComponent> HeldCameraMesh;

	// 1인칭에서 손에 든 카메라 그림자용 (3인칭 몸 손에 붙음, 내 화면에는 안 보이고 그림자만)
	// 1인칭 카메라 메시는 1인칭 전용 방식으로 그려서 그림자가 안 생김. 메시 / 위치는 HeldCameraMesh를 자동으로 따라감
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UStaticMeshComponent> HeldCameraShadowMesh;

	// ---------- 입력 에셋 (BP에서 지정) ----------
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ToggleViewAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CaptureAction;
	
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;
	
	// 감각 (Tab 홀드). 홀드 시간은 SenseHoldTime으로 코드에서 처리하므로 IA에 Hold 트리거 불필요
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SenseAction;

	// ---------- 카메라 설정 ----------
	// 시작 시점
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	ELCOViewMode DefaultViewMode = ELCOViewMode::FirstPerson;

	// 캡슐 중심 기준 카메라 높이 (눈 높이)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float CameraPivotHeight = 64.f;
	
	// 웅크렸을 때 카메라 높이 (캡슐 중심 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float CrouchedCameraPivotHeight = 40.f;

	// 웅크리기 / 일어서기 시 카메라 높이가 바뀌는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float CameraHeightInterpSpeed = 10.f;

	// 3인칭 카메라 거리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float ThirdPersonArmLength = 230.f;

	// 3인칭 어깨 너머 오프셋 (Y: 오른쪽, Z: 위)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector ThirdPersonSocketOffset = FVector(0.f, 55.f, 65.f);

	// 3인칭 카메라 위치 지연 속도 (클수록 빠르게 따라옴)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float ThirdPersonCameraLagSpeed = 12.f;
	
	// 손에 드는 카메라 메시를 붙일 소켓
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Held")
	FName HeldCameraSocket = TEXT("hand_r");

	// 1인칭에서 손에 든 카메라 위치 미세 조정 (cm, 카메라 메시 자체 축 기준. 소켓 / BP 위치는 그대로 두고 그 위에 더함)
	// 게임 실행 중 아웃라이너에서 플레이어를 선택해 디테일 패널에서 바꾸면 화면에 바로 반영됨
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (Delta = "0.1"))
	FVector FirstPersonHeldCameraOffset = FVector(3.8f, -1.7f, 0.9f);

	// 1인칭에서 손에 든 카메라 회전 미세 조정 (도). 카메라 메시 가운데를 기준으로 제자리에서 돎 (피벗이 멀어도 날아가지 않음)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (Delta = "0.5"))
	FRotator FirstPersonHeldCameraRotation = FRotator::ZeroRotator;

	// 1인칭으로 카메라를 든 동안 팔 전체(카메라 포함)를 화면 안쪽으로 옮김 (cm, 시점 기준 X: 앞 / Y: 오른쪽 / Z: 위)
	// 손과 카메라 사이 관계는 그대로, 애니메이션 / 3인칭 자세에는 영향 없음. 게임 실행 중 바꾸면 바로 반영
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (Delta = "0.5"))
	FVector FirstPersonCameraHoldOffset = FVector(0.f, -20.f, 8.f);

	// 1인칭으로 카메라를 든 동안 팔 전체 회전 (도, 시점 기준. 눈 위치를 중심으로 돎)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (Delta = "0.5"))
	FRotator FirstPersonCameraHoldRotation = FRotator::ZeroRotator;

	// 카메라를 들고 / 내릴 때 위 위치로 옮겨 가는 속도 (클수록 빠름)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (ClampMin = "0.1"))
	float FirstPersonCameraHoldInterpSpeed = 8.f;

	// 1인칭으로 든 카메라를 화면 좌우 가운데로 맞추는 정도 (0: 안 맞춤, 1: 정확히 가운데). 위아래 / 앞뒤는 위 Offset 값 그대로
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Held", meta = (ClampMin = "0", ClampMax = "1"))
	float FirstPersonCameraHoldCenterAlpha = 1.f;

	// 뷰파인더 화면에 들어가 있는 동안 캐릭터 그림자 끄기 (몸 / 얼굴 / 옷 / 머리카락 / 손 카메라 / 손전등 모델)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shadow")
	bool bHideShadowInViewfinder = true;

	// 손전등 / UV 라이트를 켜 둔 동안 캐릭터 그림자 끄기 (내 손전등이 내 몸 그림자를 앞에 드리우는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shadow")
	bool bHideShadowWhileHoldingLight = true;

	// 카메라를 들 때 / 내릴 때 몽타주 (비워두면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Held")
	TObjectPtr<UAnimMontage> CameraEquipMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Held")
	TObjectPtr<UAnimMontage> CameraUnequipMontage;
	
	// 좌클릭으로 촬영할 때 몽타주 (상체만, UpperBody 슬롯)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Held")
	TObjectPtr<UAnimMontage> CameraShootMontage;
	
	// 문을 열 때 몽타주 (상체만, UpperBody 슬롯. 비워두면 재생 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UAnimMontage> DoorOpenMontage;
	
	// 서서 아이템 줍는 몽타주 (UpperBody 슬롯)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TObjectPtr<UAnimMontage> PickupMontage;

	// 앉아서 아이템 줍는 몽타주 (비어 있으면 서서 줍는 몽타주 사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TObjectPtr<UAnimMontage> CrouchPickupMontage;
	
	// 수납장 종류별 여는 몽타주 (왼쪽: 수납장 BP, 오른쪽: 몽타주). 목록에 없는 수납장은 동작 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>> ContainerOpenMontages;
	
	// 열 때 캐릭터를 웅크리게 할 수납장 (앉아서 여는 동작용, 몽타주가 끝나도 앉은 자세 유지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TSet<TSubclassOf<ALCOContainer>> CrouchOnOpenContainers;
	
	// 수납장 종류별 아이템 꺼내는 몽타주 (목록에 없으면 일반 줍기 몽타주 사용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>> ContainerTakeMontages;

	// 수납장 종류별 닫는 몽타주 (목록에 없으면 동작 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>> ContainerCloseMontages;

	// ↓ 추가
	// 수납장 종류별 열어 둔 동안 반복하는 찾는 몽타주 (몽타주 섹션을 반복으로 설정해야 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TMap<TSubclassOf<ALCOContainer>, TObjectPtr<UAnimMontage>> ContainerSearchMontages;
	
	// 수납장을 열어 둔 동안 1인칭 시점을 수납장 안쪽으로 내려다보게
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	bool bFocusOnOpenContainer = true;

	// 바라볼 높이 보정 (수납장 중심 기준, 음수면 더 아래를 봄)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	float ContainerFocusHeightOffset = 0.f;

	// 수납장 쪽으로 시점이 돌아가는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction", meta = (ClampMin = "0"))
	float ContainerFocusTurnSpeed = 5.f;

	// 마우스 감도 배율
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Look", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float LookSensitivity = 1.f;

	// 마우스 상하 반전
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Look")
	bool bInvertLookY = false;

	// 기본 시야각
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FOV")
	float DefaultFOV = 90.f;

	// 달릴 때 시야각 (속도감)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FOV")
	float SprintFOV = 100.f;

	// 시야각이 바뀌는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FOV")
	float FOVInterpSpeed = 8.f;
	
	// 이동속도 버프 중 추가 시야각 (평상시 / 달리기 FOV에 더해짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FOV")
	float MoveSpeedBuffFOV = 5.f;
	
	// 감각(Tab) 홀드 중 줄어드는 시야각 (줌인). 홀드 진행도에 따라 점점 줌인, 발동 / 취소되면 원래대로 풀림
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FOV")
	float SenseZoomFOV = 25.f;
	
	// 카메라를 들었을 때(뷰파인더) 줄어드는 시야각 (줌인)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder")
	float ViewfinderZoomFOV = 20.f;

	// 뷰파인더에서 휠 / 십자키로 줌아웃할 수 있는 최대 시야각 (기본 뷰파인더 시야각에 더해짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderZoomOutMaxFOV = 30.f;

	// 뷰파인더에서 휠 위 / 십자키 위로 더 줌인할 수 있는 최대 시야각 (기본 뷰파인더 시야각에서 빠짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderZoomInMaxFOV = 30.f;

	// 휠 한 칸 / 십자키 한 번에 바뀌는 줌아웃 정도 (0~1, 최대 줌아웃 대비 비율)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float ViewfinderZoomOutStep = 0.2f;

	// 줌이 목표값으로 따라가는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.1"))
	float ViewfinderZoomOutSpeed = 10.f;

	// 뷰파인더 줌인 / 줌아웃 속도 (작을수록 천천히 빨려 들어감)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder")
	float ViewfinderZoomSpeed = 6.f;

	// 카메라를 들 때 검은 화면에서 밝아지는 시간 (0이면 끔)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderFadeTime = 0.9f;

	// 뷰파인더에 들어가기 직전 화면이 어두워지는 시간 (다가가는 연출 끝부분과 겹침, 0이면 예전처럼 바로 검은 화면)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderDipTime = 0.25f;

	// 카메라를 내릴 때 검은 화면에서 밝아지는 시간 (뷰파인더 UI가 갑자기 사라지는 걸 가림, 0이면 끔)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderExitFadeTime = 0.35f;

	// 시야각 줌인을 다가가는 연출 진행도에 맞춰 같이 움직임 (끄면 예전처럼 ViewfinderZoomSpeed로 따로 줌)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder")
	bool bSyncViewfinderFOVWithZoomIn = true;
	
	// 카메라를 눈앞으로 드는 동작을 보여주는 시간 (이후 뷰파인더로 들어감, 0이면 바로 들어감)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float CameraRaiseTime = 0.15f;

	// 카메라를 다 든 뒤, 시점이 손에 든 카메라 쪽으로 다가가면서 뷰파인더로 들어가는 연출 사용
	// (끄면 드는 동작이 끝나자마자 짧은 암전과 함께 바로 뷰파인더 화면 + 카메라 UI)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder")
	bool bZoomIntoHeldCamera = false;

	// 손에 든 카메라 쪽으로 다가가는 시간 (뷰파인더에 들어갈 때)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.01"))
	float ViewfinderZoomInTime = 0.35f;

	// 카메라를 내릴 때 원래 눈 위치로 빠지는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.01"))
	float ViewfinderZoomOutTime = 0.25f;

	// 눈을 갖다 댈 위치 (손에 든 카메라 메시 기준, 0이면 카메라 메시 기준점 = 카메라 소켓 위치)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder")
	FVector ViewfinderEyeOffset = FVector::ZeroVector;

	// 눈을 갖다 댈 위치에서 이만큼 뒤에서 멈춤 (cm, 카메라 메시 안으로 파고들지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0"))
	float ViewfinderEyeDistance = 8.f;

	// 카메라 쪽으로 이만큼 다가가면 팔(손가락)을 숨김 (0 ~ 1, 0이면 다가가기 시작하자마자 / 1이면 다 다가갔을 때)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Viewfinder", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ViewfinderHideArmsAlpha = 0.4f;

	// 대화 시 시점이 NPC 쪽으로 돌아가는 속도 (작을수록 천천히)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Conversation")
	float ConversationTurnSpeed = 5.f;

	// 대화 시 바라볼 NPC 뼈 (머리). 없으면 NPC 위치 + ConversationFocusHeight
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Conversation")
	FName ConversationFocusBone = TEXT("head");

	// 머리 뼈 위치에서 위로 올려 볼 높이 (cm, 머리 뼈는 목 위쪽이라 얼굴 높이에 맞춤)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Conversation")
	float ConversationFocusBoneOffset = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Conversation")
	float ConversationFocusHeight = 60.f;
	
	// 이 거리 안에서 대화 중인 NPC만 바라봄
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera|Conversation")
	float ConversationFocusMaxDistance = 600.f;
	
	// 대화 중 살짝 줄어드는 시야각 (대화에 집중되는 느낌, 0이면 줌 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Conversation")
	float ConversationZoomFOV = 10.f;
	
	// 1인칭 팔을 그릴 때 쓰는 시야각 (카메라 FOV와 별개라 줌인해도 팔은 그대로)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
    float FirstPersonArmsFOV = 70.f;
    
    // 1인칭 팔 크기 (작을수록 벽에 덜 파묻힘)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0.01", ClampMax = "1.0"))
    float FirstPersonArmsScale = 0.6f;
	
	// 1인칭으로 웅크리고 가만히 있을 때 팔 숨김 (손이 카메라 앞에 떠 보이는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	// [2026-12-15] 기본 끔 (수정 전 true): 숨기면 아래를 보고 있을 때 팔이 갑자기 사라져서. 손이 떠 보이면 다시 켜기
	bool bHideArmsWhileCrouched = false;

	// [2026-12-15] 위 팔 숨김을 앉기 / 일어서기 자세 전환에 맞춰 늦게 적용 (팔이 허공에서 툭 튀어나오는 것 방지). 0 / 0 = 수정 전 (바로 숨김 / 바로 보임)
	// 앉은 뒤 이 시간이 지나야 숨김 (그 전에 일어서면 계속 보임)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float CrouchArmsHideDelay = 0.3f;

	// 일어선 뒤 이 시간이 지나야 다시 보임 (팔이 아래에서 올라와 자리를 잡을 즈음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float StandArmsShowDelay = 0.35f;
	
	// 1인칭 눈 위치를 몸 앞쪽으로 당기는 거리 (목 / 머리 안쪽 단면이 보이지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	float FirstPersonCameraForwardOffset = 10.f;

	// 1인칭 눈이 벽 안으로 들어가지 않게 막는 구 크기 (cm). 웅크려 몸을 숙일 때 머리가 캡슐 밖으로 나가 벽을 뚫고 보이는 것 방지 (0이면 끔)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float FirstPersonCameraWallProbeRadius = 12.f;
	
	// 1인칭 카메라 높이를 애니메이션 머리 뼈 높이에 맞출지 (앉기 등 자세가 바뀌어도 눈 위치 유지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	bool bFirstPersonFollowHead = true;

	// 따라갈 머리 뼈 / 뼈 기준 눈 높이 보정 (뼈는 머리 아래쪽이라 살짝 위로)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	FName FirstPersonHeadBone = TEXT("head");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	float FirstPersonEyeOffset = 8.f;

	// 1인칭 몸 따라가기: 웅크렸을 때도 보정 릭을 끄고 카메라를 실제 머리의 앞뒤 / 좌우 위치로 옮김 (수납장 루팅 중에는 항상)
	// (보정 릭이 머리를 서 있을 때 눈높이에 붙잡아서, 앉으면 몸이 위로 늘어나고 카메라가 몸 안쪽에 들어가는 문제 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	bool bFollowBodyWhileCrouched = true;

	// 몸 따라가기가 켜지고 꺼지는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float BodyFollowBlendSpeed = 6.f;

	// 몸 따라가기 중 머리 위치를 따라가는 속도 (작을수록 부드럽게, 애니메이션이 바뀔 때 카메라가 튀지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float BodyFollowHeadInterpSpeed = 6.f;

	// 화면 흔들림 끔(헤드밥 꺼짐) + 웅크림(루팅 아님)일 때 카메라 높이가 머리 높이를 따라가는 속도
	// 작을수록 웅크려 걸을 때의 짧은 위아래 흔들림이 걸러짐 (CameraHeightInterpSpeed보다 작게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float StableCrouchEyeInterpSpeed = 1.5f;

	// 위 상황에서 목표 높이와 이 거리(cm) 이상 차이 나면 평소 속도(CameraHeightInterpSpeed)로 따라감
	// (웅크리기 시작처럼 큰 움직임은 늦지 않게, 걷기의 작은 흔들림만 느리게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float StableCrouchEyeFastFollowDistance = 8.f;

	// 몸 따라가기 중 머리의 좌우 움직임도 따라갈지 (끄면 앞뒤 숙임만 따라감, 웅크려 옆걸음 때 좌우로 흔들리는 것 방지)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson")
	bool bBodyFollowSideways = false;

	// [2026-12-15 앉기 위화감 수정] 웅크렸을 때(루팅 제외) 머리의 앞뒤 위치를 따라가는 비율
	// 1 = 수정 전과 동일. 1보다 작으면 아래를 볼 때 카메라가 몸 뒤로 빠져 가슴이 부풀어 보임 → 1 유지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0", ClampMax = "1"))
	float CrouchBodyFollowForwardScale = 1.f;

	// [2026-12-15 앉기 위화감 수정] 앉기 / 일어서기 직후(CrouchTransitionTime 동안) 카메라 높이가 따라가는 속도
	// 수정 전에는 CameraHeightInterpSpeed(10)를 그대로 씀. 원래대로 돌리려면 10
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float CrouchCameraHeightInterpSpeed = 3.f;	// 1차 5 → 2차 3 (가벼움 완화)

	// [2026-12-15 앉기 무게감] 앉기 / 일어서기 직후 카메라가 잠깐 더 내려갔다 돌아오는 깊이 (cm, 무릎에 체중이 실리는 느낌). 0 = 끔 (수정 전)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float CrouchCameraDip = 3.f;

	// 위 출렁임이 이어지는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0.05"))
	float CrouchCameraDipTime = 0.55f;

	// [2026-12-15] 1인칭에서 아래를 볼수록 눈을 앞으로 내미는 거리 (cm, 끝까지 내려다볼 때 최대). 고개를 숙이는 느낌 + 가슴이 코앞에서 부풀어 보이는 것 완화. 0 = 끔 (수정 전)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float LookDownForwardOffset = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float CrouchTransitionTime = 0.8f;

	// [2026-12-15 앉기 위화감 수정] 웅크렸을 때(루팅 제외) 머리 위치를 따라가는 속도
	// 수정 전에는 BodyFollowHeadInterpSpeed(6)를 그대로 씀. 원래대로 돌리려면 6
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|FirstPerson", meta = (ClampMin = "0"))
	float CrouchBodyFollowHeadInterpSpeed = 3.f;

	// ---------- 헤드밥 (1인칭) ----------

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob")
	bool bHeadBobEnabled = true;

	// 초당 흔들림 횟수 (걸음 수와 비슷하게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float WalkBobFrequency = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float SprintBobFrequency = 2.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float CrouchBobFrequency = 1.4f;

	// 위아래 흔들림 크기 (cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float WalkBobAmplitude = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float SprintBobAmplitude = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float CrouchBobAmplitude = 0.6f;

	// 좌우 흔들림 크기 (위아래 대비 비율)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float BobSideRatio = 0.5f;

	// 흔들림이 켜지고 꺼지는 / 상태별로 바뀌는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float BobBlendSpeed = 8.f;

	// 달릴 때만 추가되는 카메라 기울어짐 (도). 걸음마다 좌우로 기울고(Roll) 위아래로 끄덕임(Pitch) → 걷기와 확실히 구분
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float SprintBobRollAngle = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "0"))
	float SprintBobPitchAngle = 0.6f;

	// 달릴 때 위아래 / 좌우 흔들림 크기를 걷기 크기의 최소 몇 배로 (BP의 달리기 크기가 이보다 작아도 이만큼은 흔들림)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|HeadBob", meta = (ClampMin = "1"))
	float SprintBobMinWalkRatio = 1.8f;
	
	// 손전등 (스프링암 시작점 = 눈 높이에 부착, 바라보는 방향으로 회전)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<USpotLightComponent> FlashlightComponent;
	
	// 손에 든 손전등 모델 (켜져 있을 때만 보임)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<UStaticMeshComponent> FlashlightMesh;
	// 1인칭 손전등 팔 (카메라에 부착, 팔 전용 메시 + 손전등 애니메이션, 내 화면에서만 보임)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<USkeletalMeshComponent> FlashlightArmsMesh;

	// 1인칭 손전등 팔이 들고 있는 손전등 모델
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<UStaticMeshComponent> FirstPersonFlashlightMesh;
	
	// ---------- 손전등 ----------
	// 눈 위치 기준 손전등 위치 (X: 앞, Y: 오른쪽, Z: 위). 3인칭에서 내 몸에 가리지 않게 살짝 앞으로
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight")
	FVector FlashlightOffset = FVector(25.f, 10.f, -10.f);

	// 켜고 끌 때 소리 (비워두면 소리 없음)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<USoundBase> FlashlightToggleSound;
	
	// 손전등 모델을 붙일 손 소켓 (카메라는 오른손 hand_r)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight")
	FName FlashlightSocket = TEXT("hand_l");
	// 1인칭 손전등 팔이 재생할 애니메이션 (팩 원본 MM_Idle_Flashlight)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<UAnimationAsset> FlashlightArmsAnim;

	// 1인칭 손전등 팔이 보일 때 1인칭 전신 메시에서 숨길 팔 뼈 (겹쳐 보이지 않게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight")
	FName FlashlightArmBone = TEXT("upperarm_r");
	// ---------- 버프 화면 효과 ----------
	// 버프 시작 / 종료 시 효과가 완전히 켜지거나 꺼지는 데 걸리는 시간(초)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|BuffEffect", meta = (ClampMin = "0.01"))
	float BuffEffectBlendTime = 0.5f;

	// 포스트 프로세스 머티리얼의 강도 스칼라 파라미터 이름 (두 머티리얼 공통)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|BuffEffect")
	FName BuffPostProcessIntensityParam = TEXT("Intensity");

	// 이동속도 버프 포스트 프로세스 (Post Process 도메인 머티리얼). 비워두면 효과 없음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|BuffEffect")
	TObjectPtr<UMaterialInterface> MoveSpeedBuffPostProcessMaterial;

	// 버프가 완전히 적용됐을 때의 강도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|BuffEffect", meta = (ClampMin = "0"))
	float MoveSpeedBuffPostProcessIntensity = 1.f;

	// ---------- 이동 설정 ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	float WalkSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	float SprintSpeed = 550.f;

	// 이 속도 이상으로 움직이고 있어야 달리기로 판정 (제자리 Shift는 스태미나 소모 안 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	float MinSprintVelocity = 10.f;
	
	// 웅크렸을 때 이동 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	float CrouchSpeed = 150.f;

	// 웅크렸을 때 캡슐 절반 높이 (서 있을 때 96)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	float CrouchedHalfHeight = 60.f;

	// 웅크렸을 때 가속 / 감속 (작을수록 방향을 바꿀 때 한 번 멈췄다가 반대로 감)
	// A / D를 빠르게 번갈아 누르면 이동 방향이 순간적으로 뒤집혀 옆걸음 애니메이션이 촐싹거려 보이는 것 방지 (0이면 서 있을 때와 같은 값)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	float CrouchMaxAcceleration = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	float CrouchBrakingDeceleration = 600.f;

	// true: 한 번 누르면 웅크림 / 다시 누르면 일어섬
	// false: 누르고 있는 동안만 웅크림
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	bool bToggleCrouch = true;

	// 웅크리기 / 일어서기를 다시 누를 수 있기까지 시간 (초). C 연타로 앉았다 일어났다 촐싹거리는 것 방지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	// [2026-12-15] 0 = 쿨타임 없음 (수정 전 0.2). 연타해도 입력은 바로 받고, 자세 / 카메라는 지금 위치에서 이어서 움직임
	float CrouchToggleCooldown = 0.f;

	// [2026-12-15 앉기 위화감 수정] 줍는 동작 중 앉기 / 일어서기를 누르면 줍는 동작을 끊고 바로 적용
	// false = 수정 전과 동일 (줍는 동작이 끝날 때까지 기다렸다가 적용)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	bool bCancelPickupOnCrouchInput = true;

	// 위에서 줍는 동작을 끊을 때 빠지는 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	float PickupCancelBlendOutTime = 0.4f;	// 일어서기 블렌드(ABP_LCOPlayer BlendTime_1 = 0.4초)와 맞춤

	// 웅크렸을 때 발 / 무릎이 캡슐 밖으로 나가 벽에 박히면 몸 메시를 벽 반대쪽으로 살짝 밀어냄 (보이는 것만, 충돌 캡슐은 그대로)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	bool bPushMeshFromWallsWhileCrouched = true;

	// 벽에 박히는지 검사할 뼈
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch")
	TArray<FName> WallPushBones = { TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("ball_r"), TEXT("calf_l"), TEXT("calf_r") };

	// 뼈와 벽 사이에 남길 여유 (cm, 발 / 신발 두께)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	float WallPushBoneMargin = 8.f;

	// 최대로 밀어내는 거리 (cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0"))
	float WallPushMaxDistance = 30.f;

	// 밀어내고 돌아오는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|Crouch", meta = (ClampMin = "0.1"))
	float WallPushInterpSpeed = 12.f;

	// 감각 설정(최대 횟수 / 홀드 시간 / 사운드 / 독백)은 SenseComponent의 Details에서

	// ---------- 제자리 회전 ----------
	// 가만히 서서 화면을 돌리면 상체만 따라 돌고 다리는 그대로 있다가, 일정 각도를 넘으면 발을 옮기며 몸 전체가 돌아감

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	bool bEnableTurnInPlace = true;

	// 다리와 화면 방향이 이 각도 이상 벌어지면 회전 애니메이션 시작
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "10", ClampMax = "170"))
	float TurnInPlaceThreshold = 50.f;

	// 상체가 최대로 비틀어지는 각도 (넘으면 다리를 끌고 감)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "30", ClampMax = "180"))
	float TurnInPlaceMaxTwist = 90.f;

	// 회전 애니메이션 재생 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "0.1"))
	float TurnInPlacePlayRate = 1.f;

	// 움직이기 시작하면 다리를 몸 방향으로 맞추는 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "0.1"))
	float TurnInPlaceAlignSpeed = 10.f;

	// 이 속도 이하일 때만 제자리 회전
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "0"))
	float TurnInPlaceMaxSpeed = 10.f;

	// 상체 비틀기 비율 (1이면 상체가 화면 방향을 그대로 봄)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace", meta = (ClampMin = "0", ClampMax = "1"))
	float TurnInPlaceSpineTwistRatio = 1.f;

	// 회전 방향 부호 (메시 축이 반대면 -1)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	float TurnInPlaceRootYawSign = 1.f;

	// 회전 애니메이션 (45 / 90 / 135 / 180 순서). 애니메이션의 Force Root Lock은 켜 둬야 함 (몸 회전은 코드가 담당)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	TArray<TObjectPtr<UAnimSequence>> StandTurnLeftAnims;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	TArray<TObjectPtr<UAnimSequence>> StandTurnRightAnims;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	TArray<TObjectPtr<UAnimSequence>> CrouchTurnLeftAnims;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement|TurnInPlace")
	TArray<TObjectPtr<UAnimSequence>> CrouchTurnRightAnims;

	void UpdateTurnInPlace(float DeltaSeconds);
	void StartTurnInPlace(float TurnAngle);

private:
	ELCOViewMode ViewMode = ELCOViewMode::FirstPerson;

	// Shift를 누르고 있는지
	void SetupGamepadInput(UEnhancedInputComponent& Input);
	void RemoveGamepadInput();
	void RefreshGamepadBindings();
	void MoveWithGamepad(const FInputActionValue& Value);
	void StopGamepadMove();
	void LookWithGamepad(const FInputActionValue& Value);
	// 패드 달리기: 누르고 있는 동안만 (키보드 Shift와 같음)
	void StartGamepadSprint();
	void StopGamepadSprint();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> GamepadMappingContext;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> GamepadButtonActions;

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> GamepadInputSubsystem;
	bool bGamepadMoveActive = false;
	bool bGamepadSprint = false;
	bool bWantsToSprint = false;

	// 실제로 달리는 중인지
	bool bIsSprinting = false;
	bool bFlashlightOn = false;
	bool bFlashlightSuppressed = false;

	// SetFlashlightSuppressed로 잠깐 끈, 손전등에 붙은 빛들 (되돌릴 때 사용)
	TArray<TWeakObjectPtr<ULightComponent>> SuppressedAttachedLights;
	
	// 헤드밥 진행 상태
	float HeadBobTime = 0.f;
	float HeadBobAlpha = 0.f;
	float CurrentBobFrequency = 0.f;
	float CurrentBobAmplitude = 0.f;
	// 달리기 전용 기울어짐 진행도 0 ~ 1
	float SprintBobAlpha = 0.f;
	// 마지막으로 웅크리기 / 일어서기를 누른 시간 (연타 방지)
	float LastCrouchToggleTime = -100.f;
	// 실제로 앉거나 일어선 시각 (카메라 높이를 천천히 따라가는 데 씀)
	float LastCrouchChangeTime = -100.f;
	// 앉기 / 일어서기 출렁임 (ApplyCameraHeight에서 높이에 더함)
	float CrouchDipOffset = 0.f;
	// 앉아서 팔을 숨긴 상태 (일어선 뒤 StandArmsShowDelay 동안 유지)
	bool bArmsCrouchHidden = false;
	// 줍는 동안 누른 웅크리기 입력 (줍기가 끝나면 적용). bPendingCrouchState: true 웅크리기 / false 일어서기
	bool bHasPendingCrouch = false;
	bool bPendingCrouchState = false;
	// 벽 때문에 몸 메시를 밀어낸 양 (캐릭터 기준 좌표, 앞뒤 / 좌우만)
	FVector AppliedMeshWallPush = FVector::ZeroVector;
	// 화면 가운데 맞추기용 좌우 보정 (부드럽게)
	float CameraHoldCenterShift = 0.f;
	
	bool bCameraEquipped = false;
	bool bUVLightOn = false;

	// 캐릭터 그림자를 꺼 둔 상태인지 / 꺼 둔 컴포넌트 (다시 켤 때 원래 그림자가 있던 것만 되돌림)
	bool bCharacterShadowHidden = false;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> ShadowHiddenComponents;
	
	// 뷰파인더 줌 진행도 0 ~ 1
	float ViewfinderAlpha = 0.f;
	// 뷰파인더 화면에 들어가 있는지 (카메라를 다 든 뒤 true)
	bool bInViewfinder = false;
	// 손에 든 카메라 쪽으로 다가가는 연출 중인지 (끝나면 뷰파인더로 들어감)
	bool bEnteringViewfinder = false;
	// 손에 든 카메라 쪽으로 다가간 정도 0 ~ 1 (1이면 카메라에 눈을 댄 위치)
	float ViewfinderZoomInAlpha = 0.f;

	// 뷰파인더 줌 목표 (-1 = 최대 줌인, 0 = 기본 줌, 1 = 최대 줌아웃) / 부드럽게 따라가는 현재값
	float ViewfinderZoomOutTarget = 0.f;
	float ViewfinderZoomOutAlpha = 0.f;
	// 뷰파인더에 들어가기 직전 어두워지는 연출을 이미 시작했는지
	bool bViewfinderDipStarted = false;
	// BP에서 정한 손 카메라 원래 상대 위치 (보정값은 이 위에 더함)
	FTransform HeldCameraBaseRelative = FTransform::Identity;
	bool bHeldCameraBaseCaptured = false;
	// 카메라 든 팔 위치로 옮겨 간 정도 0 ~ 1 / BP에서 정한 1인칭 메시 원래 상대 위치
	float CameraHoldViewAlpha = 0.f;
	FTransform FirstPersonMeshBaseRelative = FTransform::Identity;
	bool bFirstPersonMeshBaseCaptured = false;
	FTimerHandle ViewfinderTimerHandle;

	// 카메라를 들기 전 시점 (내리면 이 시점으로 복귀)
	ELCOViewMode ViewModeBeforeCamera = ELCOViewMode::FirstPerson;
	
	// 지금 대화 중인 상대 (없으면 대화 중 아님)
	TWeakObjectPtr<AActor> ConversationTarget;

	// 대화 줌 진행도 0 ~ 1
	float ConversationAlpha = 0.f;
	// 내가 연 수납장 (닫히는 걸 감지해서 닫는 동작 재생)
	TWeakObjectPtr<ALCOContainer> OpenedContainer;
	// 수납장을 열면서 웅크렸는지 (원래 앉아 있었으면 false, 닫은 뒤 일어서기용)
	bool bCrouchedForContainer = false;
	// 여는 동작이 있는 수납장을 루팅 중인지 (열 때 true, 닫는 동작까지 끝나면 false)
	bool bLootingContainer = false;
	// 1인칭 몸 따라가기 진행도 0 ~ 1 (웅크림 / 수납장 루팅 중 1)
	float BodyFollowAlpha = 0.f;
	// 서 있을 때 가속 / 감속 (BeginPlay에서 이동 컴포넌트 값을 기억, 일어설 때 복구)
	float StandingMaxAcceleration = 0.f;
	float StandingBrakingDeceleration = 0.f;
	// 몸 따라가기용 머리 앞뒤 / 좌우 위치 (몸 기준, 부드럽게 따라간 값)
	FVector SmoothedHeadOffset = FVector::ZeroVector;
	bool bHeadOffsetInitialized = false;
	// 지금 1인칭 팔을 숨긴 상태인지 (바뀔 때만 숨김 / 보임 처리)
	bool bFirstPersonArmsHidden = false;
	
	// 현재 카메라 높이 (부드럽게 바뀌는 중간값)
	float CurrentCameraHeight = 0.f;

	// 제자리 회전 상태: 다리가 바라보는 월드 Yaw / 캐릭터 대비 차이
	float TurnBodyYaw = 0.f;
	bool bTurnBodyYawInitialized = false;
	float TurnYawOffset = 0.f;
	bool bTurningInPlace = false;
	float TurnTime = 0.f;
	float TurnStartBodyYaw = 0.f;
	float TurnAngle = 0.f;
	// 지금 재생 중인 회전 애니메이션이 웅크리기용인지 (도중에 일어서거나 앉으면 회전을 끊음)
	bool bTurnAnimCrouched = false;
	// 회전 애니메이션 root 회전 진행 곡선 (0 ~ 1, 균등 간격 샘플)
	TArray<float> TurnProgressCurve;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurrentTurnAnim;

	// 이동속도 버프 증가량 (버프 없으면 0)
	float MoveSpeedBonus = 0.f;

	// 최대 스태미나 버프 증가량 (버프 없으면 0)
	int32 MaxStaminaBonus = 0;

	// 최대 스태미나 버프 적용 전 원래 최대치
	int32 BaseMaxStamina = 0;

	struct FTimedBuffEntry
	{
		FName SourceID;
		float Amount;
		double EndTime;
	};
	TArray<FTimedBuffEntry> MoveSpeedBuffs;
	TArray<FTimedBuffEntry> StaminaRegenBuffs;
	void RefreshTimedBuffs();
	static float GetBuffRemainingTime(const TArray<FTimedBuffEntry>& Buffs, double Now);
	FTimerHandle MaxStaminaBuffTimer;

	// 헤어 strands가 꺼진 설정(r.HairStrands.Strands 0)에서는 플레이어 헤어를 카드 LOD로 고정
	// (플레이어 헤어는 LOD0~1이 strands라 그대로 두면 안 보임)
	// Hair_S_SweptUp은 카드 메시가 LOD1 / LOD3에만 있음 (LOD1은 strands 타입이라 안 보임, LOD2는 카드 타입인데 메시가 없음)
	static constexpr int32 HairCardsFallbackLOD = 3;
	void RefreshHairCardsFallback();
	FTimerHandle HairCardsFallbackTimer;
	int32 AppliedHairForcedLOD = -2;
	

	// 버프 화면 효과 진행도 (0 ~ 1)
	float MoveSpeedBuffAlpha = 0.f;
	float MaxStaminaBuffAlpha = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MoveSpeedBuffPostProcessMID;

};

// 제자리 회전 값을 ABP_LCOPlayer AnimGraph에서 노드 하나로 바로 읽는 함수 (입력 핀 없음)
// 애님 그래프는 함수 라이브러리 함수만 멀티스레드 업데이트에서 안전한 호출로 인정해서 따로 둠
UCLASS()
class LASTCHECKOUT_API ULCOTurnInPlaceAnimLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 다리(몸 아래쪽)가 캐릭터 방향에서 얼마나 돌아가 있는지 (도). 카메라만 돌리고 다리는 그대로일 때 생김
	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static float GetAnimTurnYawOffset(const UObject* AnimContext);

	// 몸 전체를 다리 방향으로 돌리는 값 (root 본 Modify Bone, 컴포넌트 공간 더하기)
	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static FRotator GetAnimTurnRootRotation(const UObject* AnimContext);

	// 상체를 다시 카메라 쪽으로 비트는 값 (spine_01 / 02 / 03 Modify Bone에 똑같이 연결, 셋이 나눠서 비틂)
	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static FRotator GetAnimTurnSpineRotation(const UObject* AnimContext);

	// 제자리 회전 애니메이션 재생 중인지 (Blend Poses by Bool)
	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static bool GetAnimIsTurningInPlace(const UObject* AnimContext);

	// 재생할 회전 애니메이션 / 재생 위치 (Sequence Evaluator의 Sequence / Explicit Time)
	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static UAnimSequenceBase* GetAnimTurnSequence(const UObject* AnimContext);

	UFUNCTION(BlueprintPure, Category = "LCO|Anim|TurnInPlace", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimContext", HidePin = "AnimContext"))
	static float GetAnimTurnTime(const UObject* AnimContext);

private:
	static const ALCOPlayerCharacter* GetOwnerCharacter(const UObject* AnimContext);
};
