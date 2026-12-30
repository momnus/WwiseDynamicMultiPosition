using UnrealBuildTool;

public class CarMusicDemoEditorTarget : TargetRules
{
	public CarMusicDemoEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V4;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_3;
		WindowsPlatform.CompilerVersion = "14.38.33130"; // Unreal 5.3 does not compile with 14.40 and newer
		ExtraModuleNames.Add("CarMusicDemo");
	}
}
