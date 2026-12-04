using UnrealBuildTool;

public class Huntix : ModuleRules
{
	public Huntix(ReadOnlyTargetRules Target) : base(Target)
	{
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "HTTP",
			"Json", "JsonUtilities", "ProceduralMeshComponent",
			"UMG", "Slate", "SlateCore"
		});
	}
}
