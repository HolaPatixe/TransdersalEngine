#include "PropertySerialization.h"

#include <fstream>
#include <sstream>

namespace Transdersal::Scripting::Properties {

bool PropertySerialization::Serialize(const std::filesystem::path& scenePath,
    const std::vector<ScriptProperty>& properties, std::string* error) {
    std::filesystem::path tempPath = scenePath;
    tempPath += L".tslprops.tmp";
    {
        std::ofstream output(tempPath, std::ios::trunc);
        if (!output) {
            if (error) *error = "Could not create property file: " + tempPath.string();
            return false;
        }
        output << "// Transdersal Script Properties\n";
        for (const auto& prop : properties) {
            if (prop.isExposed) {
                output << FormatPropertyLine(prop) << "\n";
            }
        }
        output.flush();
        if (!output) {
            if (error) *error = "Could not write property file: " + tempPath.string();
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, scenePath, ec);
    if (ec) {
        if (error) *error = "Could not finalize property file: " + scenePath.string();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool PropertySerialization::Deserialize(const std::filesystem::path& scenePath,
    std::vector<ScriptProperty>& properties, std::string* error) {
    std::ifstream input(scenePath);
    if (!input) {
        if (error) *error = "Could not open property file: " + scenePath.string();
        return false;
    }
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '/') continue;
        ScriptProperty prop;
        if (ParsePropertyLine(line, prop)) {
            properties.push_back(std::move(prop));
        }
    }
    if (error) error->clear();
    return true;
}

std::string PropertySerialization::FormatPropertyLine(const ScriptProperty& prop) {
    std::ostringstream oss;
    oss << "script_prop " << prop.name << " " << prop.type << " "
        << prop.defaultValue << " " << prop.currentValue << " "
        << (prop.isPublic ? 1 : 0) << " " << (prop.isPrivate ? 1 : 0)
        << " " << (prop.isExposed ? 1 : 0) << " "
        << prop.owningClass << " " << prop.owningScript;
    return oss.str();
}

bool PropertySerialization::ParsePropertyLine(const std::string& line, ScriptProperty& prop) {
    std::istringstream iss(line);
    std::string kind;
    iss >> kind;
    if (kind != "script_prop") return false;
    iss >> prop.name >> prop.type >> prop.defaultValue >> prop.currentValue;
    int pub, pri, exp;
    iss >> pub >> pri >> exp;
    prop.isPublic = pub != 0;
    prop.isPrivate = pri != 0;
    prop.isExposed = exp != 0;
    iss >> prop.owningClass >> prop.owningScript;
    return true;
}

} // namespace Transdersal::Scripting::Properties
