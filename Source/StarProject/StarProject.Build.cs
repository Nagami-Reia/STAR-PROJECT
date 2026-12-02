using UnrealBuildTool;

public class StarProject : ModuleRules
{
    public StarProject(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false; // Scene translation units have independent file-local names.
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "RHI", "UMG", "RenderCore", "ImageCore" });
        if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("dxgi.lib");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "ProceduralMeshComponent" });
    }
}
