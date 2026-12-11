#include "ProjectSettingsCore.h"

#include "../../Core/ModuleApi.h"
#include "Categories/IdentitySettings.h"
#include "Categories/MapsSettings.h"
#include "Categories/RenderingSettings.h"
#include "Categories/InputSettings.h"
#include "Categories/AudioSettings.h"
#include "Categories/PhysicsSettings.h"
#include "Categories/AssetSettings.h"
#include "Categories/RuntimeSettings.h"
#include "Categories/BuildSettings.h"
#include "Categories/AdvancedSettings.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>

namespace Transdersal::ProjectSettings {

// ---------------------------------------------------------------------------
// Registry
// ---------------------------------------------------------------------------

bool ProjectSettingsRegistry::Register(const SettingDescriptor& desc) {
    if (settings_.find(desc.id) != settings_.end()) return false;
    settings_.emplace(desc.id, desc);
    return true;
}

SettingDescriptor* ProjectSettingsRegistry::Find(const std::string& id) noexcept {
    auto it = settings_.find(id);
    return it == settings_.end() ? nullptr : &it->second;
}

const SettingDescriptor* ProjectSettingsRegistry::Find(const std::string& id) const noexcept {
    auto it = settings_.find(id);
    return it == settings_.end() ? nullptr : &it->second;
}

std::vector<SettingDescriptor*> ProjectSettingsRegistry::GetByCategory(
    const std::string& category) noexcept {
    auto it = categoryIndex_.find(category);
    if (it == categoryIndex_.end()) return {};
    return it->second;
}

const std::vector<SettingDescriptor*> ProjectSettingsRegistry::GetByCategory(
    const std::string& category) const noexcept {
    auto it = categoryIndex_.find(category);
    if (it == categoryIndex_.end()) return {};
    return it->second;
}

void ProjectSettingsRegistry::RegisterCategory(const SettingsCategory& cat) {
    if (std::find(categories_.begin(), categories_.end(), cat.id) != categories_.end()) return;
    categories_.push_back(cat.id);
    categoryIndex_.emplace(cat.id, std::vector<SettingDescriptor*>());
}

void ProjectSettingsRegistry::BuildIndex() {
    for (auto& [id, desc] : settings_) {
        categoryIndex_[desc.category].push_back(&desc);
    }
}

// ---------------------------------------------------------------------------
// Manager
// ---------------------------------------------------------------------------

ProjectSettingsManager::ProjectSettingsManager() = default;

ProjectSettingsManager::~ProjectSettingsManager() = default;

bool ProjectSettingsManager::IsDirty(const std::string& id) const noexcept {
    if (!registry_) return false;
    const auto* desc = registry_->Find(id);
    if (!desc) return false;
    return desc->currentValue != desc->defaultValue;
}

bool ProjectSettingsManager::Set(const std::string& id, const SettingValue& value) {
    if (!registry_) return false;
    auto* desc = registry_->Find(id);
    if (!desc) return false;

    if (!Validate(*desc, value)) return false;

    desc->currentValue = value;
    dirty_ = true;

    if (!desc->restartRequired && desc->onChanged) {
        desc->onChanged(value);
    }
    return true;
}

bool ProjectSettingsManager::Get(const std::string& id, SettingValue& out) const noexcept {
    if (!registry_) return false;
    const auto* desc = registry_->Find(id);
    if (!desc) return false;
    out = desc->currentValue;
    return true;
}

bool ProjectSettingsManager::Apply(std::string* error) {
    if (!registry_) {
        if (error) *error = "Settings registry not bound.";
        return false;
    }

    for (auto& [id, desc] : registry_->settings_) {
        if (desc.currentValue != desc.defaultValue && desc.onChanged) {
            try {
                desc.onChanged(desc.currentValue);
            } catch (const std::exception& e) {
                if (error) *error = "Apply failed for '" + id + "': " + e.what();
                return false;
            }
        }
    }

    appliedValues_.clear();
    for (const auto& [id, desc] : registry_->settings_) {
        appliedValues_[id] = desc.currentValue;
    }
    dirty_ = false;

    if (error) error->clear();
    return true;
}

void ProjectSettingsManager::Revert() {
    if (!registry_) return;

    for (auto& [id, desc] : registry_->settings_) {
        auto it = appliedValues_.find(id);
        if (it != appliedValues_.end()) {
            desc.currentValue = it->second;
        } else {
            desc.currentValue = desc.defaultValue;
        }
    }
    dirty_ = false;
}

void ProjectSettingsManager::Reset(const std::string& id) {
    if (!registry_) return;
    auto* desc = registry_->Find(id);
    if (!desc) return;
    desc->currentValue = desc->defaultValue;
    if (desc->onChanged) desc->onChanged(desc->defaultValue);
    RecomputeDirty();
}

void ProjectSettingsManager::ResetCategory(const std::string& category) {
    if (!registry_) return;
    auto settings = registry_->GetByCategory(category);
    for (auto* desc : settings) {
        desc->currentValue = desc->defaultValue;
        if (desc->onChanged) desc->onChanged(desc->defaultValue);
    }
    RecomputeDirty();
}

void ProjectSettingsManager::ResetAll() {
    if (!registry_) return;
    for (auto& [id, desc] : registry_->settings_) {
        desc.currentValue = desc.defaultValue;
        if (desc.onChanged) desc.onChanged(desc.defaultValue);
    }
    dirty_ = false;
}

bool ProjectSettingsManager::Validate(const SettingDescriptor& desc,
    const SettingValue& value) const noexcept {
    if (desc.validator && !desc.validator(value)) return false;

    switch (desc.type) {
    case SettingValueType::Int:
        if (value.type != SettingValueType::Int) return false;
        if (desc.minValue.type == SettingValueType::Int &&
            value.i < desc.minValue.i) return false;
        if (desc.maxValue.type == SettingValueType::Int &&
            value.i > desc.maxValue.i) return false;
        return true;
    case SettingValueType::Float:
        if (value.type != SettingValueType::Float) return false;
        if (desc.minValue.type == SettingValueType::Float &&
            value.f < desc.minValue.f) return false;
        if (desc.maxValue.type == SettingValueType::Float &&
            value.f > desc.maxValue.f) return false;
        return true;
    case SettingValueType::Bool:
        return value.type == SettingValueType::Bool;
    case SettingValueType::String:
        if (value.type != SettingValueType::String) return false;
        if (!desc.enumOptions.empty()) {
            return std::find(desc.enumOptions.begin(), desc.enumOptions.end(),
                value.s) != desc.enumOptions.end();
        }
        return true;
    }
    return false;
}

void ProjectSettingsManager::Serialize(std::ostream& out) const {
    if (!registry_) return;
    out << "[ProjectSettings]\n";
    for (const auto& [id, desc] : registry_->settings_) {
        out << "settings." << id << "=";
        switch (desc.type) {
        case SettingValueType::Bool: out << (desc.currentValue.b ? "1" : "0"); break;
        case SettingValueType::Int: out << desc.currentValue.i; break;
        case SettingValueType::Float: out << desc.currentValue.f; break;
        case SettingValueType::String: out << desc.currentValue.s; break;
        }
        out << "\n";
    }
}

void ProjectSettingsManager::Deserialize(std::istream& in, std::string* error) {
    if (!registry_) {
        if (error) *error = "Settings registry not bound.";
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == '[') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key.rfind("settings.", 0) != 0) continue;
        const std::string settingId = key.substr(9);
        auto* desc = registry_->Find(settingId);
        if (!desc) continue;

        SettingValue value;
        switch (desc->type) {
        case SettingValueType::Bool:
            value.type = SettingValueType::Bool;
            value.b = (val == "1" || val == "true" || val == "yes");
            break;
        case SettingValueType::Int: {
            value.type = SettingValueType::Int;
            try { value.i = std::stoi(val); } catch (...) { value.i = desc->defaultValue.i; }
            break;
        }
        case SettingValueType::Float: {
            value.type = SettingValueType::Float;
            try { value.f = std::stof(val); } catch (...) { value.f = desc->defaultValue.f; }
            break;
        }
        case SettingValueType::String:
            value.type = SettingValueType::String;
            value.s = val;
            break;
        }

        if (Validate(*desc, value)) {
            desc->currentValue = value;
        }
    }
    RecomputeDirty();
    if (error) error->clear();
}

bool ProjectSettingsManager::IsDirtyAny() const noexcept {
    if (!registry_) return false;
    for (const auto& [id, desc] : registry_->AllSettings()) {
        if (desc.currentValue != desc.defaultValue) return true;
    }
    return false;
}

void ProjectSettingsManager::RecomputeDirty() noexcept {
    dirty_ = IsDirtyAny();
}

// ---------------------------------------------------------------------------
// Global registry & registration
// ---------------------------------------------------------------------------

namespace {

ProjectSettingsRegistry* g_globalRegistry = nullptr;

} // namespace

ProjectSettingsRegistry& GetGlobalSettingsRegistry() {
    if (!g_globalRegistry) {
        g_globalRegistry = new ProjectSettingsRegistry();
    }
    return *g_globalRegistry;
}

void RegisterAllSettings() {
    auto& reg = GetGlobalSettingsRegistry();
    reg.BuildIndex();

    Categories::RegisterIdentitySettings(reg);
    Categories::RegisterMapsSettings(reg);
    Categories::RegisterRenderingSettings(reg);
    Categories::RegisterInputSettings(reg);
    Categories::RegisterAudioSettings(reg);
    Categories::RegisterPhysicsSettings(reg);
    Categories::RegisterAssetSettings(reg);
    Categories::RegisterRuntimeSettings(reg);
    Categories::RegisterBuildSettings(reg);
    Categories::RegisterAdvancedSettings(reg);

    reg.BuildIndex();
}

SettingDescriptor MakeDescriptor(
    std::string id,
    std::string displayName,
    std::string description,
    std::string category,
    SettingValueType type,
    SettingValue defaultValue,
    SettingValue minValue,
    SettingValue maxValue,
    std::vector<std::string> enumOptions,
    bool restartRequired,
    std::string assetType) {
    SettingDescriptor d;
    d.id = std::move(id);
    d.displayName = std::move(displayName);
    d.description = std::move(description);
    d.category = std::move(category);
    d.type = type;
    d.defaultValue = defaultValue;
    d.currentValue = defaultValue;
    d.minValue = minValue;
    d.maxValue = maxValue;
    d.enumOptions = std::move(enumOptions);
    d.restartRequired = restartRequired;
    d.assetType = std::move(assetType);
    return d;
}

} // namespace Transdersal::ProjectSettings
