using UnrealBuildTool;

public class Gunship : ModuleRules
{
	public Gunship(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Lets every folder include "Shared/GunshipHub.h" and so on
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore", "GeometryCore", "GeometryFramework",
			"MeshDescription", "StaticMeshDescription", "Json", "Slate", "SlateCore",
			"NetCore", "Sockets", "ApplicationCore"
		});
	}
}
