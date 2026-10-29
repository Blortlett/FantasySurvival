// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class CoopSurvival : ModuleRules
{
	public CoopSurvival(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "GameplayTags", "UMG", "Slate", "SlateCore", "EnhancedInput", "CoreOnline", "OnlineSubsystem", "OnlineSubsystemSteam", "SteamSockets", "OnlineSubsystemUtils", "NetCore", "Landscape", "Foliage", "AIModule", "NavigationSystem", "Niagara", "ControlRig", "DeveloperSettings", "PhysicsCore", "Water", "Steamworks", "AudioMixer" });

        DynamicallyLoadedModuleNames.AddRange(new string[] { "OnlineSubsystemNull" });

        PrivateDependencyModuleNames.AddRange(new string[] {  });

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
