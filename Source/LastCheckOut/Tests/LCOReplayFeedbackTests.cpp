#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Game/LCOPhotoQuestSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Save/LCOSaveGame.h"
#include "UI/LCODialogueSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLCOCommissionPhotoTest,
	"LastCheckOut.ReplayFeedback.CommissionPhotos", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLCOCommissionPhotoTest::RunTest(const FString& Parameters)
{
	ULocalPlayer* Player = NewObject<ULocalPlayer>(GEngine);
	ULCOPhotoQuestSubsystem* Quest = NewObject<ULCOPhotoQuestSubsystem>(Player);
	for (FName ID : Quest->OutdoorSpotIDs) TestTrue(TEXT("Outdoor commission excluded"), Quest->IsCommissionPhoto(ID));
	for (FName ID : Quest->MainSpotIDs) TestTrue(TEXT("Main building commission excluded"), Quest->IsCommissionPhoto(ID));
	TestTrue(TEXT("Youth commission excluded too"), Quest->IsCommissionPhoto(Quest->YouthPhotoID));
	TestFalse(TEXT("Investigation evidence remains eligible"), Quest->IsCommissionPhoto(TEXT("E02")));
	TestFalse(TEXT("Empty ID is not a commission photo"), Quest->IsCommissionPhoto(NAME_None));
	Quest->OutdoorSpotIDs = { TEXT("CUSTOM_COMMISSION") };
	TestTrue(TEXT("Configured IDs are respected"), Quest->IsCommissionPhoto(TEXT("CUSTOM_COMMISSION")));
	TestFalse(TEXT("Replaced default ID is not hardcoded"), Quest->IsCommissionPhoto(TEXT("PHOTO_OUT_ANNEX")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLCOReadDialogueTest,
	"LastCheckOut.ReplayFeedback.ReadDialoguePersistence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLCOReadDialogueTest::RunTest(const FString& Parameters)
{
	ULocalPlayer* Player = NewObject<ULocalPlayer>(GEngine);
	ULCODialogueSubsystem* Dialogue = NewObject<ULCODialogueSubsystem>(Player);
	const FName Flow(TEXT("Basement")), Node(TEXT("WALL_01")), Text(TEXT("OBJ_WALL_01"));
	TestFalse(TEXT("New line is unread"), Dialogue->HasReadDialogueLine(Flow, Node, Text));
	Dialogue->RecordReadDialogueLine(Flow, Node, Text);
	Dialogue->RecordReadDialogueLine(Flow, Node, Text);
	TestTrue(TEXT("Previously acknowledged line can be replayed"), Dialogue->HasReadDialogueLine(Flow, Node, Text));
	TestEqual(TEXT("Replaying does not duplicate history"), Dialogue->GetReadDialogueLines().Num(), 1);
	TestFalse(TEXT("New text in same node is unread"), Dialogue->HasReadDialogueLine(Flow, Node, TEXT("NEW_TEXT")));
	TestFalse(TEXT("Same node in another flow is unread"), Dialogue->HasReadDialogueLine(TEXT("OtherFlow"), Node, Text));
	Dialogue->RecordReadDialogueLine(NAME_None, Node, Text);
	TestEqual(TEXT("Invalid identity is ignored"), Dialogue->GetReadDialogueLines().Num(), 1);

	ULCOSaveGame* Save = NewObject<ULCOSaveGame>();
	Save->ReadDialogueLines = Dialogue->GetReadDialogueLines();
	TArray<uint8> Bytes;
	TestTrue(TEXT("History serializes"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
	ULCOSaveGame* Loaded = Cast<ULCOSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Save round trip"), Loaded)) return false;
	Dialogue->ResetDialogueProgress();
	TestFalse(TEXT("New game clears read history"), Dialogue->HasReadDialogueLine(Flow, Node, Text));
	Dialogue->RestoreReadDialogueLines(Loaded->ReadDialogueLines);
	TestTrue(TEXT("Load restores read history"), Dialogue->HasReadDialogueLine(Flow, Node, Text));
	Dialogue->RestoreReadDialogueLines({});
	TestFalse(TEXT("Old or empty save clears previous session history"), Dialogue->HasReadDialogueLine(Flow, Node, Text));
	return true;
}

#endif
