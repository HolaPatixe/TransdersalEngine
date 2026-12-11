#include "ProjectSettingsPanel.h"

#include "../../Project/Settings/ProjectSettingsCore.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <sstream>

namespace Transdersal::EditorUI::ProjectSettings {
namespace {

std::string ToLower(const std::string& s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

bool ContainsIgnoreCase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    auto h = ToLower(haystack);
    auto n = ToLower(needle);
    return h.find(n) != std::string::npos;
}

using namespace Transdersal::ProjectSettings;

void DrawSettingControl(SettingDescriptor& desc,
    ProjectSettingsManager& manager) {
    SettingValue value;
    if (!manager.Get(desc.id, value)) return;

    ImGui::PushID(desc.id.c_str());
    ImGui::PushItemWidth(-1.0f);

    ImGui::Text("%s", desc.displayName.c_str());
    if (!desc.description.empty() && ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", desc.description.c_str());
    }

    if (desc.currentValue != desc.defaultValue) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "[modified]");
    }
    if (desc.restartRequired) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "[restart]");
    }

    bool changed = false;
    switch (desc.type) {
    case SettingValueType::Bool: {
        bool v = value.asBool();
        if (ImGui::Checkbox("##bool", &v)) {
            SettingValue nv = SettingValue::MakeBool(v);
            changed = manager.Set(desc.id, nv);
        }
        break;
    }
    case SettingValueType::Int: {
        int v = value.asInt();
        int minV = desc.minValue.asInt();
        int maxV = desc.maxValue.asInt();
        if (ImGui::InputInt("##int", &v)) {
            if (v < minV) v = minV;
            if (v > maxV) v = maxV;
            SettingValue nv = SettingValue::MakeInt(v);
            changed = manager.Set(desc.id, nv);
        }
        break;
    }
    case SettingValueType::Float: {
        float v = value.asFloat();
        float minV = desc.minValue.asFloat();
        float maxV = desc.maxValue.asFloat();
        if (ImGui::InputFloat("##float", &v, 0.0f, 0.0f, "%.3f")) {
            if (v < minV) v = minV;
            if (v > maxV) v = maxV;
            SettingValue nv = SettingValue::MakeFloat(v);
            changed = manager.Set(desc.id, nv);
        }
        break;
    }
    case SettingValueType::String: {
        static char buf[512] = {};
        std::strncpy(buf, value.asString().c_str(), sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        if (ImGui::InputText("##string", buf, sizeof(buf))) {
            SettingValue nv = SettingValue::MakeString(buf);
            changed = manager.Set(desc.id, nv);
        }
        break;
    }
    }

    if (desc.type == SettingValueType::String && !desc.enumOptions.empty()) {
        static int currentIdx = 0;
        auto it = std::find(desc.enumOptions.begin(), desc.enumOptions.end(),
            value.asString());
        if (it != desc.enumOptions.end()) {
            currentIdx = static_cast<int>(std::distance(
                desc.enumOptions.begin(), it));
        }
        if (ImGui::BeginCombo("##enum", value.asString().c_str())) {
            for (int i = 0; i < static_cast<int>(desc.enumOptions.size()); ++i) {
                bool selected = (i == currentIdx);
                if (ImGui::Selectable(desc.enumOptions[i].c_str(), selected)) {
                    currentIdx = i;
                    SettingValue nv = SettingValue::MakeString(desc.enumOptions[i]);
                    manager.Set(desc.id, nv);
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    ImGui::PopItemWidth();
    ImGui::PopID();
}

void DrawCategorySection(const std::string& catId,
    const std::string& catName,
    ProjectSettingsManager& manager,
    ProjectSettingsRegistry* registry) {
    auto settings = registry->GetByCategory(catId);
    if (settings.empty()) return;

    ImGui::PushID(catId.c_str());
    ImGui::SeparatorText(catName.c_str());

    for (auto* desc : settings) {
        DrawSettingControl(*desc, manager);
        ImGui::Spacing();
    }
    ImGui::PopID();
}

} // namespace

void DrawProjectSettingsPanel(EditorState& state) {
    auto& reg = GetGlobalSettingsRegistry();
    auto* manager = &state.project.settings;

    ImGui::BeginChild("SettingsSidebar", ImVec2(220.0f, 0.0f), true);

    ImGui::TextUnformatted("PROJECT SETTINGS");
    ImGui::Separator();

    static char searchBuf[128] = {};
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##settingsSearch",
        "Search settings...", searchBuf, sizeof(searchBuf));
    ImGui::Spacing();

    std::string searchFilter(searchBuf);
    bool anyMatched = false;

    for (const auto& catId : reg.GetCategories()) {
        auto catSettings = reg.GetByCategory(catId);
        std::vector<SettingDescriptor*> matched;
        for (auto* desc : catSettings) {
            if (searchFilter.empty() ||
                ContainsIgnoreCase(desc->displayName, searchFilter) ||
                ContainsIgnoreCase(desc->description, searchFilter) ||
                ContainsIgnoreCase(desc->id, searchFilter)) {
                matched.push_back(desc);
                anyMatched = true;
            }
        }

        if (searchFilter.empty() || !matched.empty()) {
            bool catOpen = ImGui::TreeNodeEx(catId.c_str(),
                ImGuiTreeNodeFlags_DefaultOpen |
                (searchFilter.empty() ? 0 : ImGuiTreeNodeFlags_Selected),
                "%s", catSettings.empty() ? catId.c_str() :
                catSettings.front()->displayName.c_str());
            if (catOpen) {
                for (auto* desc : matched) {
                    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf |
                        ImGuiTreeNodeFlags_NoTreePushOnOpen;
                    ImGui::Selectable(desc->displayName.c_str(), false, flags);
                }
            }
            ImGui::TreePop();
        }
    }

    if (!anyMatched && !searchFilter.empty()) {
        ImGui::TextDisabled("No settings match the search.");
    }

    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("SettingsContent", ImVec2(0.0f, 0.0f), true);

    std::string selectedCat;
    for (const auto& catId : reg.GetCategories()) {
        auto catSettings = reg.GetByCategory(catId);
        for (auto* desc : catSettings) {
            if (searchFilter.empty() ||
                ContainsIgnoreCase(desc->displayName, searchFilter) ||
                ContainsIgnoreCase(desc->description, searchFilter) ||
                ContainsIgnoreCase(desc->id, searchFilter)) {
                selectedCat = catId;
                break;
            }
        }
        if (!selectedCat.empty()) break;
    }

    if (selectedCat.empty()) {
        selectedCat = reg.GetCategories().empty() ? "" : reg.GetCategories().front();
    }

    std::string catName = selectedCat;
    for (const auto& catId : reg.GetCategories()) {
        auto catSettings = reg.GetByCategory(catId);
        if (!catSettings.empty()) {
            catName = catSettings.front()->displayName;
            break;
        }
    }

    if (!selectedCat.empty()) {
        DrawCategorySection(selectedCat, catName, *manager, &reg);
    } else {
        ImGui::TextDisabled("No settings available.");
    }

    ImGui::EndChild();

    ImGui::Separator();
    bool isDirty = manager->IsDirty();
    ImGui::TextColored(isDirty ? ImVec4(1.0f, 0.8f, 0.0f, 1.0f)
        : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
        isDirty ? "Unsaved changes" : "All settings applied");

    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 300.0f);
    if (ImGui::Button("Reset All", ImVec2(80.0f, 0.0f))) {
        manager->ResetAll();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reset all settings to defaults.");

    ImGui::SameLine();
    bool revertDisabled = !isDirty;
    if (revertDisabled) ImGui::BeginDisabled();
    if (ImGui::Button("Revert", ImVec2(80.0f, 0.0f))) {
        manager->Revert();
    }
    if (revertDisabled) ImGui::EndDisabled();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Revert unsaved changes.");

    ImGui::SameLine();
    if (revertDisabled) ImGui::BeginDisabled();
    if (ImGui::Button("Apply", ImVec2(80.0f, 0.0f))) {
        std::string err;
        if (manager->Apply(&err)) {
            state.PushToast(L"Project settings applied.", 0);
        } else {
            state.PushToast(L"Failed to apply settings: " +
                std::wstring(err.begin(), err.end()), 2);
        }
    }
    if (revertDisabled) ImGui::EndDisabled();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Apply changes to the engine.");
}

} // namespace Transdersal::EditorUI::ProjectSettings
