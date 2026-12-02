using UnrealBuildTool;

public class MotoFallSimEditorTarget : TargetRules
{
	public MotoFallSimEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("MotoFallSim");
	}
}
