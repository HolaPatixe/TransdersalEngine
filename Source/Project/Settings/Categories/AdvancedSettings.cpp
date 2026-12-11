#include "AdvancedSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterAdvancedSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"advanced", "Advanced",
        "Advanced and diagnostic settings.", 9});

    registry.Register(MakeDescriptor(
        "advanced.diagnostic_verbosity", "Diagnostic Verbosity",
        "Verbosity level for engine diagnostics.",
        "advanced", SettingValueType::String,
        SettingValue::MakeString("Normal"),
        {}, {}, {"Minimal", "Normal", "Verbose"}));

    registry.Register(MakeDescriptor(
        "advanced.asset_validation", "Asset Validation on Load",
        "Validate asset references when loading the project.",
        "advanced", SettingValueType::Bool,
        SettingValue::MakeBool(true)));

    registry.Register(MakeDescriptor(
        "advanced.enable_asserts", "Enable Runtime Asserts",
        "Enable runtime assertion checks.",
        "advanced", SettingValueType::Bool,
        SettingValue::MakeBool(true)));
}

} // namespace Transdersal::ProjectSettings::Categories
