#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/LCOContainer.h"
#include "LCOCompartmentFurniture.generated.h"

class UDataTable;

// 칸 하나에 넣을 아이템
USTRUCT(BlueprintType)
struct FLCOCompartmentContents
{
	GENERATED_BODY()

	// 칸 = Child Actor 컴포넌트 이름 (드롭다운)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetCompartmentOptions"))
	FName Compartment;

	// 이 칸에 넣을 아이템. 비워두면 빈 칸 (창고 UI가 있는 칸만. 문만 있는 칸(ALCOSwingDoor)은 안에 필드 아이템을 직접 배치)
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FLCOContainerItem> Items;

	// 이 칸을 잠금. 끄면 칸 BP 기본값 그대로
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bLocked = false;

	// 잠금 해제 열쇠 아이템 ID. 비워두면 열쇠로 열 수 없음 (퍼즐, 이벤트로만 해제)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bLocked", GetOptions = "GetItemIDOptions"))
	FName RequiredItemID;

	// 잠금 해제 시 열쇠 아이템을 소모할지
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "bLocked"))
	bool bConsumeKeyItem = false;
};

// 여러 칸짜리 가구 (사물함, 서랍장 등) 본체
// - 칸은 창고 BP(LCOContainer 계열)를 Child Actor 컴포넌트로 붙임 → 칸마다 아이템 / 열림 / 잠금 / 저장이 따로 됨
// - Child Actor의 아이템은 레벨 인스턴스에서 직접 고칠 수 없으므로, 레벨에 놓은 가구마다 CompartmentItems로 칸별 아이템을 지정
//   CompartmentItems에 없는 칸은 BP 기본값(Child Actor Template의 Contained Items) 그대로
// - 칸별 잠금 / 열쇠도 CompartmentItems에서 지정 (bLocked를 켠 칸만 적용)
// - 시작할 때 한 번 칸에 넣고, 저장된 맵 상태가 있으면 그 남은 아이템이 우선 (이미 꺼낸 아이템이 다시 생기지 않음)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOCompartmentFurniture : public AActor
{
	GENERATED_BODY()

public:
	ALCOCompartmentFurniture();

	// 에디터 드롭다운용. Child Actor 컴포넌트 이름 목록
	UFUNCTION()
	TArray<FName> GetCompartmentOptions() const;

	// 에디터 드롭다운용. 아이템 DataTable의 Row 이름(아이템 ID) 목록
	UFUNCTION()
	TArray<FName> GetItemIDOptions() const;

protected:
	virtual void BeginPlay() override;

	// 칸별 아이템. 레벨에 놓은 가구마다 다르게 지정
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compartment")
	TArray<FLCOCompartmentContents> CompartmentItems;

	// 아이템 ID 드롭다운에 사용할 아이템 DataTable (기본값: DT_ItemData)
	UPROPERTY(EditDefaultsOnly, Category = "Compartment")
	TSoftObjectPtr<UDataTable> ItemDataTable;
};
