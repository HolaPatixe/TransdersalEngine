#include "RuntimeSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterRuntimeSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"runtime", "Runtime",
        "Runtime execution configuration.", 7});

    registry.Register(MakeDescriptor(
        "runtime.frame_rate_limit", "Frame Rate Limit",
        "Maximum frames per second (0 = unlimited).",
        "runtime", SettingValueType::Int,
        SettingValue::MakeInt(0),
        SettingValue::MakeInt(0), SettingValue::MakeInt(1000)));

    registry.Register(MakeDescriptor(
        "runtime.logging_level", "Logging Level",
        "Default runtime log verbosity.",
        "runtime", SettingValueType::String,
        SettingValue::MakeString("Info"),
        {}, {}, {"Debug", "Info", "Warning", "Error"}));
}

} // namespace Transdersal::ProjectSettings::Categories
