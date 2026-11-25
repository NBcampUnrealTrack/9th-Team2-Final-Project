#include "Puzzle/LCOPuzzle_ChessBoard.h"
#include "Interaction/LCOInteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"

ALCOPuzzle_ChessBoard::ALCOPuzzle_ChessBoard()
{
	PlacePrompt = NSLOCTEXT("LCOInteraction", "ChessBoardPlacePrompt", "체스말 놓기");
	NoPiecePrompt = NSLOCTEXT("LCOInteraction", "ChessBoardNoPiecePrompt", "놓을 체스말이 없다");
}

void ALCOPuzzle_ChessBoard::BeginPlay()
{
	Super::BeginPlay();

	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);

	if (Squares.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[LCOPuzzle_ChessBoard] %s has no piece squares (Static Mesh with an item ID tag)"), *GetName());
	}

	for (UStaticMeshComponent* Square : Squares)
	{
		// 놓인 말이 판 라인트레이스를 가리지 않도록
		Square->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		// Super::BeginPlay에서 해결 상태로 복원됐으면 이미 놓여 있음
		if (!PlacedSquares.Contains(Square->GetFName()))
		{
			ShowEmptySquare(Square);
		}
	}
}

FText ALCOPuzzle_ChessBoard::GetInteractionPrompt_Implementation(ULCOInteractComponent* SourceComponent, AActor* Interactor) const
{
	if (!bIsActive)
	{
		return Super::GetInteractionPrompt_Implementation(SourceComponent, Interactor);
	}

	return CanPlaceAnyPiece(Interactor) ? PlacePrompt : NoPiecePrompt;
}

FLCOActorSaveState ALCOPuzzle_ChessBoard::SaveActorState_Implementation() const
{
	FLCOActorSaveState State = Super::SaveActorState_Implementation();

	for (const FName SquareName : PlacedSquares)
	{
		FLCOSavedItem& Saved = State.Items.AddDefaulted_GetRef();
		Saved.ItemID = SquareName;
		Saved.Quantity = 1;
	}

	return State;
}

void ALCOPuzzle_ChessBoard::LoadActorState_Implementation(const FLCOActorSaveState& State)
{
	Super::LoadActorState_Implementation(State);

	// 해결된 퍼즐은 HandleRestoredAsSolved에서 모든 칸을 채움
	if (bIsSolved)
	{
		return;
	}

	for (const FLCOSavedItem& Saved : State.Items)
	{
		UStaticMeshComponent* Square = FindSquare(Saved.ItemID);
		if (Square && !PlacedSquares.Contains(Saved.ItemID))
		{
			PlacePiece(Square, true);
		}
	}
}

int32 ALCOPuzzle_ChessBoard::GetSquareCount() const
{
	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);
	return Squares.Num();
}

bool ALCOPuzzle_ChessBoard::CanPlaceAnyPiece(const AActor* Interactor) const
{
	const UInventoryComponent* Inventory = IsValid(Interactor) ? Interactor->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		return false;
	}

	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);

	for (const UStaticMeshComponent* Square : Squares)
	{
		if (!PlacedSquares.Contains(Square->GetFName()) && Inventory->HasItem(GetSquareItemID(Square)))
		{
			return true;
		}
	}
	return false;
}

void ALCOPuzzle_ChessBoard::HandlePuzzleInput_Implementation(ULCOInteractComponent* SourceComponent, FName InputID, AActor* Interactor)
{
	UInventoryComponent* Inventory = IsValid(Interactor) ? Interactor->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		return;
	}

	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);

	int32 PlacedThisTime = 0;
	for (UStaticMeshComponent* Square : Squares)
	{
		if (PlacedSquares.Contains(Square->GetFName()))
		{
			continue;
		}

		const FName ItemID = GetSquareItemID(Square);
		if (Inventory->HasItem(ItemID) && Inventory->RemoveItem(ItemID, 1))
		{
			PlacePiece(Square, false);
			++PlacedThisTime;
		}
	}

	if (PlacedThisTime == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ChessBoard] %s: no pieces to place"), *GetName());
		OnNoPiecesToPlace();
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[LCOPuzzle_ChessBoard] %s placed %d pieces (%d / %d)"), *GetName(), PlacedThisTime, PlacedSquares.Num(), Squares.Num());

	OnPiecesPlaced(PlacedThisTime);

	if (PlacedSquares.Num() >= Squares.Num())
	{
		SolvePuzzle();
	}
}

void ALCOPuzzle_ChessBoard::HandleRestoredAsSolved()
{
	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);

	for (UStaticMeshComponent* Square : Squares)
	{
		if (!PlacedSquares.Contains(Square->GetFName()))
		{
			PlacePiece(Square, true);
		}
	}
}

void ALCOPuzzle_ChessBoard::GetSquares(TArray<UStaticMeshComponent*>& OutSquares) const
{
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(this);
	for (UStaticMeshComponent* Mesh : MeshComponents)
	{
		// 판(상호작용 컴포넌트)은 칸이 아님
		if (!Mesh->IsA<ULCOInteractComponent>() && GetSquareItemID(Mesh) != NAME_None)
		{
			OutSquares.Add(Mesh);
		}
	}
}

FName ALCOPuzzle_ChessBoard::GetSquareItemID(const UStaticMeshComponent* Square)
{
	return Square && !Square->ComponentTags.IsEmpty() ? Square->ComponentTags[0] : NAME_None;
}

UStaticMeshComponent* ALCOPuzzle_ChessBoard::FindSquare(FName SquareName) const
{
	TArray<UStaticMeshComponent*> Squares;
	GetSquares(Squares);

	for (UStaticMeshComponent* Square : Squares)
	{
		if (Square->GetFName() == SquareName)
		{
			return Square;
		}
	}
	return nullptr;
}

void ALCOPuzzle_ChessBoard::PlacePiece(UStaticMeshComponent* Square, bool bInstant)
{
	PlacedSquares.Add(Square->GetFName());

	ShowPlacedSquare(Square);

	OnPiecePlaced(GetSquareItemID(Square), Square, bInstant);
}

void ALCOPuzzle_ChessBoard::ShowEmptySquare(UStaticMeshComponent* Square)
{
	if (!GhostMaterial)
	{
		Square->SetVisibility(false);
		return;
	}

	const FName SquareName = Square->GetFName();
	if (GhostedSquares.Contains(SquareName))
	{
		return;
	}

	FLCOChessPieceOriginalLook& Original = GhostedSquares.Add(SquareName);
	Original.bCastShadow = Square->CastShadow;

	for (int32 Index = 0; Index < Square->GetNumMaterials(); ++Index)
	{
		Original.Materials.Add(Square->GetMaterial(Index));
		Square->SetMaterial(Index, GhostMaterial);
	}

	Square->SetCastShadow(false);
	Square->SetVisibility(true);
}

void ALCOPuzzle_ChessBoard::ShowPlacedSquare(UStaticMeshComponent* Square)
{
	FLCOChessPieceOriginalLook Original;
	if (GhostedSquares.RemoveAndCopyValue(Square->GetFName(), Original))
	{
		for (int32 Index = 0; Index < Original.Materials.Num(); ++Index)
		{
			Square->SetMaterial(Index, Original.Materials[Index]);
		}

		Square->SetCastShadow(Original.bCastShadow);
	}

	Square->SetVisibility(true);
}
