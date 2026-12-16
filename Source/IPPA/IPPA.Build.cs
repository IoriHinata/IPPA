using UnrealBuildTool;

public class IPPA : ModuleRules
{
    public IPPA(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core", "CoreUObject", "Engine", "InputCore",
            "HTTP", "Json", "JsonUtilities", "ImageWrapper",
            "UMG", "Slate", "SlateCore"
        });
    }
}