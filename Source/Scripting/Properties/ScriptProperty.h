#pragma once

#include <string>

namespace Transdersal::Scripting::Properties {

struct ScriptProperty {
    std::string name;
    std::string type;
    std::string defaultValue;
    std::string currentValue;
    bool isPublic = false;
    bool isPrivate = false;
    bool isExposed = false;
    std::string owningClass;
    std::string owningScript;
};

} // namespace Transdersal::Scripting::Properties
