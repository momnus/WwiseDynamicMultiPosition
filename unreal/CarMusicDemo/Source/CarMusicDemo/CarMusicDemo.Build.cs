using UnrealBuildTool;

public class CarMusicDemo : ModuleRules
{
	public CarMusicDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AkAudio", "WwiseSoundEngine", "WwiseResourceLoader", "Json" });
	}
}
