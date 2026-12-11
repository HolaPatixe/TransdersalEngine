#pragma once

#include "ScriptProperty.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Scripting::Properties {

class PropertySerialization {
public:
    PropertySerialization() = default;
    ~PropertySerialization() = default;

    static bool Serialize(const std::filesystem::path& scenePath,
        const std::vector<ScriptProperty>& properties, std::string* error = nullptr);

    static bool Deserialize(const std::filesystem::path& scenePath,
        std::vector<ScriptProperty>& properties, std::string* error = nullptr);

    static std::string FormatPropertyLine(const ScriptProperty& prop);
    static bool ParsePropertyLine(const std::string& line, ScriptProperty& prop);
};

} // namespace Transdersal::Scripting::Properties
