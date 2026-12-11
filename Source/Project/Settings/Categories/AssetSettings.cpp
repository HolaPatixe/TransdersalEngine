#include "AssetSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterAssetSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"assets", "Asset Pipeline",
        "Asset import and processing defaults.", 6});

    registry.Register(MakeDescriptor(
        "assets.texture_compression", "Default Texture Compression",
        "Default compression format for imported textures.",
        "assets", SettingValueType::String,
        SettingValue::MakeString("Default"),
        {}, {}, {"Default", "None", "DXT1", "DXT5", "BC7"}));

    registry.Register(MakeDescriptor(
        "assets.generate_mips", "Generate Mipmaps",
        "Automatically generate mipmaps for imported textures.",
        "assets", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "assets.mesh_import_scale", "Mesh Import Scale",
        "Default scale factor for imported meshes.",
        "assets", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.01f), SettingValue::MakeFloat(100.0f)));

    registry.Register(MakeDescriptor(
        "assets.generate_tangents", "Generate Tangents",
        "Automatically generate tangents for imported meshes.",
        "assets", SettingValueType::Bool,
        SettingValue::MakeBool(true)));
}

} // namespace Transdersal::ProjectSettings::Categories
