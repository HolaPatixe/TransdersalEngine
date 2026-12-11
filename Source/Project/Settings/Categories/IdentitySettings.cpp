#include "IdentitySettings.h"

namespace Transdersal::ProjectSettings::Categories {

void RegisterIdentitySettings(ProjectSettingsRegistry& registry) {
    registry.RegisterCategory({"identity", "Project Identity",
        "Basic project metadata and identification.", 0});

    SettingDescriptor d;
    d.id = "identity.name";
    d.displayName = "Project Name";
    d.description = "The display name of the project.";
    d.category = "identity";
    d.type = SettingValueType::String;
    d.defaultValue = SettingValue::MakeString("MyTransdersalGame");
    d.currentValue = SettingValue::MakeString("MyTransdersalGame");
    registry.Register(d);

    d.id = "identifier";
    d.displayName = "Project Identifier";
    d.description = "Stable unique ID used internally. Changing this may break asset references.";
    d.category = "identity";
    d.type = SettingValueType::String;
    d.defaultValue = SettingValue::MakeString("com.transdersal.myproject");
    d.currentValue = SettingValue::MakeString("com.transdersal.myproject");
    registry.Register(d);

    d.id = "identifier.version";
    d.displayName = "Project Version";
    d.description = "Version of the project (e.g. 1.0.0).";
    d.category = "identity";
    d.type = SettingValueType::String;
    d.defaultValue = SettingValue::MakeString("1.0.0");
    d.currentValue = SettingValue::MakeString("1.0.0");
    registry.Register(d);

    d.id = "identifier.company";
    d.displayName = "Company / Developer";
    d.description = "Name of the company or developer.";
    d.category = "identity";
    d.type = SettingValueType::String;
    d.defaultValue = SettingValue::MakeString("Transdersal Studios");
    d.currentValue = SettingValue::MakeString("Transdersal Studios");
    registry.Register(d);

    d.id = "identifier.description";
    d.displayName = "Description";
    d.description = "Short description of the project.";
    d.category = "identity";
    d.type = SettingValueType::String;
    d.defaultValue = SettingValue::MakeString("");
    d.currentValue = SettingValue::MakeString("");
    registry.Register(d);
}

} // namespace Transdersal::ProjectSettings::Categories
