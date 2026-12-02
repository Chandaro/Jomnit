using UnrealBuildTool;

public class MotoFallSim : ModuleRules
{
	public MotoFallSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "PhysicsCore", "ProceduralMeshComponent" });
	}
}
