#pragma once

#include "CoreMinimal.h"
#include "Puzzle/LCOPuzzleBase.h"
#include "LCOPuzzle_ChessBoard.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;

// 고스트로 바꾸기 전 말 메시의 원래 모습 (말을 놓을 때 복원)
USTRUCT()
struct FLCOChessPieceOriginalLook
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	bool bCastShadow = true;
};

// 체스판 퍼즐: 맵 곳곳의 체스말(아이템)을 모아 판에 상호작용하면 가진 말이 정해진 칸에 한 번에 놓임. 모든 칸이 채워지면 해결
// [BP 설정]
// - 판: LCOInteract 컴포넌트 (판 메시 또는 판 크기 히트박스). 외곽선은 판에만 그리려면 Highlight Target = Self
// - 말 칸: Static Mesh 컴포넌트를 판 위 놓일 자리에 배치하고 말 메시를 지정
//          Component Tags의 첫 번째 태그 = 필요한 아이템 ID (예: Chess_White_King)
//          같은 아이템 칸이 여러 개면(폰 등) 같은 태그를 여러 컴포넌트에 넣으면 됨 (개수만큼 소모)
//          칸 구분 / 저장은 컴포넌트 이름 기준이므로 BP에서 컴포넌트 이름을 바꾸면 기존 저장의 해당 칸은 빈 칸이 됨
// - 말 칸은 시작 시 콜리전을 끔 (놓인 말이 판 상호작용을 가리지 않도록)
// [동작]
// - 빈 칸: 숨김 (GhostMaterial을 지정하면 반투명 실루엣)
// - 판에 상호작용 → 빈 칸마다 인벤토리에 해당 아이템이 있으면 1개 소모하고 놓음 (일부만 있어도 가진 만큼 놓음)
// - 놓을 말이 없으면 NoPiecePrompt 표시, 상호작용하면 OnNoPiecesToPlace
// - 놓은 칸은 저장됨 (맵 이동 / 이어하기 후 유지). 모든 칸이 채워지면 SolvePuzzle → 기본 해결 결과(UnlockTargets, StoryResult)
UCLASS(Blueprintable)
class LASTCHECKOUT_API ALCOPuzzle_ChessBoard : public ALCOPuzzleBase
{
	GENERATED_BODY()

public:
	ALCOPuzzle_ChessBoard();

	// ILCOInteractionReceiver
	// 놓을 말이 있으면 PlacePrompt, 없으면 NoPiecePrompt
	virtual FText GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const override;

	// ILCOSaveableActor
	// 활성 상태 + 놓은 칸 목록 (Items의 ItemID = 칸 컴포넌트 이름)
	virtual FLCOActorSaveState SaveActorState_Implementation() const override;
	virtual void LoadActorState_Implementation(const FLCOActorSaveState& State) override;

	UFUNCTION(BlueprintPure, Category = "Puzzle|Chess")
	int32 GetPlacedCount() const { return PlacedSquares.Num(); }

	UFUNCTION(BlueprintPure, Category = "Puzzle|Chess")
	int32 GetSquareCount() const;

	// 상호작용하는 사람이 지금 놓을 수 있는 말이 있는지
	UFUNCTION(BlueprintPure, Category = "Puzzle|Chess")
	bool CanPlaceAnyPiece(const AActor* Interactor) const;

protected:
	virtual void BeginPlay() override;

	// 판 상호작용 → 가진 말을 모두 놓기
	virtual void HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor) override;

	// 해결 상태로 복원될 때 모든 칸을 놓인 모습으로
	virtual void HandleRestoredAsSolved() override;

	// ---------- BP 연출 이벤트 ----------

	// 말 하나를 놓았을 때 (칸마다 호출). bInstant: 저장 복원이라 연출 없이 모습만 맞출 때 true
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|Chess")
	void OnPiecePlaced(FName ItemID, UStaticMeshComponent* Square, bool bInstant);

	// 한 번의 상호작용으로 말을 놓은 뒤 (놓은 개수. 소리 한 번만 재생할 때 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|Chess")
	void OnPiecesPlaced(int32 PlacedThisTime);

	// 놓을 말 없이 상호작용했을 때 (안내 소리 등)
	UFUNCTION(BlueprintImplementableEvent, Category = "Puzzle|Chess")
	void OnNoPiecesToPlace();

	// ---------- 설정값 ----------

	// 빈 칸 말 메시에 씌울 반투명 머티리얼. 비우면 빈 칸은 숨김
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|Chess")
	TObjectPtr<UMaterialInterface> GhostMaterial;

	// 말을 놓을 수 있을 때
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|Prompt")
	FText PlacePrompt;

	// 가진 말이 없을 때
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puzzle|Prompt")
	FText NoPiecePrompt;

private:
	// 말 칸 = 태그가 있는 Static Mesh 컴포넌트 (LCOInteract 제외)
	void GetSquares(TArray<UStaticMeshComponent*>& OutSquares) const;

	static FName GetSquareItemID(const UStaticMeshComponent* Square);

	UStaticMeshComponent* FindSquare(FName SquareName) const;

	// 칸을 놓인 상태로 (상태 기록 + 메시 표시 + BP 이벤트)
	void PlacePiece(UStaticMeshComponent* Square, bool bInstant);

	void ShowEmptySquare(UStaticMeshComponent* Square);
	void ShowPlacedSquare(UStaticMeshComponent* Square);

	// 놓은 칸 (컴포넌트 이름)
	TSet<FName> PlacedSquares;

	// 고스트로 바꾼 칸의 원래 모습
	UPROPERTY()
	TMap<FName, FLCOChessPieceOriginalLook> GhostedSquares;
};
