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

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLCOQuickSlotsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLCOQuickSlotItemUsed, int32, SlotIndex, FName, ItemID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOCameraEquipChanged, bool, bEquipped);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLCOUVLightChanged, bool, bOn);

/**
 * 퀵슬롯(1~5) 컴포넌트
 * - BP_PlayerCharacter에 Add Component로 붙여서 사용 (캐릭터 / 컨트롤러 C++ 수정 없음)
 * - 슬롯 순서 등록: 인벤토리 UI에서 AssignSlot / SwapSlots / ClearSlot 호출
 * - Q 꾹 누르기: 원형 휠 표시 + 시간 느려짐 → 마우스 방향으로 선택 → 떼면 사용
 * - 평소엔 HUD 표시, 달리는 동안엔 숨김 (캐릭터 OnSprintStarted / OnWalkStarted 자동 바인딩)
 * - 인벤토리 / 대화창이 열려 있는 동안에도 HUD 숨김 (0.1초마다 확인)
 * - 사용 시 InventoryComponent::UseItem 호출 (효과·소모는 인벤토리에서 처리), 성공하면 OnQuickSlotItemUsed
 * - 인벤토리 OnInventoryChanged 자동 바인딩 → 수량 즉시 갱신
 * - 소비 아이템(Consumable)만 등록 가능
 * - 소비 아이템을 새로 획득하면 빈 슬롯에 자동 등록 (bAutoAssignConsumables), 다 쓴 슬롯은 자동으로 비움
 * - 인벤토리 창에서 드래그 앤 드롭으로 등록 / 순서 교체 / 해제 (LCOQuickSlotDragOperation)
 * - 1번 칸은 카메라 고정 (bPinCameraToFirstSlot): 등록 / 해제 / 교체 / 드래그 불가
 *   휠에서 1번 선택 = 카메라 들기(촬영 모드), 휠 가운데에서 떼기 = 맨손
 *   카메라를 든 상태에서만 CaptureAction(예: 좌클릭)으로 촬영
 *
 * [장비 숫자키]
 * - 1: 카메라 / 2: 손전등 / 3: UV 라이트
 * - UV 라이트와 손전등은 동시에 켜지지 않음 (하나를 켜면 다른 하나는 꺼짐)
 * - UV 라이트는 BP_UVFlashlight(UVLightClass)를 처음 켤 때 스폰해서 손전등 위치에 부착
 *
 * 슬롯 인덱스: 0~4 (화면 표시 1~5)
 * 휠 방향:     위=1번, 오른쪽=2번, 아래=3번, 왼쪽=4번, 오른쪽 위=5번
 */
UCLASS(Config = Game, ClassGroup = (LCO), meta = (BlueprintSpawnableComponent))
class LASTCHECKOUT_API ULCOQuickSlotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULCOQuickSlotComponent();

	// 퀵슬롯(1~5) 컴포넌트

	// 슬롯 인덱스: 0~4 (화면 표시 1~5)
	// 휠 방향: 위=1번, 오른쪽=2번, 아래=3번,
	//          왼쪽=4번, 오른쪽 위=5번
	static constexpr int32 NumSlots = 5;

	// ---------- 슬롯 등록 (인벤토리 UI에서 호출) ----------

	// 퀵슬롯에 넣을 수 있는 아이템인지 (소비 아이템 + BuffType이 None이 아닌 것만 true)
	// 카메라 필름처럼 직접 사용하지 않는 소비 아이템은 BuffType = None으로 두면 제외됨
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool CanAssignItem(FName ItemID) const;

	// 고정 칸인지 (카메라 고정 시 인덱스 0 = 화면 1번). 등록 / 해제 / 교체 / 드래그 불가
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool IsPinnedSlot(int32 SlotIndex) const;

	// 슬롯에 아이템 등록 다른 슬롯에 같은 아이템이 있으면 그 슬롯은 비움. ItemID가 None이면 비우기
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool AssignSlot(int32 SlotIndex, FName ItemID);

	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void ClearSlot(int32 SlotIndex);

	// 두 슬롯 순서 교체
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SwapSlots(int32 SlotA, int32 SlotB);

	// ---------- 조회 ----------

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	FName GetSlotItem(int32 SlotIndex) const;

	// 해당 아이템이 등록된 슬롯 인덱스 (없으면 -1)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	int32 FindSlotOfItem(FName ItemID) const;

	// 슬롯 아이템의 현재 보유 수량 (인벤토리 기준)
	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	int GetSlotItemCount(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool IsWheelOpen() const { return bWheelOpen; }

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot")
	bool IsSprinting() const { return bIsSprinting; }

	UInventoryComponent* GetInventory() const;
	const FItemData* GetSlotItemData(int32 SlotIndex) const;

	// ---------- 사용 ----------

	// 보유 수량이 있을 때만 성공 → OnQuickSlotItemUsed 브로드캐스트
	// 고정 칸(카메라)이면 카메라 들기
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool UseSlot(int32 SlotIndex);

	// 인벤토리 창 [사용] 버튼용: 슬롯 없이 아이템 사용
	// 성공하면 퀵슬롯 사용과 같은 소리 + OnQuickSlotItemUsed(SlotIndex = INDEX_NONE) → 버프 UI도 같이 동작
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	bool UseItemFromInventory(FName ItemID);

	// 소비 아이템 사용 소리 (퀵슬롯 / 인벤토리 공통). 비워두면 소리 없음
	// Config/DefaultGame.ini [/Script/LastCheckOut.LCOQuickSlotComponent] ItemUseSound=... 에서 지정
	// (캐릭터 BP를 고치지 않으려고 Config로 둠. 에디터에서는 읽기만 가능)
	UPROPERTY(Config, VisibleAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	TSoftObjectPtr<USoundBase> ItemUseSound;

	// ---------- 카메라 (1번 고정 칸) ----------

	// 카메라 들기 / 내리기 (휠에서 1번 선택 = 들기, 휠 가운데에서 떼기 = 맨손)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Camera")
	void SetCameraEquipped(bool bEquip);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Camera")
	bool IsCameraEquipped() const { return bCameraEquipped; }

	// 연출 중 카메라 사용 금지 (이유별로 켜고 끔, 하나라도 켜져 있으면 금지). 금지하면 들고 있던 카메라도 내림
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|Camera")
	void SetCameraBlocked(FName Reason, bool bBlocked);

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|Camera")
	bool IsCameraBlocked() const { return CameraBlockReasons.Num() > 0; }

	// ---------- UV 라이트 (숫자키 3) ----------

	// UV 라이트 켜기 / 끄기 (켜면 일반 손전등은 꺼짐). UV 라이트 아이템이 없으면 켜지지 않음
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|UVLight")
	void SetUVLightEquipped(bool bOn);

	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot|UVLight")
	void ToggleUVLight() { SetUVLightEquipped(!bUVLightOn); }

	UFUNCTION(BlueprintPure, Category = "LCO|QuickSlot|UVLight")
	bool IsUVLightOn() const { return bUVLightOn; }
	
	FName GetUVLightItemID() const { return UVLightItemID; }

	// ---------- 달리기 상태 ----------

	// 달리기 상태 변경 (캐릭터 델리게이트로 자동 호출됨, BP에서 직접 호출해 테스트도 가능)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void HandleSprintStateChanged(bool bInIsSprinting);

	// HUD / 휠 위젯 다시 그리기 (인벤토리 수량이 바뀐 뒤 호출하면 즉시 반영)
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void RefreshWidgets();

	// 연출(인트로, 컷신) 중 HUD 숨김. true면 다른 조건과 상관없이 숨김
	UFUNCTION(BlueprintCallable, Category = "LCO|QuickSlot")
	void SetHUDHiddenByCutscene(bool bHidden);

	// ---------- 델리게이트 ----------

	// 슬롯 등록/교체/해제 시
	UPROPERTY(BlueprintAssignable, Category = "LCO|QuickSlot")
	FOnLCOQuickSlotsChanged OnQuickSlotsChanged;

	// 휠에서 아이템 사용 성공 시 (효과는 UseItem에서 처리됨, 여기선 사운드/연출 등)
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

	// 퀵슬롯 전용 IMC (Q 매핑). 비워두면 기존 IMC에 Q를 직접 추가해야 함
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputMappingContext> QuickSlotMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	int32 MappingContextPriority = 1;

	// 카메라를 든 상태에서 촬영 키 (예: 마우스 좌클릭). 맨손일 때는 무시
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> CaptureAction;

	// 숫자키 1: 카메라 장착
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> CameraKeyAction;

	// 숫자키 2: 손전등 켜기 / 끄기
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> FlashlightKeyAction;

	// 숫자키 3: UV 라이트 켜기 / 끄기
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Input")
	TObjectPtr<UInputAction> UVLightKeyAction;

	// ---------- UV 라이트 ----------

	// UV 라이트 액터 (BP_UVFlashlight, SetUVLightOn(bool) 함수가 있어야 함)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	TSubclassOf<AActor> UVLightClass;

	// UV 라이트 아이템 ID (DT_ItemData 행 이름). 이 아이템이 인벤토리에 있어야 켤 수 있음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	FName UVLightItemID = TEXT("UVLight");

	// UV 라이트 액터에서 호출할 켜기/끄기 함수 이름 (bool 파라미터 1개)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|UVLight")
	FName UVLightSwitchFunctionName = TEXT("SetUVLightOn");
	
	// ---------- 카메라 고정 칸 ----------

	// 1번 칸에 카메라 고정
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Camera")
	bool bPinCameraToFirstSlot = true;

	// 카메라 아이콘 / 이름용 DT_ItemData 행 이름 (인벤토리에는 넣지 않음)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Camera")
	FName CameraItemID = TEXT("Camera");

	// ---------- 위젯 ----------

	// 평소에 보이는 1~4 HUD, 달리는 동안엔 숨김 (WBP_QuickSlotHUD)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	TSubclassOf<ULCOQuickSlotWidget> HUDWidgetClass;

	// Q 꾹 눌렀을 때 원형 휠 (WBP_QuickSlotWheel)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	TSubclassOf<ULCOQuickSlotWidget> WheelWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	int32 HUDZOrder = 1;

	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Widget")
	int32 WheelZOrder = 4;

	// ---------- 휠 설정 ----------

	// 휠이 열려 있는 동안 게임 속도 (1 = 정상)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float WheelTimeDilation = 0.3f;

	// 이 거리 이상 마우스를 움직여야 선택됨 (중앙 근처에서 떼면 취소)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "0.0"))
	float SelectDeadZone = 8.f;

	// 가상 커서 최대 반경 (반대 방향으로 빨리 전환되도록 제한)
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot|Wheel", meta = (ClampMin = "1.0"))
	float WheelCursorMaxRadius = 30.f;

	// 소비 아이템을 "새로" 얻으면 비어 있는 슬롯(1번부터)에 자동 등록
	// 직접 빼거나 옮긴 슬롯은 다시 자동으로 채우지 않음
	UPROPERTY(EditDefaultsOnly, Category = "LCO|QuickSlot")
	bool bAutoAssignConsumables = true;

	// 등록된 슬롯 아이템 (테스트용으로 디폴트 값 지정 가능)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LCO|QuickSlot")
	TArray<FName> SlotItemIDs;

private:
	// 컨트롤러 확보 → 입력 바인딩 + 위젯 생성
	void TrySetupForController(AController* NewController);

	// 1번 칸에 카메라 고정 (BeginPlay에서 1회)
	void ApplyPinnedSlot();

	// 카메라를 든 상태에서 촬영 키 입력
	void HandleCapturePressed();
	
	// 숫자키 1: 카메라 장착
	void HandleCameraKeyPressed();

	// 숫자키 2: 손전등 켜기 / 끄기
	void HandleFlashlightKeyPressed();

	// 숫자키 3: UV 라이트 켜기 / 끄기
	void HandleUVLightKeyPressed();

	// 캐릭터 손전등이 켜지면 UV 라이트는 끔 (둘이 동시에 켜지지 않도록)
	UFUNCTION()
	void HandleFlashlightToggled(bool bFlashlightOn);

	// UV 라이트 액터 (처음 켤 때 스폰해서 손전등 위치에 부착)
	AActor* GetOrSpawnUVLight();

	// UV 라이트 액터의 SetUVLightOn(bool) 블루프린트 함수 호출
	void CallUVLightSwitch(AActor* UVLight, bool bOn) const;

	UFUNCTION()
	void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	// 캐릭터 OnSprintStarted / OnWalkStarted
	UFUNCTION()
	void HandleSprintStarted();

	UFUNCTION()
	void HandleWalkStarted();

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

	void OpenWheel();
	void CloseWheel(bool bUseSelected);
	void UpdateHUDVisibility();

	// 인벤토리 / 대화창이 화면에 열려 있는지 (열려 있으면 HUD 숨김)
	bool IsHUDBlockingMenuOpen();

	bool IsValidSlotIndex(int32 SlotIndex) const { return SlotIndex >= 0 && SlotIndex < NumSlots; }

	// ItemUseSound 재생 (소비 아이템만)
	void PlayItemUseSound(FName ItemID) const;
	void NotifySlotsChanged();

	UPROPERTY(Transient)
	TObjectPtr<ULCOQuickSlotWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<ULCOQuickSlotWidget> WheelWidget;

	// 스폰한 UV 라이트 액터
	UPROPERTY(Transient)
	TObjectPtr<AActor> UVLightActor;

	TWeakObjectPtr<APlayerController> CachedPC;

	// 직전에 인벤토리에 있던 아이템 (새로 획득한 아이템 판별용)
	TSet<FName> KnownInventoryItems;

	bool bInputBound = false;
	bool bWheelOpen = false;
	bool bIsSprinting = false;
	bool bUVLightOn = false;

	// HUD가 지금 보이는 상태인지 (바뀔 때만 Show / Hide 호출해서 BP 애니메이션이 반복 재생되지 않게)
	bool bHUDShown = false;

	// 연출 중 HUD 숨김
	bool bHUDHiddenByCutscene = false;

	// 인벤토리 / 대화창 열림 확인용 타이머
	FTimerHandle HUDCheckTimerHandle;
	bool bCameraEquipped = false;

	TSet<FName> CameraBlockReasons;

	// 휠이 열린 동안 누적한 마우스 이동량 (위 = +Y)
	FVector2D WheelCursor = FVector2D::ZeroVector;
	int32 SelectedIndex = INDEX_NONE;
};