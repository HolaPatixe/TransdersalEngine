#include "PhysicsSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterPhysicsSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"physics", "Physics",
        "Physics simulation configuration.", 5});

    registry.Register(MakeDescriptor(
        "physics.gravity", "Gravity",
        "World gravity (Y axis, negative = down).",
        "physics", SettingValueType::Float,
        SettingValue::MakeFloat(-9.81f),
        SettingValue::MakeFloat(-50.0f), SettingValue::MakeFloat(0.0f)));

    registry.Register(MakeDescriptor(
        "physics.fixed_timestep", "Fixed Timestep",
        "Fixed physics simulation timestep in seconds.",
        "physics", SettingValueType::Float,
        SettingValue::MakeFloat(0.016667f),
        SettingValue::MakeFloat(0.001f), SettingValue::MakeFloat(0.1f)));

    registry.Register(MakeDescriptor(
        "physics.max_substeps", "Max Substeps",
        "Maximum physics substeps per frame.",
        "physics", SettingValueType::Int,
        SettingValue::MakeInt(8),
        SettingValue::MakeInt(1), SettingValue::MakeInt(32)));
}

} // namespace Transdersal::ProjectSettings::Categories
