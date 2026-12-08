#pragma once

#include "CoreMinimal.h"
#include "Interaction/LCOContainer.h"
#include "LCODrawerContainer.generated.h"

class ALCODrawerContainer;
class UStaticMesh;
class UBoxComponent;

// 플레이어가 서랍을 열었을 때 (퍼즐 / 코드에서 OpenDrawer()를 직접 부르거나 세이브 복원 때는 호출되지 않음)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDrawerOpenedSignature, ALCODrawerContainer*, Drawer, AActor*, Interactor);

// 2단계 창고 (서랍을 열고 → 안의 물건(서류철 등)을 조사해야 창고 UI가 열림)
// - 물건 컴포넌트: LCOInteract의 InputID = ContentsInputID (기본 "Contents"). 서랍이 열려 있을 때만 상호작용 가능 → 창고 UI 열기(OnContainerOpened)
// - 그 외 LCOInteract 컴포넌트(서랍 손잡이 / 앞판 등, InputID 비워도 됨): 서랍 열기 / 닫기
// - 서랍 연출은 OnDrawerOpened / OnDrawerClosed / OnDrawerInitialized에서 구현
//   (부모의 OnOpened / OnClosed / OnInitialized는 "창고 UI 사용 중" 상태이므로 서랍 애니메이션에 쓰지 말 것)
// - 잠금(bIsLocked / 열쇠)은 서랍에 적용됨
// - 저장: 서랍 열림 / 잠금 / 남은 아이템 (창고 UI는 항상 닫힌 상태로 복원)
// - 퍼즐 UnlockTargets에 넣을 때 bOpenTargetsOnSolve는 쓰지 말 것 (Open()은 창고 UI 상태를 바꿈. 서랍을 열려면 OpenDrawer)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCODrawerContainer : public ALCOContainer
{
	GENERATED_BODY()

public:
	ALCODrawerContainer();

	// ILCOInteractionReceiver
	// 어떤 컴포넌트로 상호작용했는지 기록한 뒤 부모 처리(쿨타임 / 잠금 / 열쇠)로 전달
	virtual void HandleInteraction_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) override;

	// 물건: 서랍이 닫혀 있으면 잠금 / 공통: 창고 UI 사용 중이면 잠금 / 서랍: 열려 있고 bCanClose가 false면 잠금
	virtual bool IsInteractionLocked_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// 물건이면 ContentsPrompt, 서랍이면 DrawerOpenPrompt / DrawerClosePrompt (잠겨 있으면 잠김 문구)
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// ILCOSaveableActor
	// 부모 저장값의 bIsOpen 자리에 서랍 열림 상태를 저장 (창고 UI 열림은 저장할 필요 없음)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;

	// 서랍 열림 복원 + 부모 복원(잠금 / 남은 아이템, 창고 UI는 닫힘)
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	// 서랍 열기. 잠겨 있거나 이미 열려 있으면 무시
	UFUNCTION(BlueprintCallable, Category = "Container|Drawer")
	void OpenDrawer();

	// 서랍 닫기. 이미 닫혀 있거나 창고 UI 사용 중이면 무시
	UFUNCTION(BlueprintCallable, Category = "Container|Drawer")
	void CloseDrawer();

	UFUNCTION(BlueprintPure, Category = "Container|Drawer")
	bool IsDrawerOpen() const { return bDrawerOpen; }

	bool IsContentsComponent(const ULCOInteractComponent* Component) const;

	// 플레이어가 서랍을 열 때마다 호출 (관리인 의심도, 소음, 퀘스트 갱신 등 외부 바인딩용)
	UPROPERTY(BlueprintAssignable, Category = "Container|Drawer")
	FOnDrawerOpenedSignature OnDrawerOpenedDelegate;

protected:
	virtual void BeginPlay() override;

	// 서랍 판정 박스 생성 (에디터 배치 / 스폰 / Child Actor 생성 때마다 다시 만듦)
	virtual void OnConstruction(const FTransform& Transform) override;

	// 물건이면 창고 UI 열기(부모), 그 외에는 서랍 열기 / 닫기
	virtual void HandleUnlockedInteraction(AActor* Interactor) override;

	// ---------- BP 연출 이벤트 ----------

	// 애니메이션 없이 서랍 열린 / 닫힌 모습으로 맞춤 (BeginPlay, 저장 복원 때. 여러 번 불려도 모습만 맞추도록 구현)
	// Timeline을 쓰면 Set New Time(열림 1 / 닫힘 0)으로 위치도 같이 맞출 것
	UFUNCTION(BlueprintImplementableEvent, Category = "Container|Drawer")
	void OnDrawerInitialized(bool bOpen);

	// 서랍이 열릴 때 (Timeline 열림 애니메이션, 소리)
	UFUNCTION(BlueprintImplementableEvent, Category = "Container|Drawer")
	void OnDrawerOpened();

	// 서랍이 닫힐 때
	UFUNCTION(BlueprintImplementableEvent, Category = "Container|Drawer")
	void OnDrawerClosed();

	// ---------- 설정값 ----------

	// 서랍 시작 상태
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	bool bDrawerOpen = false;

	// 서랍 안 물건(서류철 등) LCOInteract 컴포넌트의 InputID. 이 InputID의 컴포넌트가 창고 UI를 연다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	FName ContentsInputID = TEXT("Contents");

	// Timeline으로 움직이는 서랍 메시 컴포넌트 이름. 닫힌 위치의 월드 바운드(아래/옆 +2cm) 안 대상 액터를 붙인다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	FName DrawerMeshComponentName = TEXT("Drawer1");

	// 서랍이 닫혀 있을 때 문구 (비우면 컴포넌트 문구)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	FText DrawerOpenPrompt;

	// 서랍이 열려 있을 때 문구 (비우면 컴포넌트 문구)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	FText DrawerClosePrompt;

	// 물건 문구 (비우면 컴포넌트 문구)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer")
	FText ContentsPrompt;

	// 플레이어가 서랍을 열 때마다 올릴 관리인 의심도 (플레이어의 SuspicionComponent, 최대 100). 0이면 올리지 않음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer|Suspicion", meta = (ClampMin = "0.0"))
	float SuspicionOnOpen = 10.f;

	// ---------- 속 빈 충돌 ----------

	// 서랍 메시의 충돌(서랍 전체를 감싼 꽉 찬 덩어리) 대신, 메시 크기에 맞춘 바닥 + 벽 4개 판정 박스를 만든다
	// - 서랍 안에 둔 아이템 / 서류철을 조준할 수 있음 (플레이어 상호작용 라인트레이스가 서랍 윗면에서 막히지 않음)
	// - 에디터에서 End(바닥에 붙이기)로 서랍 바닥에 놓을 수 있음
	// - 판정 박스는 LCOInteract(판정 전용, InputID 비움)라 조준하면 서랍 열기 / 닫기로 동작
	// 끄면 서랍 메시 충돌을 그대로 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer|Collision")
	bool bUseHollowCollision = true;

	UPROPERTY(EditDefaultsOnly, Category="Drawer|Collision")
	TObjectPtr<UStaticMesh> HollowHitboxMesh;

	// 옆 / 앞 / 뒤 벽 두께 (서랍 메시 로컬 기준)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer|Collision", meta = (EditCondition = "bUseHollowCollision", ClampMin = "0.1", Units = "cm"))
	float HollowWallThickness = 1.5f;

	// 바닥 두께 (서랍 메시 로컬 기준). 메시 바닥보다 위에 바닥판이 있으면 키워서 맞춤
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container|Drawer|Collision", meta = (EditCondition = "bUseHollowCollision", ClampMin = "0.1", Units = "cm"))
	float HollowFloorThickness = 1.5f;

private:
	// 부모 BeginPlay / BP 초기화가 서랍을 움직이기 전에 실행
	void AttachFieldItemsToDrawer();

	// DrawerMeshComponentName 컴포넌트 찾기 (없으면 nullptr)
	UPrimitiveComponent* FindDrawerMesh() const;

	// 서랍 메시 크기에 맞춰 바닥 + 벽 판정 박스 생성, 서랍 메시 충돌 끄기 (bUseHollowCollision)
	void BuildHollowCollision();

	// 내부 차단 박스 (HollowBlocker): 서랍 안쪽 공간 전체를 채운 박스. 서랍이 닫혀 있는 동안 Visibility만 막아서
	// 수납장 본체(Visibility 무시)를 통과한 조준이 위 / 옆 / 뒤 어느 쪽에서도 서랍 안 아이템에 닿지 않게 함
	UBoxComponent* FindContentsBlocker() const;

	// 서랍 열림 상태에 맞춰 차단 박스 충돌 켜기 / 끄기 (게임 중 + 닫힘일 때만 막음. 에디터에서는 End 바닥 붙이기에 방해되지 않게 항상 끔)
	void RefreshContentsBlocker();

	// 플레이어가 서랍을 열었을 때 처리 (의심도 증가 + OnDrawerOpenedDelegate)
	void HandleDrawerOpenedByInteractor(AActor* Interactor);

	// HandleInteraction 처리 중인 컴포넌트가 물건인지 (HandleUnlockedInteraction에는 컴포넌트가 넘어오지 않으므로 기록)
	bool bHandlingContents = false;
};
