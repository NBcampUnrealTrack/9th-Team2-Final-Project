// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class LastCheckOut : ModuleRules
{
	public LastCheckOut(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		RuntimeDependencies.Add(Path.Combine("$(ProjectDir)", "Localization", "*.csv"), StagedFileType.NonUFS);
		// 라틴 문자 명조 글꼴 (Noto Serif TTF + 라이선스 OFL.txt). ULCOLocalizationSubsystem이 실행 중에 파일로 읽음
		RuntimeDependencies.Add(Path.Combine("$(ProjectDir)", "Fonts", "NotoSerif", "*"), StagedFileType.NonUFS);
	
		PublicDependencyModuleNames.AddRange(new string[] 
			{ "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule", 
				"NavigationSystem", "GameplayTasks", "UMG", "Slate", "SlateCore", "MoviePlayer", 
				"GameplayTags","PhysicsCore", "DeveloperSettings", "LevelSequence", "MovieScene", "Slate", "SlateCore" });

		PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "RenderCore", "AssetRegistry" });

		PublicIncludePaths.AddRange(new string[]
		{
			"LastCheckOut", // 이게 없으면 헤더파일 인클루드시 경로를 찾지 못함.
		});
		
		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
