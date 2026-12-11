#pragma once

#include "../../Core/Types.h"
#include "../../Core/ModuleApi.h"
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace Transdersal::ProjectSettings {

// ---------------------------------------------------------------------------
// Core value type. Supports bool, int, float, and string (used for enum
// selections, asset references, and arbitrary text).
// ---------------------------------------------------------------------------
enum class SettingValueType : std::uint8_t { Bool, Int, Float, String };

struct SettingValue {
    SettingValueType type = SettingValueType::Bool;
    bool b = false;
    int i = 0;
    float f = 0.0f;
    std::string s;

    [[nodiscard]] bool asBool() const noexcept { return b; }
    [[nodiscard]] int asInt() const noexcept { return i; }
    [[nodiscard]] float asFloat() const noexcept { return f; }
    [[nodiscard]] const std::string& asString() const noexcept { return s; }

    static SettingValue MakeBool(bool v) { SettingValue sv; sv.type = SettingValueType::Bool; sv.b = v; return sv; }
    static SettingValue MakeInt(int v) { SettingValue sv; sv.type = SettingValueType::Int; sv.i = v; return sv; }
    static SettingValue MakeFloat(float v) { SettingValue sv; sv.type = SettingValueType::Float; sv.f = v; return sv; }
    static SettingValue MakeString(const std::string& v) { SettingValue sv; sv.type = SettingValueType::String; sv.s = v; return sv; }

    bool operator==(const SettingValue& other) const noexcept {
        if (type != other.type) return false;
        switch (type) {
        case SettingValueType::Bool: return b == other.b;
        case SettingValueType::Int: return i == other.i;
        case SettingValueType::Float: return f == other.f;
        case SettingValueType::String: return s == other.s;
        }
        return false;
    }
    bool operator!=(const SettingValue& other) const noexcept {
        return !(*this == other);
    }
};

// ---------------------------------------------------------------------------
// Describes a single registered setting.
// ---------------------------------------------------------------------------
struct TD_PROJECT_API SettingDescriptor {
    std::string id;                 // e.g. "rendering.shadows_enabled"
    std::string displayName;        // e.g. "Enable Shadows"
    std::string description;        // Human-readable tooltip text.
    std::string category;           // e.g. "Rendering"
    SettingValueType type = SettingValueType::Bool;
    SettingValue defaultValue;
    SettingValue currentValue;
    SettingValue minValue;          // numeric min (for Int/Float)
    SettingValue maxValue;          // numeric max (for Int/Float)
    std::vector<std::string> enumOptions; // valid string values (for String/enum)
    bool restartRequired = false;   // true if changing requires editor restart
    std::string assetType;          // expected asset type (e.g. "scene", "texture")
    std::function<void(const SettingValue&)> onChanged;
    std::function<bool(const SettingValue&)> validator;

    [[nodiscard]] bool isDirty() const noexcept {
        return currentValue != defaultValue;
    }
};

// ---------------------------------------------------------------------------
// Category descriptor for the settings navigation tree.
// ---------------------------------------------------------------------------
struct TD_PROJECT_API SettingsCategory {
    std::string id;                 // e.g. "rendering"
    std::string displayName;        // e.g. "Rendering"
    std::string description;        // Tooltip text.
    int order = 0;                  // Sort order in the sidebar.
    bool collapsed = false;
};

// ---------------------------------------------------------------------------
// Global registry. Settings are registered once (typically at engine/plugin
// startup) and looked up by ID or category. The registry owns all descriptors.
// ---------------------------------------------------------------------------
class TD_PROJECT_API ProjectSettingsRegistry {
public:
    ProjectSettingsRegistry() = default;
    ~ProjectSettingsRegistry() = default;
    ProjectSettingsRegistry(const ProjectSettingsRegistry&) = delete;
    ProjectSettingsRegistry& operator=(const ProjectSettingsRegistry&) = delete;

    // Registers a setting descriptor. Returns false if the ID already exists.
    bool Register(const SettingDescriptor& desc);

    // Looks up a setting by ID. Returns nullptr if not found.
    SettingDescriptor* Find(const std::string& id) noexcept;
    const SettingDescriptor* Find(const std::string& id) const noexcept;

    // All settings in a category (empty vector if category unknown).
    std::vector<SettingDescriptor*> GetByCategory(const std::string& category) noexcept;
    const std::vector<SettingDescriptor*> GetByCategory(const std::string& category) const noexcept;

    // All category IDs in registration order.
    const std::vector<std::string>& GetCategories() const noexcept { return categories_; }

    // Register a category (for ordering/display). Call before Register() for
    // settings in that category.
    void RegisterCategory(const SettingsCategory& cat);

    // Builds the category index from all registered settings. Call once after
    // all settings have been registered.
    void BuildIndex();

    // Returns all settings (for iteration by the manager).
    const std::unordered_map<std::string, SettingDescriptor>& AllSettings() const noexcept {
        return settings_;
    }

private:
    friend class ProjectSettingsManager;

    std::unordered_map<std::string, SettingDescriptor> settings_;
    std::vector<std::string> categories_;
    std::unordered_map<std::string, std::vector<SettingDescriptor*>> categoryIndex_;
};

// ---------------------------------------------------------------------------
// Per-project manager. Holds the live setting values, dirty state, and
// apply/revert semantics. One instance per open project.
// ---------------------------------------------------------------------------
class TD_PROJECT_API ProjectSettingsManager {
public:
    ProjectSettingsManager();
    ~ProjectSettingsManager();
    ProjectSettingsManager(const ProjectSettingsManager&) = delete;
    ProjectSettingsManager& operator=(const ProjectSettingsManager&) = delete;
    ProjectSettingsManager(ProjectSettingsManager&&) = default;
    ProjectSettingsManager& operator=(ProjectSettingsManager&&) = default;

    // Binds this manager to the global registry (call once after construction).
    void BindRegistry(ProjectSettingsRegistry* registry) noexcept { registry_ = registry; }

    // Returns true if any setting differs from its default.
    [[nodiscard]] bool IsDirty() const noexcept { return dirty_; }

    // Returns true if any setting differs from its default (full scan).
    [[nodiscard]] bool IsDirtyAny() const noexcept;

    // Recalculates the dirty flag from current values.
    void RecomputeDirty() noexcept;

    // Returns true if the given setting ID is dirty.
    [[nodiscard]] bool IsDirty(const std::string& id) const noexcept;

    // Sets a setting value. Returns false if the ID is unknown or validation
    // fails. Marks the manager dirty on success.
    bool Set(const std::string& id, const SettingValue& value);

    // Gets a setting value. Returns false if the ID is unknown.
    [[nodiscard]] bool Get(const std::string& id, SettingValue& out) const noexcept;

    // Applies all pending changes (triggers onChanged callbacks).
    bool Apply(std::string* error = nullptr);

    // Reverts all settings to their last applied (saved) values.
    void Revert();

    // Resets a single setting to its default.
    void Reset(const std::string& id);

    // Resets all settings in a category to defaults.
    void ResetCategory(const std::string& category);

    // Resets every setting to its default.
    void ResetAll();

    // Returns the registry for iteration/UI.
    [[nodiscard]] ProjectSettingsRegistry* Registry() const noexcept { return registry_; }

    // Marks all settings as clean (called after successful save).
    void MarkClean() noexcept { dirty_ = false; }

    // Serializes all current values into key=value lines prefixed with
    // "settings.". Appends to the given output stream.
    void Serialize(std::ostream& out) const;

    // Deserializes settings from key=value lines. Keys are expected to be
    // prefixed with "settings.".
    void Deserialize(std::istream& in, std::string* error = nullptr);

private:
    ProjectSettingsRegistry* registry_ = nullptr;
    // Snapshot of applied (saved) values for revert support.
    std::unordered_map<std::string, SettingValue> appliedValues_;
    bool dirty_ = false;

    bool Validate(const SettingDescriptor& desc, const SettingValue& value) const noexcept;
    void NotifyChanged(const SettingDescriptor& desc, const SettingValue& value);
};

// ---------------------------------------------------------------------------
// Global registry accessor. The registry is populated once at engine startup
// via RegisterAllSettings() and shared by all project settings managers.
// ---------------------------------------------------------------------------
TD_PROJECT_API ProjectSettingsRegistry& GetGlobalSettingsRegistry();
TD_PROJECT_API void RegisterAllSettings();

// ---------------------------------------------------------------------------
// Helper: builds a fully populated SettingDescriptor.
// ---------------------------------------------------------------------------
TD_PROJECT_API SettingDescriptor MakeDescriptor(
    std::string id,
    std::string displayName,
    std::string description,
    std::string category,
    SettingValueType type,
    SettingValue defaultValue,
    SettingValue minValue = {},
    SettingValue maxValue = {},
    std::vector<std::string> enumOptions = {},
    bool restartRequired = false,
    std::string assetType = "");

} // namespace Transdersal::ProjectSettings
