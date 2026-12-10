#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LCOQuickSlotComponent.generated.h"

class UInputAction;
class UInputMappingContext;
class UInventoryComponent;
class ULCOQuickSlotWidget;
class APlayerController;
class AController;
class APawn;
class AActor;
class USoundBase;
struct FItemData;
enum class ELCOHeldLightState : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOQuickSlotsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOQuickSlotItemUsed, int32, SlotIndex, FName, ItemID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOCameraEquipChanged, bool, bEquipped);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOUVLightChanged, bool, bOn);

/**
 * 퀵슬롯 컴포넌트 (2026-11-25 Q 휠 8칸 구조)
 * - BP_LCOPlayerCharacter에 붙어 있음
 * - Q 꾹 누르기: 원형 휠(WBP_QuickSlotWheel) 표시 + 시간 느려짐 → 마우스 방향으로 선택 → 떼면 사용
 *   휠 8칸 (위쪽 0도, 시계 방향, 칸마다 45도)
 *     0도 맨손 / 315도 카메라 / 45도 손전등 (위쪽 3칸 고정) / 90·135·180·225·270도 소비 아이템 1~5
 *   맨손 칸 = 손에 든 것을 모두 내려놓음 (카메라 내림 + 손전등 / UV 끔). 휠 가운데에서 떼면 아무것도 안 하고 닫힘
 * - 손전등(또는 UV)이 켜진 상태에서 마우스 휠(UVLightKeyAction) = 일반 손전등 ↔ UV 라이트 전환
 * - 카메라를 든 상태에서만 CaptureAction(좌클릭)으로 촬영
 * - 소비 아이템 5칸: 손으로 등록 / 교체하지 않음. 새로 얻은 소비 아이템은 빈 칸에 자동 등록, 다 쓴 칸은 자동으로 비움
 *   (효과 있는 소비 아이템이 5종이라 전부 들어감)
 * - 화면 HUD(평소 표시되던 1~4 칸)와 숫자키 1·2·3은 없앰. 왼쪽 아래에는 직감 / 필름 상태만 표시
 *
 * 소비 슬롯 인덱스: 0~4 (화면 표시 1~5), 휠 인덱스: 0 맨손 / 1 카메라 / 2 손전등 / 3~7 소비 1~5
 */
UCLASS(Config = Game, ClassGroup = (LCO), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOQuickSlotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOQuickSlotComponent();

	// 소비 아이템 칸 수
	static constexpr int32 NumSlots = 5;

	// 휠 칸 (고정 3 + 소비 5)
	static constexpr int32 WheelBareHandIndex = 0;
	static constexpr int32 WheelCameraIndex = 1;
	static constexpr int32 WheelFlashlightIndex = 2;
	static constexpr int32 WheelConsumableStart = 3;
	static constexpr int32 NumWheelEntries = 8;

	// 휠 칸의 중심 각도 (위쪽 0도, 시계 방향)
	static float GetWheelEntryAngle(int32 WheelIndex);

	// 휠 인덱스 → 소비 슬롯 인덱스 (고정 칸이면 INDEX_NONE)
	static int32 WheelToSlotIndex(int32 WheelIndex)
	{
		return (WheelIndex >= WheelConsumableStart && WheelIndex < NumWheelEntries) ? WheelIndex - WheelConsumableStart : INDEX_NONE;
	}

	// ---------- 소비 슬롯 등록 (자동 등록 / 세이브 불러오기용) ----------

	// 퀵슬롯에 넣을 수 있는 아이템인지 (효과가 있는 소비 아이템만 true)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool CanAssignItem(FName ItemID) const;

	// 슬롯에 아이템 등록 (세이브 불러오기에서 순서 복원용). 다른 슬롯에 같은 아이템이 있으면 그 슬롯은 비움. ItemID가 None이면 비우기
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool AssignSlot(int32 SlotIndex, FName ItemID);

	// ---------- 조회 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	FName GetSlotItem(int32 SlotIndex) const;

	// 해당 아이템이 등록된 슬롯 인덱스 (없으면 -1)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	int32 FindSlotOfItem(FName ItemID) const;

	// 슬롯 아이템의 현재 보유 수량 (인벤토리 기준)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	int32 GetSlotItemCount(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool IsWheelOpen() const { return bWheelOpen; }
	bool IsUsingGamepadWheel() const { return bWheelOpen && bGamepadWheel; }

	void BindGamepadInput(class UEnhancedInputComponent& Input, class UInputMappingContext& Mapping,
		TMap<FName, TObjectPtr<UInputAction>>& ButtonActions);

	// 휠을 취소로 닫음 (선택 실행 없음, 시점 고정·슬로우 해제). 일시정지 메뉴를 열 때 사용
	void CancelWheel();

	UInventoryComponent* GetInventory() const;
	const FItemData* GetSlotItemData(int32 SlotIndex) const;

	FName GetCameraItemID() const { return CameraItemID; }
	FName GetFlashlightItemID() const { return FlashlightItemID; }
	FName GetUVLightItemID() const { return UVLightItemID; }

	// 손전등 / UV 라이트를 가지고 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Light")
	bool HasFlashlight() const;

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Light")
	bool HasUVLight() const;

	// 일반 손전등이나 UV 라이트 중 하나라도 켜져 있는지
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Light")
	bool IsAnyLightOn() const;

	// 손전등 칸을 고를 때 UV로 켤지 (마우스 휠로 마지막에 고른 모드)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Light")
	bool IsUVModeSelected() const { return bUVModeSelected; }

	// ---------- 사용 ----------

	// 소비 슬롯 사용. 보유 수량이 있을 때만 성공 → OnQuickSlotItemUsed 브로드캐스트
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool UseSlot(int32 SlotIndex);

	// 휠 칸 사용 (카메라 들기·내리기 / 손전등 켜기·끄기 / 소비 아이템 사용)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool UseWheelEntry(int32 WheelIndex);

	// 인벤토리 창 [사용] 버튼용: 슬롯 없이 아이템 사용
	// 성공하면 퀵슬롯 사용과 같은 소리 + OnQuickSlotItemUsed(SlotIndex = INDEX_NONE) → 버프 UI도 같이 동작
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool UseItemFromInventory(FName ItemID);

	// 소비 아이템 공용 사용 소리 (퀵슬롯 / 인벤토리 공통). 비워두면 소리 없음
	// 아이템별 소리(DT_ItemData의 UseSound)가 있으면 그쪽을 먼저 씀
	// Config/DefaultGame.ini [/Script/LastCheckOut.LCOQuickSlotComponent] ItemUseSound=... 에서 지정
	// (캐릭터 BP를 고치지 않으려고 Config로 둠. 에디터에서는 읽기만 가능)
	UPROPERTY(Config, VisibleAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	TSoftObjectPtr<USoundBase> ItemUseSound;

	// ---------- 카메라 ----------

	// 카메라 들기 / 내리기
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Camera")
	void SetCameraEquipped(bool bEquip);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Camera")
	bool IsCameraEquipped() const { return bCameraEquipped; }

	// 연출 중 카메라 사용 금지 (이유별로 켜고 끔, 하나라도 켜져 있으면 금지). 금지하면 들고 있던 카메라도 내림
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Camera")
	void SetCameraBlocked(FName Reason, bool bBlocked);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Camera")
	bool IsCameraBlocked() const { return CameraBlockReasons.Num() > 0; }

	// ---------- 손전등 / UV 라이트 ----------

	ELCOHeldLightState CaptureHeldLightState() const;
	void RestoreHeldLightState(ELCOHeldLightState State);

	// 손전등 칸 사용: 불이 켜져 있으면 끄고, 꺼져 있으면 마지막 모드(일반 / UV)로 켬
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Light")
	void ToggleLight();

	// 켜져 있는 불을 일반 ↔ UV로 전환 (마우스 휠). 꺼져 있거나 UV 라이트가 없으면 무시
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Light")
	void SwitchLightMode();

	// UV 라이트 켜기 / 끄기 (켜면 일반 손전등은 꺼짐). UV 라이트 아이템이 없으면 켜지지 않음
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|UVLight")
	void SetUVLightEquipped(bool bOn);

	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|UVLight")
	void ToggleUVLight() { SetUVLightEquipped(!bUVLightOn); }

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|UVLight")
	bool IsUVLightOn() const { return bUVLightOn; }

	// 휠 위젯 다시 그리기 (인벤토리 수량이 바뀐 뒤 호출하면 즉시 반영)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void RefreshWidgets();

	// 연출(인트로, 컷신) 중 휠 막기. true면 휠이 열리지 않고 열려 있던 휠은 닫힘 (예전 HUD 숨김 함수 이름 유지)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetHUDHiddenByCutscene(bool bHidden);

	// ---------- 델리게이트 ----------

	// 소비 슬롯 등록/교체/해제 시
	UPROPERTY(BlueprintAssignable, Category = "LCO|QuickSlot")
	FOnLCOQuickSlotsChanged OnQuickSlotsChanged;

	// 소비 아이템 사용 성공 시 (효과는 UseItem에서 처리됨, 여기선 사운드/연출 등)
	UPROPERTY(BlueprintAssignable, Category = "LCO|QuickSlot")
	FOnLCOQuickSlotItemUsed OnQuickSlotItemUsed;

	// 카메라 들기 / 내리기 시 (카메라 UI 뷰파인더, 캐릭터 애니메이션 등에서 구독)
	UPROPERTY(BlueprintAssignable, Category = "LCO|QuickSlot|Camera")
	FOnLCOCameraEquipChanged OnCameraEquipChanged;

	// UV 라이트 켜기 / 끄기 시 (효과음, UI 등에서 구독)
	UPROPERTY(BlueprintAssignable, Category = "LCO|QuickSlot|UVLight")
	FOnLCOUVLightChanged OnUVLightChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 입력 (BP 클래스 디폴트에서 지정) ----------

	// Q 키 액션 (Value Type: Digital(bool), Trigger는 비워둘 것 - 누르는 동안 매 프레임 Triggered 필요)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> QuickSlotAction;

	// 퀵슬롯 전용 IMC (Q / 마우스 휠 매핑)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputMappingContext> QuickSlotMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	int32 MappingContextPriority = 1;

	// 카메라를 든 상태에서 촬영 키 (예: 마우스 좌클릭). 맨손일 때는 무시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> CaptureAction;

	// 불이 켜진 상태에서 일반 ↔ UV 전환 (IA_UVLightKey, IMC_QuickSlot에서 마우스 휠 위 / 아래)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> UVLightKeyAction;

	// ---------- 손전등 / UV 라이트 ----------

	// 손전등 아이템 ID (DT_ItemData 행 이름). 이 아이템이 있어야 손전등 칸을 쓸 수 있음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Light")
	FName FlashlightItemID = TEXT("Flashlight");

	// UV 라이트 액터 (BP_UVFlashlight, SetUVLightOn(bool) 함수가 있어야 함)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	TSubclassOf<AActor> UVLightClass;

	// UV 라이트 아이템 ID (DT_ItemData 행 이름). 이 아이템이 인벤토리에 있어야 켤 수 있음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	FName UVLightItemID = TEXT("UVLight");

	// UV 라이트 액터에서 호출할 켜기/끄기 함수 이름 (bool 파라미터 1개)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	FName UVLightSwitchFunctionName = TEXT("SetUVLightOn");

	// UV 라이트 켜기 / 끄기 소리 (2D). 기본: SFX_Item_FlashlightSwitch (일반 손전등과 같은 소리)
	// 일반 ↔ UV 전환 때는 캐릭터 손전등 소리가 이미 울리므로 생략
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	TSoftObjectPtr<USoundBase> UVLightSwitchSound;

	// 켤 때 피치
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float UVLightOnPitch = 1.f;

	// 끌 때 피치 (살짝 낮게)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float UVLightOffPitch = 0.85f;

	// ---------- 카메라 ----------

	// 카메라 아이콘 / 이름용 DT_ItemData 행 이름 (인벤토리에는 넣지 않음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Camera")
	FName CameraItemID = TEXT("Camera");

	// 뷰파인더에 들어간 뒤 이 시간(초)이 지나야 촬영 가능 (화면 밝아짐·UI 표시 전 셔터 방지)
	// 뷰파인더에 들어가기 전(카메라 드는 중)에는 항상 촬영 불가. 막힌 입력은 버림
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Camera", meta = (ClampMin = "0.0"))
	float CaptureReadyDelay = 0.5f;

	// ---------- 위젯 ----------

	// Q 꾹 눌렀을 때 원형 휠 (WBP_QuickSlotWheel)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	TSubclassOf<ULCOQuickSlotWidget> WheelWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	int32 WheelZOrder = 4;

	// ---------- 사운드 (비워 두면 소리 없음. 일시정지 중에도 들리는 UI 사운드로 재생) ----------

	// Q 휠 열기
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Sound")
	TObjectPtr<USoundBase> WheelOpenSound;

	// 휠에서 고른 칸이 바뀔 때 (틱 소리)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Sound")
	TObjectPtr<USoundBase> WheelHoverSound;

	// 휠에서 칸을 고르고 Q를 뗐을 때
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Sound")
	TObjectPtr<USoundBase> WheelConfirmSound;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Sound", meta = (ClampMin = "0.0"))
	float SoundVolume = 1.f;

	// ---------- 휠 설정 ----------

	// 휠이 열려 있는 동안 게임 속도 (1 = 정상)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float WheelTimeDilation = 0.3f;

	// 이 거리 이상 마우스를 움직여야 선택됨 (중앙 근처에서 떼면 맨손)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "0.0"))
	float SelectDeadZone = 8.f;

	// 가상 커서 최대 반경 (반대 방향으로 빨리 전환되도록 제한)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "1.0"))
	float WheelCursorMaxRadius = 30.f;

	// 등록된 소비 슬롯 아이템 (테스트용으로 디폴트 값 지정 가능)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	TArray<FName> SlotItemIDs;

private:
	bool IsActionRestricted() const;
	bool IsQuickSlotInputBlocked() const;
	// Input-only wrapper keeps public UseSlot calls compatible with scripted item use.
	bool UseSlotFromInput(int32 SlotIndex);
	// 컨트롤러 확보 → 입력 바인딩 + 위젯 생성
	void TrySetupForController(AController* NewController);

	// 카메라를 든 상태에서 촬영 키 입력
	void HandleCapturePressed();

	// 마우스 휠: 일반 ↔ UV
	void HandleLightModeInput();

	// 캐릭터 손전등이 켜지면 UV 라이트는 끔 (둘이 동시에 켜지지 않도록)
	UFUNCTION()
	void HandleFlashlightToggled(bool bFlashlightOn);

	// 캐릭터 뷰파인더 들어감 / 나옴 → 들어간 시각 기록 (CaptureReadyDelay 기준)
	UFUNCTION()
	void HandleViewfinderChanged(bool bInViewfinder);

	// 지금 촬영 입력을 받을 수 있는지 (뷰파인더 안 + CaptureReadyDelay 지남)
	bool IsCaptureReady() const;

	// UV 라이트 액터 (처음 켤 때 스폰해서 손전등 위치에 부착)
	AActor* GetOrSpawnUVLight();

	// UV 라이트 액터의 SetUVLightOn(bool) 블루프린트 함수 호출
	void CallUVLightSwitch(AActor* UVLight, bool bOn) const;

	// UV 라이트 소리 (bSuppressUVLightSound면 생략)
	void PlayUVLightSound(bool bOn) const;

	// 일반 손전등 켜기 / 끄기 (캐릭터)
	void SetFlashlightOn(bool bOn);
	bool IsFlashlightOn() const;

	UFUNCTION()
	void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	// 인벤토리 OnInventoryChanged → 수량/아이콘 즉시 갱신
	UFUNCTION()
	void HandleInventoryChanged();

	// 수량 0이 된 슬롯 비우기 + 새로 획득한 소비 아이템 자동 등록. 바뀐 게 있으면 true
	bool AutoAssignFromInventory();

	void BindOwnerEvents();
	void UnbindOwnerEvents();

	void CreateWidgets(APlayerController* PC);
	void RemoveWidgets();

	// Q 입력
	void HandleWheelStarted();
	void HandleWheelTriggered();
	void HandleWheelCompleted();
	void HandleWheelCanceled();

	void HandleGamepadWheelStarted();
	void HandleGamepadWheelTriggered();
	void HandleGamepadWheelCompleted();
	void HandleGamepadWheelCanceled();
	void HandleGamepadLightMode();
	bool IsWheelEntryAvailable(int32 WheelIndex) const;
	int32 GetWheelEntryForDirection(const FVector2D& Direction) const;
	void UpdateWheelSelection(int32 NewIndex);
	void OpenWheel(bool bFromGamepad = false);
	void CloseWheel(bool bUseSelected);

	void PlayUISound(USoundBase* Sound) const;

	bool IsValidSlotIndex(int32 SlotIndex) const { return SlotIndex >= 0 && SlotIndex < NumSlots; }

	// 사용 소리 재생 (소비 아이템만): 아이템별 UseSound → 없으면 ItemUseSound
	void PlayItemUseSound(FName ItemID) const;
	void NotifySlotsChanged();

	UPROPERTY(Transient)
	TObjectPtr<ULCOQuickSlotWidget> WheelWidget;

	// 스폰한 UV 라이트 액터
	UPROPERTY(Transient)
	TObjectPtr<AActor> UVLightActor;

	TWeakObjectPtr<APlayerController> CachedPC;

	bool bWheelOpen = false;
	bool bGamepadWheel = false;
	bool bGamepadStickArmed = false;
	bool bSuppressWheelUntilRelease = false;
	bool bUVLightOn = false;
	bool bUVModeSelected = false;
	// true인 동안 UV 소리 생략 (일반 ↔ UV 전환, 정리 중)
	bool bSuppressUVLightSound = false;
	// 이번에 휠을 연 동안 마우스 휠로 불 모드를 바꿨는지 (바꿨으면 손전등 칸에서 떼도 불을 끄지 않음)
	bool bLightModeChangedInWheel = false;
	bool bCameraEquipped = false;

	// 연출 중 휠 막힘
	bool bWheelBlockedByCutscene = false;

	TSet<FName> CameraBlockReasons;

	// 뷰파인더에 들어간 시각 (실제 시간, 초). 나오면 -1
	double ViewfinderEnteredTime = -1.0;

	// 휠이 열린 동안 누적한 마우스 이동량
	FVector2D WheelCursor = FVector2D::ZeroVector;

	// 지금 고른 휠 칸 (INDEX_NONE = 가운데)
	int32 SelectedWheelIndex = INDEX_NONE;
};
