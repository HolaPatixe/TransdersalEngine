#include "AudioSettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterAudioSettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"audio", "Audio",
        "Audio system configuration.", 4});

    registry.Register(MakeDescriptor(
        "audio.master_volume", "Master Volume",
        "Overall audio output volume.",
        "audio", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.0f), SettingValue::MakeFloat(2.0f)));

    registry.Register(MakeDescriptor(
        "audio.music_volume", "Music Volume",
        "Music audio volume.",
        "audio", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.0f), SettingValue::MakeFloat(2.0f)));

    registry.Register(MakeDescriptor(
        "audio.sfx_volume", "SFX Volume",
        "Sound effects volume.",
        "audio", SettingValueType::Float,
        SettingValue::MakeFloat(1.0f),
        SettingValue::MakeFloat(0.0f), SettingValue::MakeFloat(2.0f)));

    registry.Register(MakeDescriptor(
        "audio.spatial_audio", "Spatial Audio",
        "Enables 3D spatial audio positioning.",
        "audio", SettingValueType::Bool,
        SettingValue::MakeBool(true)));
}

} // namespace Transdersal::ProjectSettings::Categories
