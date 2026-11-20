#include "Game/LCOTaxiScrollSegment.h"
#include "Components/StaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ALCOTaxiScrollSegment::ALCOTaxiScrollSegment()
{
	PrimaryActorTick.bCanEverTick = false;

	// Director가 매 프레임 움직이므로 전부 Movable
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = SceneRoot;

	TerrainMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TerrainMesh"));
	TerrainMesh->SetupAttachment(SceneRoot);
	TerrainMesh->SetMobility(EComponentMobility::Movable);
	// 나무 높이 트레이스용 (플레이어는 택시 안이라 충돌 필요 없음)
	TerrainMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TerrainMesh->SetCollisionResponseToAllChannels(ECR_Ignore);

	RoadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoadMesh"));
	RoadMesh->SetupAttachment(SceneRoot);
	RoadMesh->SetMobility(EComponentMobility::Movable);
	RoadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ALCOTaxiScrollSegment::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	RebuildTrees();
}

void ALCOTaxiScrollSegment::RebuildTrees()
{
	// 이전 나무 정리 (컨스트럭션 다시 실행 시)
	for (UHierarchicalInstancedStaticMeshComponent* OldComponent : TreeComponents)
	{
		if (IsValid(OldComponent))
		{
			OldComponent->DestroyComponent();
		}
	}
	TreeComponents.Reset();

	// 메시마다 인스턴스 컴포넌트 하나
	TArray<int32> MeshIndices;
	for (int32 MeshIndex = 0; MeshIndex < TreeMeshes.Num(); ++MeshIndex)
	{
		if (!TreeMeshes[MeshIndex])
		{
			continue;
		}

		UHierarchicalInstancedStaticMeshComponent* TreeComponent = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		// 컨스트럭션에서 만든 컴포넌트로 표시 → 다시 실행될 때 엔진이 정리, 레벨에 저장 안 됨
		TreeComponent->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		TreeComponent->SetMobility(EComponentMobility::Movable);
		TreeComponent->SetupAttachment(SceneRoot);
		TreeComponent->SetStaticMesh(TreeMeshes[MeshIndex]);
		TreeComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TreeComponent->SetCastShadow(bTreesCastShadow);
		TreeComponent->RegisterComponent();

		TreeComponents.Add(TreeComponent);
		MeshIndices.Add(MeshIndex);
	}

	if (TreeComponents.Num() == 0 || TreeCount <= 0)
	{
		return;
	}

	FRandomStream Random(ScatterSeed);
	const float HalfLength = SegmentLength * 0.5f;
	const float MinSide = FMath::Min(RoadClearance, ScatterHalfWidth);
	const float ScaleMin = FMath::Min(TreeScaleMin, TreeScaleMax);
	const float ScaleMax = FMath::Max(TreeScaleMin, TreeScaleMax);

	int32 PlacedCount = 0;
	for (int32 TreeIndex = 0; TreeIndex < TreeCount; ++TreeIndex)
	{
		// 랜덤 값은 놓든 안 놓든 같은 순서로 뽑음 (시드가 같으면 같은 배치)
		const float LocalX = Random.FRandRange(-HalfLength, HalfLength);
		const float SideSign = Random.FRand() < LeftSideRatio ? -1.f : 1.f;
		const float LocalY = RoadCenterY + SideSign * Random.FRandRange(MinSide, ScatterHalfWidth);
		const float Yaw = Random.FRandRange(0.f, 360.f);
		const float Scale = Random.FRandRange(ScaleMin, ScaleMax);
		const int32 ComponentIndex = Random.RandRange(0, TreeComponents.Num() - 1);

		float LocalZ = 0.f;
		if (!FindGroundLocalZ(LocalX, LocalY, LocalZ) && bSkipTreeWithoutGround)
		{
			continue;
		}

		const FTransform InstanceTransform(
			FRotator(0.f, Yaw, 0.f),
			FVector(LocalX, LocalY, LocalZ - TreeSinkDepth),
			FVector(Scale));

		// 인스턴스는 SceneRoot 기준 로컬 (컴포넌트가 루트에 상대 위치 0으로 붙어 있음)
		TreeComponents[ComponentIndex]->AddInstance(InstanceTransform, false);
		++PlacedCount;
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCOTaxiScrollSegment] %s: trees %d / %d (Seed = %d)"),
		*GetName(), PlacedCount, TreeCount, ScatterSeed);
}

bool ALCOTaxiScrollSegment::FindGroundLocalZ(float LocalX, float LocalY, float& OutLocalZ) const
{
	if (!TerrainMesh || !TerrainMesh->GetStaticMesh())
	{
		return false;
	}

	// 위아래로 넉넉하게 (경사 산길)
	constexpr float TraceHalfHeight = 100000.f;
	const FTransform RootTransform = SceneRoot->GetComponentTransform();

	// 로컬 Z축이 월드에서 어디를 향하든 (거울 반전 포함) 로컬 기준 위 → 아래
	const FVector Start = RootTransform.TransformPosition(FVector(LocalX, LocalY, TraceHalfHeight));
	const FVector End = RootTransform.TransformPosition(FVector(LocalX, LocalY, -TraceHalfHeight));

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LCOTaxiSegmentGround), true);
	FHitResult Hit;
	if (!TerrainMesh->LineTraceComponent(Hit, Start, End, QueryParams))
	{
		return false;
	}

	OutLocalZ = RootTransform.InverseTransformPosition(Hit.ImpactPoint).Z;
	return true;
}
