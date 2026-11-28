// Copyright 2026 kirzo

using UnrealBuildTool;

public class KzOnline : ModuleRules
{
	public KzOnline(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"DeveloperSettings",
				"Engine",
				"NetCore",
				"OnlineSubsystem"
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"OnlineSubsystemUtils"
			}
			);
	}
}
