using UnrealBuildTool;

public class MotoFallSimTarget : TargetRules
{
	public MotoFallSimTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("MotoFallSim");
	}
}
