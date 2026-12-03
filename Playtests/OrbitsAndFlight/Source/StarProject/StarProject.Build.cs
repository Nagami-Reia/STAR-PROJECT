using UnrealBuildTool;

public class StarProject : ModuleRules
{
    public StarProject(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "ProceduralMeshComponent", "PhysicsCore" });
        if (Target.Configuration != UnrealTargetConfiguration.Shipping)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "MovieSceneCapture", "ImageCore", "AudioMixer", "RenderCore", "RHI" });
        }
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription", "RenderCore" });
        }
    }
}
