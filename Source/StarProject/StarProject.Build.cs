using UnrealBuildTool;

public class StarProject : ModuleRules
{
    public StarProject(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false; // Scene translation units have independent file-local names.
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "RHI", "UMG", "RenderCore", "ImageCore", "Json", "AudioMixer" });
        RuntimeDependencies.Add("$(ProjectDir)/Config/LogisticsEconomy.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/StarChart/orbit editor/farstar-atlas.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/StarChart/orbit editor/index.html", StagedFileType.NonUFS);
        // The offline editor links to these project references from its notes.
        foreach (string reference in new[] {
            "Docs/FourPlanetSystem.md", "Source/StarProject/SurveyQuantum.cpp",
            "Docs/Images/AtmosphereColumns.png", "Docs/Images/MeridianAtmosphere.jpg",
            "Docs/Images/MeridianVentifactReference.jpg", "Docs/Images/MeridianVentifactModel.jpg",
            "Docs/Images/MeridianFieldServices.jpg", "Tools/RenderAtmosphereReference.py"
        })
        {
            RuntimeDependencies.Add("$(ProjectDir)/" + reference, StagedFileType.NonUFS);
        }
        if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("dxgi.lib");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "ProceduralMeshComponent" });
    }
}
