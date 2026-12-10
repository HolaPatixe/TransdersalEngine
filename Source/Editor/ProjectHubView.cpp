#include "EditorPanels.h"
#include "Dialogs.h"
#include "ImGuiTheme.h"
#include "../Core/CoreApi.h"
#include "../Project/Project.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

namespace Transdersal::EditorUI::Panels {

namespace {

std::string FormatFileTime(const std::filesystem::file_time_type& time) {
    if (time == std::filesystem::file_time_type{}) return "unknown";
    const auto systemTime = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        time - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
    const std::time_t seconds = std::chrono::system_clock::to_time_t(systemTime);
    std::tm local{};
    if (localtime_s(&local, &seconds) != 0) return "unknown";
    char buffer[64]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local);
    return buffer;
}

std::string ProjectModifiedLabel(const std::filesystem::path& manifest) {
    std::error_code ec;
    return FormatFileTime(std::filesystem::last_write_time(manifest, ec));
}

void RevealInExplorer(const std::filesystem::path& path) {
    if (path.empty()) return;
    const std::wstring args = L"/select,\"" + path.wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

void CopyFolderBuffer(std::array<char, 512>& buffer, const std::filesystem::path& folder) {
    std::snprintf(buffer.data(), buffer.size(), "%s", ToUtf8(folder.wstring()).c_str());
}

bool SidebarItem(const char* label, bool selected, float width, float scale) {
    ImGui::PushStyleColor(ImGuiCol_Header, TransdersalColors::kHeaderBg);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, TransdersalColors::kHeaderHover);
    if (selected) ImGui::PushStyleColor(ImGuiCol_Text, TransdersalColors::kAccent);
    const bool pressed = ImGui::Selectable(label, selected, ImGuiSelectableFlags_None,
        ImVec2(width, 34.0f * scale));
    ImGui::PopStyleColor(selected ? 3 : 2);
    return pressed;
}

struct ProjectFilter {
    const RecentProjectEntry* entry = nullptr;
    bool exists = false;
};

std::vector<ProjectFilter> BuildProjectList(const EditorState& state) {
    std::vector<ProjectFilter> items;
    items.reserve(state.recentProjects.size());
    std::string needle = state.hubSearchBuf.data();
    std::transform(needle.begin(), needle.end(), needle.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& entry : state.recentProjects) {
        std::error_code ec;
        const bool exists = std::filesystem::exists(entry.filePath, ec);
        if (state.hubShowMissingOnly && exists) continue;
        if (!needle.empty()) {
            std::string haystack = entry.name + " " + entry.filePath.generic_u8string();
            std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (haystack.find(needle) == std::string::npos) continue;
        }
        items.push_back(ProjectFilter{&entry, exists});
    }
    if (state.hubSortMode == 0) {
        std::stable_sort(items.begin(), items.end(), [](const ProjectFilter& a, const ProjectFilter& b) {
            return a.entry->name < b.entry->name;
        });
    } else if (state.hubSortMode == 1) {
        std::stable_sort(items.begin(), items.end(), [](const ProjectFilter& a, const ProjectFilter& b) {
            return a.entry->filePath.generic_u8string() < b.entry->filePath.generic_u8string();
        });
    }
    return items;
}

void OpenProject(EditorState& state, const RecentProjectEntry& entry, bool exists) {
    if (!exists) {
        state.status = L"Project is missing on disk: " + entry.filePath.wstring();
        state.statusIsError = true;
        return;
    }
    if (state.actions.openProjectPath) state.actions.openProjectPath(entry.filePath);
}

void RemoveFromRecent(EditorState& state, const RecentProjectEntry& entry) {
    ProjectManager::RemoveRecentProject(entry.filePath);
    state.recentProjects = ProjectManager::LoadRecentProjects();
    if (state.hubSelectedPath == entry.filePath.generic_u8string()) state.hubSelectedPath.clear();
    state.status = L"Removed from recent projects. Files were not deleted.";
    state.statusIsError = false;
}

void DrawProjectCard(EditorState& state, const ProjectFilter& item, float cardW, float cardH, float scale) {
    const auto& entry = *item.entry;
    const std::string key = entry.filePath.generic_u8string();
    ImGui::PushID(key.c_str());
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kPanelBg);
    ImGui::BeginChild("card", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

    if (auto* srv = state.host.EngineIconSRV()) {
        const float iconSize = 30.0f * scale;
        ImGui::Image(reinterpret_cast<ImTextureID>(srv), ImVec2(iconSize, iconSize));
        ImGui::SameLine(0.0f, 10.0f * scale);
    }
    ImGui::BeginGroup();
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted(entry.name.c_str());
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(item.exists ? TransdersalColors::kPlayGreen : TransdersalColors::kError,
        item.exists ? "READY" : "MISSING");
    ImGui::EndGroup();

    ImGui::Spacing();
    const std::string pathText = entry.filePath.generic_u8string();
    ImGui::TextColored(TransdersalColors::kTextSub, "%.*s", static_cast<int>(cardW / (7.0f * scale)), pathText.c_str());
    ImGui::TextColored(TransdersalColors::kTextMuted, "Modified %s",
        ProjectModifiedLabel(entry.filePath).c_str());

    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 36.0f * scale);
    if (item.exists) {
        if (AccentButton("Open", ImVec2(70.0f * scale, 26.0f * scale))) OpenProject(state, entry, true);
    } else {
        ImGui::BeginDisabled();
        ImGui::Button("Open", ImVec2(70.0f * scale, 26.0f * scale));
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::Button("...", ImVec2(30.0f * scale, 26.0f * scale))) ImGui::OpenPopup("CardMenu");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("More actions");
    if (ImGui::BeginPopup("CardMenu")) {
        if (ImGui::MenuItem("Show in Explorer")) RevealInExplorer(entry.filePath);
        if (ImGui::MenuItem("Details")) state.hubSelectedPath = key;
        ImGui::Separator();
        if (ImGui::MenuItem("Remove from recent")) RemoveFromRecent(state, entry);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (state.hubSelectedPath == key) ImGui::TextColored(TransdersalColors::kAccent, "selected");
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopID();
}

void DrawProjectRow(EditorState& state, const ProjectFilter& item, float scale) {
    const auto& entry = *item.entry;
    const std::string key = entry.filePath.generic_u8string();
    ImGui::PushID(key.c_str());
    if (ImGui::Selectable("##row", state.hubSelectedPath == key, ImGuiSelectableFlags_None,
        ImVec2(0.0f, 30.0f * scale))) {
        state.hubSelectedPath = key;
    }
    ImGui::SameLine(8.0f * scale);
    ImGui::TextUnformatted(entry.name.c_str());
    ImGui::SameLine(260.0f * scale);
    ImGui::TextColored(TransdersalColors::kTextSub, "%s", entry.filePath.generic_u8string().c_str());
    ImGui::SameLine(ImGui::GetWindowWidth() - 240.0f * scale);
    ImGui::TextColored(item.exists ? TransdersalColors::kPlayGreen : TransdersalColors::kError,
        item.exists ? "READY" : "MISSING");
    ImGui::SameLine(ImGui::GetWindowWidth() - 170.0f * scale);
    if (item.exists) {
        if (ImGui::SmallButton("Open")) OpenProject(state, entry, true);
    } else {
        ImGui::BeginDisabled();
        ImGui::SmallButton("Open");
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("...")) ImGui::OpenPopup("RowMenu");
    if (ImGui::BeginPopup("RowMenu")) {
        if (ImGui::MenuItem("Show in Explorer")) RevealInExplorer(entry.filePath);
        ImGui::Separator();
        if (ImGui::MenuItem("Remove from recent")) RemoveFromRecent(state, entry);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

void DrawProjectDetails(EditorState& state, const std::vector<ProjectFilter>& items, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kChildBg);
    ImGui::BeginChild("ProjectDetails", ImVec2(-1.0f, height), true);
    ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT DETAILS");
    ImGui::Separator();
    const ProjectFilter* selected = nullptr;
    for (const auto& item : items) {
        if (item.entry->filePath.generic_u8string() == state.hubSelectedPath) selected = &item;
    }
    if (!selected) {
        ImGui::TextDisabled("Select a project to see its details.");
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return;
    }
    const auto& entry = *selected->entry;
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted(entry.name.c_str());
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::Text("Manifest: %s", entry.filePath.generic_u8string().c_str());
    ImGui::Text("Folder:   %s", entry.filePath.parent_path().generic_u8string().c_str());
    ImGui::Text("Modified: %s", ProjectModifiedLabel(entry.filePath).c_str());
    ImGui::Text("State:    %s", selected->exists ? "available" : "missing on disk");
    if (selected->exists) {
        if (ImGui::Button("Open Project")) OpenProject(state, entry, true);
        ImGui::SameLine();
        if (ImGui::Button("Show in Explorer")) RevealInExplorer(entry.filePath);
    } else {
        if (ImGui::Button("Remove from recent")) RemoveFromRecent(state, entry);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DrawCreateModal(EditorState& state, float scale) {
    if (state.hubCreateOpen && !ImGui::IsPopupOpen("New Project")) ImGui::OpenPopup("New Project");
    bool open = state.hubCreateOpen;
    ImGui::SetNextWindowSize(ImVec2(520.0f * scale, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("New Project", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT NAME");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##HubName", state.hubNameBuf.data(), state.hubNameBuf.size());

        ImGui::Spacing();
        ImGui::TextColored(TransdersalColors::kTextSub, "LOCATION");
        const float browseW = 92.0f * scale;
        ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x - browseW - 8.0f * scale));
        ImGui::InputText("##HubFolder", state.hubFolderBuf.data(), state.hubFolderBuf.size());
        ImGui::SameLine();
        if (ImGui::Button("Browse...", ImVec2(browseW, 0.0f))) {
            std::filesystem::path chosen;
            if (Dialogs::BrowseForFolder(state.window, chosen)) CopyFolderBuffer(state.hubFolderBuf, chosen);
        }

        ImGui::Spacing();
        ImGui::TextColored(TransdersalColors::kTextSub, "TEMPLATE");
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##HubTemplate", "Standard 3D Scene")) {
            ImGui::Selectable("Standard 3D Scene", true);
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("Directional light, sky, PBR floor, starter props, Box3D colliders.");

        const std::string projectName = state.hubNameBuf.data();
        const std::filesystem::path folder = std::filesystem::u8path(state.hubFolderBuf.data());
        const std::filesystem::path finalPath = folder / ToWide(projectName);
        std::error_code ec;
        const bool folderExists = !projectName.empty() && std::filesystem::exists(finalPath, ec);

        ImGui::Spacing();
        ImGui::TextColored(TransdersalColors::kTextSub, "FINAL PATH");
        ImGui::TextWrapped("%s", finalPath.generic_u8string().c_str());
        if (folderExists) {
            ImGui::TextColored(TransdersalColors::kError, "A folder already exists at this path.");
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const bool canCreate = !projectName.empty() && state.hubFolderBuf.data()[0] != 0 && !folderExists;
        if (!canCreate) ImGui::BeginDisabled();
        if (AccentButton("Create Project", ImVec2(150.0f * scale, 32.0f * scale))) {
            if (state.actions.createProject) state.actions.createProject(folder, projectName);
            state.hubCreateOpen = false;
            ImGui::CloseCurrentPopup();
        }
        if (!canCreate) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f * scale, 32.0f * scale))) {
            state.hubCreateOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (!open) {
        state.hubCreateOpen = false;
    }
}

void DrawHomeSection(EditorState& state, float scale) {
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("Welcome to Transdersal Hub");
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(TransdersalColors::kTextSub,
        "Create a project, reopen recent work, or browse a project manifest.");
    ImGui::Spacing();
    if (AccentButton("New Project", ImVec2(150.0f * scale, 34.0f * scale))) state.hubCreateOpen = true;
    ImGui::SameLine();
    if (ImGui::Button("Open Project...", ImVec2(150.0f * scale, 34.0f * scale))) {
        if (state.actions.openProjectDialog) state.actions.openProjectDialog();
    }
    ImGui::SameLine();
    if (ImGui::Button("All Projects", ImVec2(120.0f * scale, 34.0f * scale))) state.hubSection = 1;
    ImGui::Spacing();
    ImGui::SeparatorText("RECENT PROJECTS");

    const auto items = BuildProjectList(state);
    if (items.empty()) {
        ImGui::TextDisabled("No recent projects. Create a project to get started.");
        return;
    }
    const float availW = ImGui::GetContentRegionAvail().x;
    const float cardW = (std::max)(220.0f * scale, (availW - 3.0f * 12.0f * scale) / 4.0f);
    const float cardH = 156.0f * scale;
    int column = 0;
    const int perRow = (std::max)(1, static_cast<int>((availW + 12.0f * scale) / (cardW + 12.0f * scale)));
    for (std::size_t i = 0; i < items.size() && i < 8; ++i) {
        if (column > 0) ImGui::SameLine(0.0f, 12.0f * scale);
        DrawProjectCard(state, items[i], cardW, cardH, scale);
        if (++column >= perRow) column = 0;
    }
}

void DrawProjectsSection(EditorState& state, float contentW, float contentH, float scale) {
    const float searchW = (std::max)(140.0f, contentW * 0.30f);
    ImGui::SetNextItemWidth(searchW);
    ImGui::InputTextWithHint("##HubSearch", "Search projects...", state.hubSearchBuf.data(), state.hubSearchBuf.size());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f * scale);
    if (ImGui::BeginCombo("##HubSort", state.hubSortMode == 0 ? "Sort: Name" : state.hubSortMode == 1 ? "Sort: Path" : "Sort: Recent")) {
        if (ImGui::Selectable("Name", state.hubSortMode == 0)) state.hubSortMode = 0;
        if (ImGui::Selectable("Path", state.hubSortMode == 1)) state.hubSortMode = 1;
        if (ImGui::Selectable("Recent order", state.hubSortMode == 2)) state.hubSortMode = 2;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(state.hubViewMode == 0 ? "Grid" : "List")) state.hubViewMode = state.hubViewMode == 0 ? 1 : 0;
    ImGui::SameLine();
    ImGui::Checkbox("Only missing", &state.hubShowMissingOnly);
    ImGui::SameLine();
    if (ImGui::Button("Add Existing...")) {
        if (state.actions.openProjectDialog) state.actions.openProjectDialog();
    }
    ImGui::SameLine();
    if (AccentButton("New Project", ImVec2(110.0f * scale, 0.0f))) state.hubCreateOpen = true;

    ImGui::Separator();
    const auto items = BuildProjectList(state);
    const float detailsH = 132.0f * scale;
    ImGui::BeginChild("ProjectListArea", ImVec2(-1.0f, contentH - detailsH - 24.0f * scale), false);

    if (items.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled(state.recentProjects.empty()
            ? "No projects registered yet."
            : "No project matches the current search or filter.");
    } else if (state.hubViewMode == 0) {
        const float availW = ImGui::GetContentRegionAvail().x;
        const float cardW = (std::max)(210.0f * scale, (availW - 3.0f * 12.0f * scale) / 4.0f);
        const float cardH = 156.0f * scale;
        const int perRow = (std::max)(1, static_cast<int>((availW + 12.0f * scale) / (cardW + 12.0f * scale)));
        int column = 0;
        for (const auto& item : items) {
            if (column > 0) ImGui::SameLine(0.0f, 12.0f * scale);
            DrawProjectCard(state, item, cardW, cardH, scale);
            if (++column >= perRow) column = 0;
        }
    } else {
        for (const auto& item : items) DrawProjectRow(state, item, scale);
    }
    ImGui::EndChild();
    DrawProjectDetails(state, items, detailsH, scale);
}

void DrawTemplatesSection(EditorState& state, float scale) {
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("Project Templates");
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(TransdersalColors::kTextSub, "Only templates implemented by the engine are listed.");
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kPanelBg);
    ImGui::BeginChild("TemplateCard", ImVec2(-1.0f, 150.0f * scale), true);
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("Standard 3D Scene");
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(TransdersalColors::kTextSub,
        "Scene with directional light, sky, PBR floor, starter props and Box3D colliders.");
    ImGui::BulletText("Assets folder with material and scene catalogs");
    ImGui::BulletText("DirectX 11 renderer settings (CSM shadows, SSAO, ACES post-process)");
    ImGui::BulletText("No scripting and no starter game logic");
    ImGui::Spacing();
    if (AccentButton("Create from Template", ImVec2(190.0f * scale, 30.0f * scale))) state.hubCreateOpen = true;
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DrawPreferencesSection(EditorState& state, float scale) {
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("Preferences");
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(TransdersalColors::kTextSub, "Personal settings. They are not stored inside projects.");
    ImGui::Spacing();

    ImGui::TextColored(TransdersalColors::kTextSub, "DEFAULT PROJECT FOLDER");
    const float browseW = 92.0f * scale;
    ImGui::SetNextItemWidth((std::max)(160.0f, ImGui::GetContentRegionAvail().x - browseW - 8.0f * scale));
    ImGui::InputText("##HubDefaultFolder", state.hubDefaultFolderBuf.data(), state.hubDefaultFolderBuf.size());
    ImGui::SameLine();
    if (ImGui::Button("Browse...", ImVec2(browseW, 0.0f))) {
        std::filesystem::path chosen;
        if (Dialogs::BrowseForFolder(state.window, chosen)) CopyFolderBuffer(state.hubDefaultFolderBuf, chosen);
    }

    ImGui::Spacing();
    ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT VIEW");
    if (ImGui::RadioButton("Grid", state.hubViewMode == 0)) state.hubViewMode = 0;
    ImGui::SameLine();
    if (ImGui::RadioButton("List", state.hubViewMode == 1)) state.hubViewMode = 1;

    ImGui::Spacing();
    if (AccentButton("Save Preferences", ImVec2(170.0f * scale, 32.0f * scale))) {
        HubPreferences preferences;
        preferences.defaultProjectFolder = std::filesystem::u8path(state.hubDefaultFolderBuf.data());
        preferences.viewMode = state.hubViewMode;
        preferences.sortMode = state.hubSortMode;
        ProjectManager::SaveHubPreferences(preferences);
        state.hubPreferences = preferences;
        if (!preferences.defaultProjectFolder.empty()) {
            CopyFolderBuffer(state.hubFolderBuf, preferences.defaultProjectFolder);
        }
        state.status = L"Hub preferences saved.";
        state.statusIsError = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to Defaults", ImVec2(160.0f * scale, 32.0f * scale))) {
        ProjectManager::SaveHubPreferences(HubPreferences{});
        state.hubPreferences = HubPreferences{};
        state.hubViewMode = 0;
        state.hubSortMode = 0;
        CopyFolderBuffer(state.hubDefaultFolderBuf, std::filesystem::current_path() / "Projects");
        CopyFolderBuffer(state.hubFolderBuf, std::filesystem::current_path() / "Projects");
        state.status = L"Hub preferences reset.";
        state.statusIsError = false;
    }

    ImGui::Spacing();
    ImGui::SeparatorText("RECENT PROJECTS");
    ImGui::Text("%zu registered", state.recentProjects.size());
    if (ImGui::Button("Clear Recent Projects", ImVec2(190.0f * scale, 30.0f * scale))) {
        state.hubClearRecentOpen = true;
    }
    if (state.hubClearRecentOpen) ImGui::OpenPopup("Clear recent projects");
    if (ImGui::BeginPopupModal("Clear recent projects", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Remove every entry from the Hub list?");
        ImGui::TextColored(TransdersalColors::kTextSub, "Project files on disk are not deleted.");
        ImGui::Spacing();
        if (AccentButton("Clear List", ImVec2(120.0f * scale, 30.0f * scale))) {
            for (const auto& entry : state.recentProjects) ProjectManager::RemoveRecentProject(entry.filePath);
            state.recentProjects = ProjectManager::LoadRecentProjects();
            state.hubSelectedPath.clear();
            state.hubClearRecentOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f * scale, 30.0f * scale))) {
            state.hubClearRecentOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::Spacing();
    ImGui::SeparatorText("ENGINE");
    if (!state.hubPreferences.defaultProjectFolder.empty()) {
        ImGui::Text("Saved folder: %s", state.hubPreferences.defaultProjectFolder.generic_u8string().c_str());
    } else {
        ImGui::TextDisabled("No saved folder yet.");
    }
}

void DrawAboutSection(EditorState& state, float scale) {
    (void)scale;
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("Transdersal Hub");
    if (state.host.Fonts().bold) ImGui::PopFont();
    ImGui::TextColored(TransdersalColors::kTextSub, "Project entry point for Transdersal Engine.");
    ImGui::Spacing();
    ImGui::SeparatorText("BUILD INFORMATION");
    ImGui::Text("Build date: %s", __DATE__);
    ImGui::Text("Renderer: DirectX 11");
    ImGui::Text("Physics: Box3D");
    ImGui::Text("UI: Dear ImGui with docking");
    ImGui::Text("Project manifest: .tprojects");
    ImGui::Spacing();
    ImGui::SeparatorText("HUB STORAGE");
    std::filesystem::path localAppData;
    wchar_t buffer[MAX_PATH]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) localAppData = std::filesystem::path(buffer) / L"TransdersalEngine";
    if (!localAppData.empty()) {
        ImGui::Text("Folder: %s", localAppData.generic_u8string().c_str());
    }
}

} // namespace

void DrawProjectHub(EditorState& state, float width, float height) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, TransdersalColors::kCanvasBg);
    ImGui::Begin("##ProjectHub", nullptr, flags);
    ImGui::PopStyleColor();

    const float scale = state.host.Fonts().scale;
    const float pad = 20.0f * scale;

    // Header
    ImGui::SetCursorPos(ImVec2(pad, pad * 0.7f));
    ImGui::BeginGroup();
    if (auto* srv = state.host.EngineIconSRV()) {
        const float iconSize = 36.0f * scale;
        ImGui::Image(reinterpret_cast<ImTextureID>(srv), ImVec2(iconSize, iconSize));
        ImGui::SameLine(0.0f, 12.0f * scale);
    }
    ImGui::BeginGroup();
    if (state.host.Fonts().bold) ImGui::PushFont(state.host.Fonts().bold);
    ImGui::TextUnformatted("TRANSDERSAL HUB");
    if (state.host.Fonts().bold) ImGui::PopFont();
    static const char* kSectionNames[] = {"Home", "Projects", "Templates", "Preferences", "About"};
    ImGui::TextColored(TransdersalColors::kTextSub, "%s", kSectionNames[(std::clamp)(state.hubSection, 0, 4)]);
    ImGui::EndGroup();
    ImGui::EndGroup();

    const float headerButtonsW = 300.0f * scale;
    ImGui::SameLine((std::max)(240.0f, width - pad - headerButtonsW));
    if (AccentButton("New Project", ImVec2(140.0f * scale, 32.0f * scale))) state.hubCreateOpen = true;
    ImGui::SameLine();
    if (ImGui::Button("Open Project...", ImVec2(140.0f * scale, 32.0f * scale))) {
        if (state.actions.openProjectDialog) state.actions.openProjectDialog();
    }

    ImGui::SetCursorPos(ImVec2(pad, ImGui::GetCursorPosY() + 8.0f * scale));
    ImGui::Separator();

    // Body
    const float sidebarW = 190.0f * scale;
    const float bodyTop = ImGui::GetCursorPosY();
    const float bodyH = height - bodyTop - pad * 0.6f;

    ImGui::SetCursorPos(ImVec2(pad, bodyTop));
    ImGui::BeginChild("HubSidebar", ImVec2(sidebarW, bodyH), false);
    for (int section = 0; section < 5; ++section) {
        ImGui::PushID(section);
        if (SidebarItem(kSectionNames[section], state.hubSection == section, sidebarW - 12.0f * scale, scale)) {
            state.hubSection = section;
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(TransdersalColors::kTextMuted, "%zu recent projects", state.recentProjects.size());
    ImGui::EndChild();

    const float contentX = pad + sidebarW + 16.0f * scale;
    const float contentW = width - contentX - pad;
    ImGui::SetCursorPos(ImVec2(contentX, bodyTop));
    ImGui::BeginChild("HubContent", ImVec2(contentW, bodyH), false);
    switch ((std::clamp)(state.hubSection, 0, 4)) {
    case 0: DrawHomeSection(state, scale); break;
    case 1: DrawProjectsSection(state, contentW, bodyH, scale); break;
    case 2: DrawTemplatesSection(state, scale); break;
    case 3: DrawPreferencesSection(state, scale); break;
    default: DrawAboutSection(state, scale); break;
    }
    ImGui::EndChild();

    DrawCreateModal(state, scale);

    // Status line
    if (!state.status.empty()) {
        const std::string statusUtf8 = ToUtf8(state.status);
        ImGui::SetCursorPos(ImVec2(pad, height - 24.0f * scale));
        ImGui::TextColored(state.statusIsError ? TransdersalColors::kError : TransdersalColors::kTextSub,
            "%s", statusUtf8.c_str());
    }

    ImGui::End();
}

} // namespace Transdersal::EditorUI::Panels
