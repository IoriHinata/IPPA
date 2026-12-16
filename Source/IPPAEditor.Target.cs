using UnrealBuildTool;
using System.Collections.Generic;

public class IPPAEditorTarget : TargetRules
{
    public IPPAEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
        ExtraModuleNames.Add("IPPA");
    }
}