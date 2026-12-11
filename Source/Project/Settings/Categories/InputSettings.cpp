#include "InputSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterInputSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"input", "Input",
        "Input action and axis mappings.", 3});

    registry.Register(MakeDescriptor(
        "input.move_forward", "Move Forward",
        "Keyboard key bound to move forward.",
        "input", SettingValueType::String,
        SettingValue::MakeString("W")));

    registry.Register(MakeDescriptor(
        "input.move_backward", "Move Backward",
        "Keyboard key bound to move backward.",
        "input", SettingValueType::String,
        SettingValue::MakeString("S")));

    registry.Register(MakeDescriptor(
        "input.move_left", "Move Left",
        "Keyboard key bound to move left.",
        "input", SettingValueType::String,
        SettingValue::MakeString("A")));

    registry.Register(MakeDescriptor(
        "input.move_right", "Move Right",
        "Keyboard key bound to move right.",
        "input", SettingValueType::String,
        SettingValue::MakeString("D")));

    registry.Register(MakeDescriptor(
        "input.jump", "Jump",
        "Keyboard key bound to jump.",
        "input", SettingValueType::String,
        SettingValue::MakeString("Space")));

    registry.Register(MakeDescriptor(
        "input.sensitivity", "Mouse Sensitivity",
        "Mouse look sensitivity multiplier.",
        "input", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.1f), SettingValue::MakeFloat(5.0f)));
}

} // namespace Transdersal::ProjectSettings::Categories
