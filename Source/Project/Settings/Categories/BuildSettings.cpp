#include "BuildSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterBuildSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"build", "Build & Packaging",
        "Game build and packaging configuration.", 8});

    registry.Register(MakeDescriptor(
        "build.configuration", "Build Configuration",
        "Build configuration (Debug or Release).",
        "build", SettingValueType::String,
        SettingValue::MakeString("Release"),
        {}, {}, {"Debug", "Release"}));

    registry.Register(MakeDescriptor(
        "build.output_directory", "Output Directory",
        "Directory where the packaged game is output.",
        "build", SettingValueType::String,
        SettingValue::MakeString("Builds")));

    registry.Register(MakeDescriptor(
        "build.include_debug_info", "Include Debug Info",
        "Include debug symbols in the packaged build.",
        "build", SettingValueType::Bool,
        SettingValue::MakeBool(false)));
}

} // namespace Transdersal::ProjectSettings::Categories
