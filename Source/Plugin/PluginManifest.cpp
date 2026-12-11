#include "PluginManifest.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace Transdersal::Plugin {
namespace {

std::string Trim(std::string s) noexcept {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool ParseVersionComponent(const std::string& part, std::uint32_t& out) noexcept {
    if (part.empty()) return false;
    for (char c : part) {
        if (!static_cast<bool>(std::isdigit(static_cast<unsigned char>(c)))) return false;
    }
    try {
        out = static_cast<std::uint32_t>(std::stoul(part));
    } catch (...) {
        return false;
    }
    return true;
}

} // namespace

bool PluginVersion::operator<(const PluginVersion& other) const noexcept {
    if (major != other.major) return major < other.major;
    if (minor != other.minor) return minor < other.minor;
    return patch < other.patch;
}

bool PluginVersion::operator<=(const PluginVersion& other) const noexcept {
    return (*this < other) || (*this == other);
}

bool PluginVersion::operator>=(const PluginVersion& other) const noexcept {
    return !(*this < other);
}

bool PluginVersion::operator>(const PluginVersion& other) const noexcept {
    return !(*this <= other);
}

std::string PluginVersion::to_string() const noexcept {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u", major, minor, patch);
    return buf;
}

bool PluginVersion::parse(const std::string& text, PluginVersion& out) noexcept {
    std::uint32_t major = 0, minor = 0, patch = 0;
    std::size_t dot1 = text.find('.');
    if (dot1 == std::string::npos) {
        // Allow bare major version.
        if (!ParseVersionComponent(text, major)) return false;
        out = {major, 0, 0};
        return true;
    }
    std::size_t dot2 = text.find('.', dot1 + 1);
    if (dot2 == std::string::npos) {
        if (!ParseVersionComponent(text.substr(0, dot1), major)) return false;
        if (!ParseVersionComponent(text.substr(dot1 + 1), minor)) return false;
        out = {major, minor, 0};
        return true;
    }
    if (!ParseVersionComponent(text.substr(0, dot1), major)) return false;
    if (!ParseVersionComponent(text.substr(dot1 + 1, dot2 - dot1 - 1), minor)) return false;
    if (!ParseVersionComponent(text.substr(dot2 + 1), patch)) return false;
    out = {major, minor, patch};
    return true;
}

bool PluginManifest::is_valid() const noexcept {
    if (id.empty()) return false;
    // Stable IDs use reverse-domain style with no spaces.
    for (char c : id) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') return false;
    }
    if (entry_library.empty()) return false;
    return true;
}

namespace {

std::string ReadLineValue(const std::string& line, const char* key) {
    const std::string prefix = std::string(key) + "=";
    if (line.rfind(prefix, 0) != 0) return {};
    return Trim(line.substr(prefix.size()));
}

} // namespace

bool ParsePluginManifest(const std::filesystem::path& manifest_path,
    PluginManifest& out, std::string* error) noexcept {
    out = PluginManifest{};
    out.manifest_path = manifest_path;

    if (!std::filesystem::exists(manifest_path)) {
        if (error) *error = "Manifest file does not exist: " + manifest_path.string();
        return false;
    }
    if (!std::filesystem::is_regular_file(manifest_path)) {
        if (error) *error = "Manifest path is not a regular file: " + manifest_path.string();
        return false;
    }

    std::ifstream input(manifest_path);
    input.imbue(std::locale::classic());
    if (!input) {
        if (error) *error = "Could not open manifest file: " + manifest_path.string();
        return false;
    }

    std::string line;
    std::size_t line_number = 0;
    bool header_seen = false;
    while (std::getline(input, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;

        if (!header_seen) {
            if (trimmed != "TRANSDERSAL_PLUGIN_MANIFEST 1") {
                if (error) *error = "Unsupported manifest header or version at line " +
                    std::to_string(line_number) + ": " + trimmed;
                return false;
            }
            header_seen = true;
            continue;
        }

        if (auto v = ReadLineValue(line, "id"); !v.empty()) out.id = v;
        else if (auto v = ReadLineValue(line, "name"); !v.empty()) out.display_name = v;
        else if (auto v = ReadLineValue(line, "description"); !v.empty()) out.description = v;
        else if (auto v = ReadLineValue(line, "author"); !v.empty()) out.author = v;
        else if (auto v = ReadLineValue(line, "version"); !v.empty()) {
            if (!PluginVersion::parse(v, out.version)) {
                if (error) *error = "Invalid plugin version at line " + std::to_string(line_number) + ": " + v;
                return false;
            }
        } else if (auto v = ReadLineValue(line, "api_version"); !v.empty()) {
            if (!PluginVersion::parse(v, out.api_version)) {
                if (error) *error = "Invalid plugin API version at line " + std::to_string(line_number) + ": " + v;
                return false;
            }
        } else if (auto v = ReadLineValue(line, "required_engine_version"); !v.empty()) {
            if (!PluginVersion::parse(v, out.required_engine_version)) {
                if (error) *error = "Invalid required engine version at line " + std::to_string(line_number) + ": " + v;
                return false;
            }
        } else if (auto v = ReadLineValue(line, "engine_version_range"); !v.empty()) {
            out.engine_version_range = v;
        } else if (auto v = ReadLineValue(line, "platform"); !v.empty()) {
            out.platform = v;
        } else if (auto v = ReadLineValue(line, "architecture"); !v.empty()) {
            out.architecture = v;
        } else if (auto v = ReadLineValue(line, "module_type"); !v.empty()) {
            if (v == "native") out.module_type = PluginModuleType::Native;
            else {
                if (error) *error = "Unknown module type at line " + std::to_string(line_number) + ": " + v;
                return false;
            }
        } else if (auto v = ReadLineValue(line, "entry_library"); !v.empty()) {
            out.entry_library = v;
        } else if (auto v = ReadLineValue(line, "load_phase"); !v.empty()) {
            if (v == "startup") out.load_phase = PluginLoadPhase::Startup;
            else if (v == "runtime") out.load_phase = PluginLoadPhase::Runtime;
            else if (v == "on_demand") out.load_phase = PluginLoadPhase::OnDemand;
            else {
                if (error) *error = "Unknown load phase at line " + std::to_string(line_number) + ": " + v;
                return false;
            }
        } else if (auto v = ReadLineValue(line, "enabled"); !v.empty()) {
            out.enabled = (v == "1" || v == "true" || v == "yes");
        } else if (auto v = ReadLineValue(line, "dependency"); !v.empty()) {
            out.dependencies.push_back(v);
        } else if (auto v = ReadLineValue(line, "optional_dependency"); !v.empty()) {
            out.optional_dependencies.push_back(v);
        }
        // Unknown keys are ignored to allow forward compatibility.
    }

    if (!header_seen) {
        if (error) *error = "Missing manifest header.";
        return false;
    }

    if (error) error->clear();
    return true;
}

bool ValidatePluginManifest(const PluginManifest& manifest, std::string* error) noexcept {
    if (!manifest.is_valid()) {
        if (error) *error = "Manifest '" + manifest.id + "' is missing required fields (id or entry_library).";
        return false;
    }
    // Reject path traversal in entry library.
    const auto lib_name = manifest.entry_library.filename().string();
    if (lib_name != manifest.entry_library.string()) {
        if (error) *error = "Manifest '" + manifest.id + "' entry_library must be a bare file name, not a path.";
        return false;
    }
    if (lib_name.find("..") != std::string::npos) {
        if (error) *error = "Manifest '" + manifest.id + "' entry_library contains path traversal.";
        return false;
    }
    // No self-dependency.
    for (const auto& dep : manifest.dependencies) {
        if (dep == manifest.id) {
            if (error) *error = "Manifest '" + manifest.id + "' cannot depend on itself.";
            return false;
        }
    }
    for (const auto& dep : manifest.optional_dependencies) {
        if (dep == manifest.id) {
            if (error) *error = "Manifest '" + manifest.id + "' cannot optionally depend on itself.";
            return false;
        }
    }
    if (error) error->clear();
    return true;
}

bool IsEngineVersionCompatible(const std::string& engine_version,
    const PluginManifest& manifest, std::string* error) noexcept {
    PluginVersion engine{};
    if (!PluginVersion::parse(engine_version, engine)) {
        if (error) *error = "Cannot parse engine version: " + engine_version;
        return false;
    }
    if (engine < manifest.required_engine_version) {
        if (error) *error = "Engine version " + engine.to_string() +
            " is below required minimum " + manifest.required_engine_version.to_string() +
            " for plugin '" + manifest.id + "'.";
        return false;
    }
    // engine_version_range is informational for now; strict range checking can
    // be added when the engine ships multiple versioned releases.
    (void)manifest.engine_version_range;
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::Plugin
