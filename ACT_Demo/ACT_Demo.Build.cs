// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ACT_Demo : ModuleRules
{
	public ACT_Demo(ReadOnlyTargetRules Target) : base(Target)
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
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"MotionWarping",
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"ACT_Demo",
			"ACT_Demo/Variant_Platforming",
			"ACT_Demo/Variant_Platforming/Animation",
			"ACT_Demo/Variant_Combat",
			"ACT_Demo/Variant_Combat/AI",
			"ACT_Demo/Variant_Combat/Animation",
			"ACT_Demo/Variant_Combat/Gameplay",
			"ACT_Demo/Variant_Combat/Interfaces",
			"ACT_Demo/Variant_Combat/UI",
			"ACT_Demo/Variant_SideScrolling",
			"ACT_Demo/Variant_SideScrolling/AI",
			"ACT_Demo/Variant_SideScrolling/Gameplay",
			"ACT_Demo/Variant_SideScrolling/Interfaces",
			"ACT_Demo/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
