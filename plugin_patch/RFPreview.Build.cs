using UnrealBuildTool;

public class RFPreview : ModuleRules
{
    public RFPreview(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "Json", "JsonUtilities", "HTTP", "Sockets", "SlateCore", "RenderCore", "AnimationCore", "Projects" });
        RuntimeDependencies.Add("$(PluginDir)/Resources/Entrance.jpg", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(PluginDir)/Resources/EntranceSource.txt", StagedFileType.NonUFS);
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "DesktopPlatform", "Slate", "SlateCore", "PythonScriptPlugin", "FileUtilities", "XmlParser" });
        }
    }
}
