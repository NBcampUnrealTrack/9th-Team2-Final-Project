#include "UI/LCOLoadingSettings.h"

ULCOLoadingSettings::ULCOLoadingSettings()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("LCO Loading");

	MinimalPreparationMaps = { FName(TEXT("MainMenu_Test")) };

	PreloadExcludedWorlds = {
		FName(TEXT("/Game/Map/Test/Test_Hotel1")),
		FName(TEXT("/Game/Map/Test/Test_OutdoorSetting")),
		FName(TEXT("/Game/Map/Test/Test_HotelAnnex")),
		FName(TEXT("/Game/Map/Test/Test_Taxi")),
		FName(TEXT("/Game/Map/Test/MainMenu_Test")),
		FName(TEXT("/Game/Map/Test/TestMap"))
	};
	PreloadLevelInstanceFolders = {
		TEXT("/Game/Map/Hotel_Level_Instance/"),
		TEXT("/Game/Map/L_Hotel/"),
		TEXT("/Game/Map/Test/NPC_MainHotel"),
		TEXT("/Game/Map/Test/Props_MainHotel")
	};
}
