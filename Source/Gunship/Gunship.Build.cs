using UnrealBuildTool;

public class Gunship : ModuleRules
{
	public Gunship(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Lets every folder include "Shared/GunshipHub.h" and so on
		PublicIncludePaths.Add(ModuleDirectory);
		RuntimeDependencies.Add("$(ProjectDir)/Content/UI/FlightLine.png",
			"$(ModuleDir)/UI/FlightLine.png", StagedFileType.UFS);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore", "GeometryCore", "GeometryFramework",
			"MeshDescription", "StaticMeshDescription", "Json", "Slate", "SlateCore",
			"NetCore", "Sockets", "ApplicationCore", "HTTP", "ImageCore"
		});
	}
}
