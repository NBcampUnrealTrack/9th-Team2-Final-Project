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
	// 이전 인스턴스 컴포넌트 정리 (컨스트럭션 다시 실행 시)
	for (UHierarchicalInstancedStaticMeshComponent* OldComponent : TreeComponents)
	{
		if (IsValid(OldComponent))
		{
			OldComponent->DestroyComponent();
		}
	}
	TreeComponents.Reset();

	// 나무 (기존 설정을 레이어 형태로 변환)
	FLCOTaxiScatterLayer TreeLayer;
	TreeLayer.LayerName = TEXT("Trees");
	TreeLayer.Meshes = TreeMeshes;
	TreeLayer.Count = TreeCount;
	TreeLayer.RoadClearance = RoadClearance;
	TreeLayer.ScatterHalfWidth = ScatterHalfWidth;
	TreeLayer.LeftSideRatio = LeftSideRatio;
	TreeLayer.ScaleMin = TreeScaleMin;
	TreeLayer.ScaleMax = TreeScaleMax;
	TreeLayer.SinkDepth = TreeSinkDepth;
	TreeLayer.bAlignToSlope = false;
	TreeLayer.bCastShadow = bTreesCastShadow;

	int32 TotalPlaced = ScatterLayer(TreeLayer, ScatterSeed);

	// 추가 레이어 (레이어마다 시드를 다르게)
	for (int32 LayerIndex = 0; LayerIndex < ScatterLayers.Num(); ++LayerIndex)
	{
		TotalPlaced += ScatterLayer(ScatterLayers[LayerIndex], ScatterSeed * 131 + (LayerIndex + 1) * 7919);
	}

	// Log Test
	UE_LOG(LogTemp, Log, TEXT("[LCOTaxiScrollSegment] %s: placed %d instances (Seed = %d, Layers = %d)"),
		*GetName(), TotalPlaced, ScatterSeed, ScatterLayers.Num() + 1);
}

int32 ALCOTaxiScrollSegment::ScatterLayer(const FLCOTaxiScatterLayer& Layer, int32 Seed)
{
	if (Layer.Count <= 0)
	{
		return 0;
	}

	// 메시마다 인스턴스 컴포넌트 하나
	TArray<UHierarchicalInstancedStaticMeshComponent*> LayerComponents;
	for (UStaticMesh* Mesh : Layer.Meshes)
	{
		if (!Mesh)
		{
			continue;
		}

		UHierarchicalInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		// 컨스트럭션에서 만든 컴포넌트로 표시 → 다시 실행될 때 엔진이 정리, 레벨에 저장 안 됨
		Component->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetupAttachment(SceneRoot);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(Layer.bCastShadow);
		if (Layer.CullDistance > 0)
		{
			Component->SetCullDistances(FMath::RoundToInt(Layer.CullDistance * 0.8f), Layer.CullDistance);
		}
		Component->RegisterComponent();

		TreeComponents.Add(Component);
		LayerComponents.Add(Component);
	}

	if (LayerComponents.Num() == 0)
	{
		return 0;
	}

	FRandomStream Random(Seed);
	const float HalfLength = SegmentLength * 0.5f;
	const float MinSide = FMath::Min(Layer.RoadClearance, Layer.ScatterHalfWidth);
	const float ScaleMin = FMath::Min(Layer.ScaleMin, Layer.ScaleMax);
	const float ScaleMax = FMath::Max(Layer.ScaleMin, Layer.ScaleMax);

	int32 PlacedCount = 0;
	for (int32 Index = 0; Index < Layer.Count; ++Index)
	{
		// 랜덤 값은 놓든 안 놓든 같은 순서로 뽑음 (시드가 같으면 같은 배치)
		const float LocalX = Random.FRandRange(-HalfLength, HalfLength);
		const float SideSign = Random.FRand() < Layer.LeftSideRatio ? -1.f : 1.f;
		const float LocalY = RoadCenterY + SideSign * Random.FRandRange(MinSide, Layer.ScatterHalfWidth);
		const float Yaw = Random.FRandRange(0.f, 360.f);
		const float Scale = Random.FRandRange(ScaleMin, ScaleMax);
		const int32 ComponentIndex = Random.RandRange(0, LayerComponents.Num() - 1);
		const float TiltAngle = Random.FRandRange(0.f, Layer.RandomTilt);
		const float TiltAxisAngle = Random.FRandRange(0.f, 2.f * PI);

		float LocalZ = 0.f;
		FVector LocalNormal = FVector::UpVector;
		if (!FindGroundLocal(LocalX, LocalY, LocalZ, LocalNormal) && bSkipTreeWithoutGround)
		{
			continue;
		}

		// 회전: (경사 맞춤) × (랜덤 기울기) × (랜덤 Yaw)
		FQuat Rotation = FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
		if (TiltAngle > 0.f)
		{
			const FVector TiltAxis(FMath::Cos(TiltAxisAngle), FMath::Sin(TiltAxisAngle), 0.f);
			Rotation = FQuat(TiltAxis, FMath::DegreesToRadians(TiltAngle)) * Rotation;
		}
		if (Layer.bAlignToSlope)
		{
			Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocalNormal) * Rotation;
		}

		const FTransform InstanceTransform(
			Rotation,
			FVector(LocalX, LocalY, LocalZ - Layer.SinkDepth),
			FVector(Scale));

		// 인스턴스는 SceneRoot 기준 로컬 (컴포넌트가 루트에 상대 위치 0으로 붙어 있음)
		LayerComponents[ComponentIndex]->AddInstance(InstanceTransform, false);
		++PlacedCount;
	}

	return PlacedCount;
}

bool ALCOTaxiScrollSegment::FindGroundLocal(float LocalX, float LocalY, float& OutLocalZ, FVector& OutLocalNormal) const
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

	// 법선은 로컬로 변환 (거울 반전이면 방향이 뒤집힐 수 있어 위쪽을 향하게 보정)
	OutLocalNormal = RootTransform.InverseTransformVectorNoScale(Hit.ImpactNormal).GetSafeNormal();
	if (RootTransform.GetDeterminant() < 0.f)
	{
		OutLocalNormal.X = -OutLocalNormal.X;
	}
	if (OutLocalNormal.Z < 0.f)
	{
		OutLocalNormal = -OutLocalNormal;
	}
	return true;
}
