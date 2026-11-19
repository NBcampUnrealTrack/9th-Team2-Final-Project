#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LCOTaxiScrollSegment.generated.h"

class UStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

// 택시 인트로 창밖 배경 한 조각 (지형 + 도로 + 자동으로 흩뿌린 나무)
// - 조각 길이 방향은 로컬 X (가운데가 원점, -SegmentLength/2 ~ +SegmentLength/2), 도로 폭 방향은 로컬 Y
// - 나무는 도로 양옆에 랜덤 배치 → 지형 메시에 라인 트레이스로 높이 맞춤 (지형 메시 Collision 필요)
// - LCOTaxiIntroDirector가 여러 개를 이어 붙여 스폰하고 스크롤 (조각마다 시드 다르게, 홀수 번째 거울 반전)
// - BP로 만들어 TerrainMesh / RoadMesh에 메시 지정, 나무 메시 · 개수만 넣으면 에디터에서 바로 보임
UCLASS()
class LASTCHECKOUT_API ALCOTaxiScrollSegment : public AActor
{
	GENERATED_BODY()

public:
	ALCOTaxiScrollSegment();

	virtual void OnConstruction(const FTransform& Transform) override;

	// 스폰 전에 Director가 설정 (SpawnActorDeferred)
	void SetScatterSeed(int32 NewSeed) { ScatterSeed = NewSeed; }

	float GetSegmentLength() const { return SegmentLength; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "LCO|TaxiSegment")
	TObjectPtr<USceneComponent> SceneRoot;

	// 구운 지형 (Landscape → Merge Actors). 나무 높이 트레이스 대상이라 Collision 필요
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|TaxiSegment")
	TObjectPtr<UStaticMeshComponent> TerrainMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LCO|TaxiSegment")
	TObjectPtr<UStaticMeshComponent> RoadMesh;

	// 조각 길이 (로컬 X). 지형 · 도로 메시 길이와 같게, 이어 붙일 때 이 간격으로 배치
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment", meta = (ClampMin = "100.0", Units = "cm"))
	float SegmentLength = 4000.f;

	// ---------- 나무 자동 배치 ----------

	// 랜덤으로 골라 쓸 나무 메시 (여러 개 넣으면 섞임)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees")
	TArray<TObjectPtr<UStaticMesh>> TreeMeshes;

	// 조각 하나에 놓을 나무 수
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0", ClampMax = "2000"))
	int32 TreeCount = 40;

	// 도로 중심선 위치 (로컬 Y)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (Units = "cm"))
	float RoadCenterY = 0.f;

	// 도로 중심에서 이 거리 안에는 나무 없음 (도로 폭 절반 + 여유)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0.0", Units = "cm"))
	float RoadClearance = 600.f;

	// 도로 중심에서 이 거리까지 나무 배치
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0.0", Units = "cm"))
	float ScatterHalfWidth = 4000.f;

	// 왼쪽 / 오른쪽 배치 비율 (0 = 전부 오른쪽(+Y), 1 = 전부 왼쪽(-Y))
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LeftSideRatio = 0.5f;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0.01"))
	float TreeScaleMin = 0.8f;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (ClampMin = "0.01"))
	float TreeScaleMax = 1.3f;

	// 나무를 지형에 살짝 묻는 깊이 (경사면에서 뿌리가 뜨지 않게)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees", meta = (Units = "cm"))
	float TreeSinkDepth = 20.f;

	// 지형을 못 찾으면 그 나무는 안 놓음 (끄면 로컬 Z 0에 놓음)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees")
	bool bSkipTreeWithoutGround = true;

	// 같은 시드면 같은 배치 (Director가 조각마다 다르게 덮어씀)
	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees")
	int32 ScatterSeed = 0;

	UPROPERTY(EditAnywhere, Category = "LCO|TaxiSegment|Trees")
	bool bTreesCastShadow = true;

private:
	void RebuildTrees();

	// 로컬 (X, Y) 위치의 지형 높이 (로컬 Z)
	bool FindGroundLocalZ(float LocalX, float LocalY, float& OutLocalZ) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> TreeComponents;
};
