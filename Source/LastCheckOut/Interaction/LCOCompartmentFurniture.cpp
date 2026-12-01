#include "Interaction/LCOCompartmentFurniture.h"
#include "Components/ChildActorComponent.h"
#include "Engine/DataTable.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"

ALCOCompartmentFurniture::ALCOCompartmentFurniture()
{
	PrimaryActorTick.bCanEverTick = false;

	ItemDataTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Data/DT/DT_ItemData.DT_ItemData")));
}

void ALCOCompartmentFurniture::BeginPlay()
{
	Super::BeginPlay();

	TInlineComponentArray<UChildActorComponent*> ChildActorComponents(this);

	for (const FLCOCompartmentContents& Contents : CompartmentItems)
	{
		UChildActorComponent* const* Found = ChildActorComponents.FindByPredicate([&Contents](const UChildActorComponent* Component)
		{
			return Component->GetFName() == Contents.Compartment;
		});

		ALCOContainer* Container = Found ? Cast<ALCOContainer>((*Found)->GetChildActor()) : nullptr;
		if (!Container)
		{
			UE_LOG(LogTemp, Warning, TEXT("[LCOCompartmentFurniture] %s: compartment %s not found (or not a container)"), *GetName(), *Contents.Compartment.ToString());
			continue;
		}

		Container->SetContainedItems(Contents.Items);

		if (Contents.bLocked)
		{
			Container->SetRequiredItem(Contents.RequiredItemID, Contents.bConsumeKeyItem);
			Container->SetInitialState(Container->IsOpen(), true);
		}
	}
}

TArray<FName> ALCOCompartmentFurniture::GetCompartmentOptions() const
{
	TArray<FName> Options;

	// 레벨 인스턴스 / CDO 모두 BP에서 만든 컴포넌트가 있음
	TInlineComponentArray<UChildActorComponent*> ChildActorComponents(this);
	for (const UChildActorComponent* Component : ChildActorComponents)
	{
		Options.Add(Component->GetFName());
	}

	// BP 기본값(Class Defaults)에는 BP에서 추가한 컴포넌트 인스턴스가 없음 → BP 컴포넌트 목록에서 이름을 가져옴
	if (Options.IsEmpty())
	{
		for (const UClass* Class = GetClass(); Class; Class = Class->GetSuperClass())
		{
			const UBlueprintGeneratedClass* BPClass = Cast<UBlueprintGeneratedClass>(Class);
			if (!BPClass || !BPClass->SimpleConstructionScript)
			{
				continue;
			}

			for (const USCS_Node* Node : BPClass->SimpleConstructionScript->GetAllNodes())
			{
				if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf<UChildActorComponent>())
				{
					Options.AddUnique(Node->GetVariableName());
				}
			}
		}
	}

	Options.Sort(FNameLexicalLess());
	return Options;
}

TArray<FName> ALCOCompartmentFurniture::GetItemIDOptions() const
{
	if (const UDataTable* Table = ItemDataTable.LoadSynchronous())
	{
		return Table->GetRowNames();
	}

	return TArray<FName>();
}
