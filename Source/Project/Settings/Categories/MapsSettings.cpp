#include "MapsSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterMapsSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"maps", "Maps & Startup",
        "Startup scene and map-related configuration.", 1});

    registry.Register(MakeDescriptor(
        "maps.startup_scene", "Startup Scene",
        "The scene that loads when the project starts.",
        "maps", SettingValueType::String,
        SettingValue::MakeString("Scenes/Startup.tscene"),
        {}, {}, {"scene"}));

    registry.Register(MakeDescriptor(
        "maps.default_game_scene", "Default Game Scene",
        "The scene used when starting a new game session.",
        "maps", SettingValueType::String,
        SettingValue::MakeString("Scenes/Startup.tscene"),
        {}, {}, {"scene"}));
}

} // namespace Transdersal::ProjectSettings::Categories
