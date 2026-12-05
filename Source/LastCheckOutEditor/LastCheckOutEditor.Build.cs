using UnrealBuildTool;

// 에디터 전용 모듈 (에셋 검증 등). 게임 빌드(패키지)에는 포함되지 않음
public class LastCheckOutEditor : ModuleRules
{
	public LastCheckOutEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DataValidation",
		});
	}
}
