// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MutiPlayerLearn : ModuleRules
{
	public MutiPlayerLearn(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"SlateCore",
			"OnlineSubsystem",
			"OnlineSubsystemSteam"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"EngineSettings", "AITestSuite"
		});

		PublicIncludePaths.AddRange(new string[] {
			"MutiPlayerLearn",
			"MutiPlayerLearn/Variant_Platforming",
			"MutiPlayerLearn/Variant_Platforming/Animation",
			"MutiPlayerLearn/Variant_Combat",
			"MutiPlayerLearn/Variant_Combat/AI",
			"MutiPlayerLearn/Variant_Combat/Animation",
			"MutiPlayerLearn/Variant_Combat/Gameplay",
			"MutiPlayerLearn/Variant_Combat/Interfaces",
			"MutiPlayerLearn/Variant_Combat/UI",
			"MutiPlayerLearn/Variant_SideScrolling",
			"MutiPlayerLearn/Variant_SideScrolling/AI",
			"MutiPlayerLearn/Variant_SideScrolling/Gameplay",
			"MutiPlayerLearn/Variant_SideScrolling/Interfaces",
			"MutiPlayerLearn/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
