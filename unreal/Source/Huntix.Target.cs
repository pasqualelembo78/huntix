// Copyright HUNTIX. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class HuntixTarget : TargetRules
{
	public HuntixTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_4;
		ExtraModuleNames.Add("Huntix");
	}
}
