#pragma once

#include "../Editor/ImGuiHost.h"
#include "../Project/Project.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Transdersal::EditorUI {

// Personal Hub state. Never stored inside a project file.
struct HubState {
    int section = 0; // 0 Home, 1 Projects, 2 Templates, 3 Preferences, 4 About

    // Projects section
    char searchBuf[256]{};
    int sortMode = 0;   // 0 name, 1 path, 2 recent order
    int viewMode = 0;   // 0 grid, 1 list
    bool showMissingOnly = false;
    std::string selectedPath;

    // Creation wizard
    bool createOpen = false;
    int wizardStep = 0;            // 0 name, 1 location, 2 template, 3 review
    char nameBuf[128]{ "MyTransdersalGame" };
    char folderBuf[512]{};
    int templateIndex = 0;         // 0 Empty, 1 Basic 3D, 2 Rendering Test
    std::string createError;
    bool createSuccess = false;
    std::filesystem::path createProjectPath;

    // Preferences
    char defaultFolderBuf[512]{};
    int prefViewMode = 0;
    int prefSortMode = 0;

    // Details
    bool showDetails = false;

    // Pending project launch set by section drawers; returned by DrawHub.
    std::optional<std::filesystem::path> pendingLaunch;

    std::wstring status;
    bool statusIsError = false;

    HubPreferences preferences;
    std::vector<RecentProjectEntry> recentProjects;
};

// Renders the full Transdersal Hub interface into the active ImGui frame.
// Returns an optional project path: when set, the host should launch the
// Editor with that project (the Hub stays open and keeps its state).
std::optional<std::filesystem::path> DrawHub(ID3D11ShaderResourceView* engineIcon,
                                             const EngineFonts& fonts,
                                             HubState& state,
                                             float width, float height);

} // namespace Transdersal::EditorUI
