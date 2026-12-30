using UnrealBuildTool;

public class Huntix : ModuleRules
{
	public Huntix(ReadOnlyTargetRules Target) : base(Target)
	{
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "HTTP",
			"Json", "JsonUtilities", "ProceduralMeshComponent",
			"UMG", "Slate", "SlateCore", "ChaosVehicles"
		});

		if (Target.bBuildEditor)
		{
			// Costruttore editor-only degli asset di locomozione Remy
			// (BlendSpace1D + AnimBP derivato dal template ThirdPerson).
			// Escluso dalle build Android/Shipping.
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd", "AnimGraph", "BlueprintGraph", "EditorScriptingUtilities",
				"AnimationDataController", "AnimationBlueprintLibrary", "IKRig"
			});
		}
	}
}
