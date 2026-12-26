// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Frontier : ModuleRules
{
	public Frontier(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NavigationSystem",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"Niagara",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"PhysicsCore"
		});

		PublicIncludePaths.AddRange(new string[] {
			"Frontier",
			"Frontier/Variant_Strategy",
			"Frontier/Variant_Strategy/UI",
			"Frontier/Variant_TwinStick",
			"Frontier/Variant_TwinStick/AI",
			"Frontier/Variant_TwinStick/Gameplay",
			"Frontier/Variant_TwinStick/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
