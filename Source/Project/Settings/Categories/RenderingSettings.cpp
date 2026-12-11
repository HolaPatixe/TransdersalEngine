#include "RenderingSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterRenderingSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"rendering", "Rendering",
        "DirectX 11 rendering configuration.", 2});

    registry.Register(MakeDescriptor(
        "rendering.preset", "Quality Preset",
        "Overall rendering quality preset.",
        "rendering", SettingValueType::String,
        SettingValue::MakeString("High"),
        {}, {}, {"Low", "Medium", "High", "Ultra", "Custom"}));

    registry.Register(MakeDescriptor(
        "rendering.vsync", "VSync",
        "Synchronize frame rate with display refresh rate.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "rendering.shadows_enabled", "Enable Shadows",
        "Enables shadow rendering.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "rendering.shadow_resolution", "Shadow Resolution",
        "Resolution of shadow maps.",
        "rendering", SettingValueType::Int,
        SettingValue::MakeInt(2048),
        SettingValue::MakeInt(512), SettingValue::MakeInt(4096)));

    registry.Register(MakeDescriptor(
        "rendering.cascade_count", "Cascade Count",
        "Number of cascaded shadow map splits.",
        "rendering", SettingValueType::Int,
        SettingValue::MakeInt(3),
        SettingValue::MakeInt(1), SettingValue::MakeInt(4)));

    registry.Register(MakeDescriptor(
        "rendering.shadow_distance", "Shadow Distance",
        "Maximum distance at which shadows are rendered.",
        "rendering", SettingValueType::Float,
        SettingValue::MakeFloat(95.0f),
        SettingValue::MakeFloat(15.0f), SettingValue::MakeFloat(350.0f)));

    registry.Register(MakeDescriptor(
        "rendering.ao_enabled", "Enable SSAO",
        "Enables screen-space ambient occlusion.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "rendering.ao_radius", "SSAO Radius",
        "Occlusion radius for SSAO.",
        "rendering", SettingValueType::Float,
        SettingValue::MakeFloat(0.75f),
        SettingValue::MakeFloat(0.1f), SettingValue::MakeFloat(5.0f)));

    registry.Register(MakeDescriptor(
        "rendering.ao_intensity", "SSAO Intensity",
        "Strength of the SSAO effect.",
        "rendering", SettingValueType::Float,
        SettingValue::MakeFloat(1.15f),
        SettingValue::MakeFloat(0.0f), SettingValue::MakeFloat(3.0f)));

    registry.Register(MakeDescriptor(
        "rendering.post_enabled", "Enable Post Processing",
        "Enables post-processing effects.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "rendering.bloom_enabled", "Enable Bloom",
        "Enables bloom post-processing effect.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "rendering.auto_exposure", "Auto Exposure",
        "Enables automatic exposure adjustment.",
        "rendering", SettingValueType::Bool,
        SettingValue::MakeBool(false)));

    registry.Register(MakeDescriptor(
        "rendering.render_scale", "Render Scale",
        "Internal render resolution scale factor.",
        "rendering", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.5f), SettingValue::MakeFloat(1.5f)));
}

} // namespace Transdersal::ProjectSettings::Categories
