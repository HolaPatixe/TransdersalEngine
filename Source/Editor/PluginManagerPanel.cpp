#include "EditorPanels.h"
#include "ImGuiTheme.h"

#include "../Plugin/PluginManager.h"
#include "../Core/CoreApi.h"

#include <imgui.h>
#include <algorithm>
#include <string>
#include <vector>

namespace Transdersal::EditorUI::Panels {

void DrawPluginManagerPanel(Plugin::PluginManager& manager, bool* p_open) {
    const float scale = ImGui::GetIO().FontGlobalScale;

    if (!ImGui::Begin("Plugin Manager", p_open, ImGuiWindowFlags_None)) {
        ImGui::End();
        return;
    }

    ImGui::TextUnformatted("Transdersal Engine Plugin Manager");
    ImGui::TextColored(TransdersalColors::kTextSub,
        "Infrastructure for future native plugin extensions. No plugins are installed.");
    ImGui::Spacing();

    const auto& plugins = manager.Plugins();

    // Summary bar
    std::size_t loaded = 0, failed = 0, disabled = 0, validated = 0;
    for (const auto& p : plugins) {
        switch (p.state) {
        case Plugin::PluginState::Loaded: ++loaded; break;
        case Plugin::PluginState::Failed: ++failed; break;
        case Plugin::PluginState::Disabled: ++disabled; break;
        case Plugin::PluginState::Validated: ++validated; break;
        default: break;
        }
    }

    ImGui::Text("Discovered: %zu   Loaded: %zu   Failed: %zu   Disabled: %zu   Pending: %zu",
        plugins.size(), loaded, failed, disabled, validated);

    ImGui::Separator();

    if (plugins.empty()) {
        ImGui::TextDisabled("No plugin manifests found in the engine or project Plugins directories.");
        ImGui::TextColored(TransdersalColors::kTextMuted,
            "Place a .tplugin manifest + entry library in Plugins/ to appear here.");
    } else {
        if (ImGui::BeginTable("##PluginTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 160.0f * scale);
            ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthFixed, 70.0f * scale);
            ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthFixed, 120.0f * scale);
            ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthFixed, 110.0f * scale);
            ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            for (const auto& p : plugins) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(p.manifest.display_name.empty() ? p.manifest.id.c_str() : p.manifest.display_name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(p.manifest.version.to_string().c_str());

                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(p.manifest.author.empty() ? "-" : p.manifest.author.c_str());

                ImGui::TableSetColumnIndex(3);
                const char* state_label = "Unknown";
                ImVec4 state_color = TransdersalColors::kTextMuted;
                switch (p.state) {
                case Plugin::PluginState::Loaded:    state_label = "Loaded";    state_color = TransdersalColors::kPlayGreen; break;
                case Plugin::PluginState::Failed:    state_label = "Failed";    state_color = TransdersalColors::kError; break;
                case Plugin::PluginState::Disabled:  state_label = "Disabled";  state_color = TransdersalColors::kTextSub; break;
                case Plugin::PluginState::Validated: state_label = "Validated"; state_color = TransdersalColors::kText; break;
                case Plugin::PluginState::WaitingDependencies: state_label = "Waiting"; state_color = TransdersalColors::kWarning; break;
                case Plugin::PluginState::ReadyToLoad: state_label = "Ready"; state_color = TransdersalColors::kText; break;
                case Plugin::PluginState::Loading:   state_label = "Loading";   state_color = TransdersalColors::kAccent; break;
                case Plugin::PluginState::Unloading: state_label = "Unloading"; state_color = TransdersalColors::kTextSub; break;
                case Plugin::PluginState::Unloaded:  state_label = "Unloaded";  state_color = TransdersalColors::kTextSub; break;
                default: break;
                }
                ImGui::TextColored(state_color, "%s", state_label);

                ImGui::TableSetColumnIndex(4);
                if (p.state == Plugin::PluginState::Failed && !p.failure_reason.empty()) {
                    ImGui::TextColored(TransdersalColors::kError, "%s", p.failure_reason.c_str());
                } else if (!p.manifest.description.empty()) {
                    ImGui::TextUnformatted(p.manifest.description.c_str());
                } else {
                    ImGui::TextDisabled("—");
                }

                // Dependency info
                if (!p.manifest.dependencies.empty()) {
                    ImGui::SameLine();
                    std::string deps;
                    for (std::size_t i = 0; i < p.manifest.dependencies.size(); ++i) {
                        if (i > 0) deps += ", ";
                        deps += p.manifest.dependencies[i];
                    }
                    ImGui::TextColored(TransdersalColors::kTextSub, "Depends: %s", deps.c_str());
                }

                // Enable/disable toggle
                ImGui::TableSetColumnIndex(4);
                const bool currently_enabled = manager.IsEnabled(p.manifest.id);
                std::string btn_label = currently_enabled ? "Disable" : "Enable";
                if (ImGui::SmallButton((btn_label + "##" + p.manifest.id).c_str())) {
                    // Toggle handled via action callback set by editor.
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Toggle plugin enable/disable state.");
                }
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::SeparatorText("Failure Details");
        bool any_failed = false;
        for (const auto& p : plugins) {
            if (p.state == Plugin::PluginState::Failed && !p.failure_reason.empty()) {
                any_failed = true;
                ImGui::TextColored(TransdersalColors::kError, "• %s: %s",
                    p.manifest.display_name.empty() ? p.manifest.id.c_str() : p.manifest.display_name.c_str(),
                    p.failure_reason.c_str());
            }
        }
        if (!any_failed) {
            ImGui::TextDisabled("No load failures.");
        }
    }

    ImGui::Spacing();
    ImGui::SeparatorText("About the Plugin API");
    ImGui::TextWrapped(
        "Transdersal Engine plugins are native DLLs that expose a versioned C "
        "API (TD_GetPluginApiTable). The engine validates the plugin API version "
        "and engine compatibility before loading. Plugins register extensions "
        "(editor panels, menu entries, asset importers, component types, runtime "
        "subsystems) through the engine API table, and all registrations are "
        "automatically removed when a plugin unloads.");

    ImGui::End();
}

} // namespace Transdersal::EditorUI::Panels
