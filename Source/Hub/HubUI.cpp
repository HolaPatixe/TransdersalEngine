#include "HubUI.h"

#include "../Editor/EditorTheme.h"
#include "../Editor/ImGuiTheme.h"
#include "../Core/Log.h"
#include "../Core/CoreApi.h"

#include <imgui.h>
#include <algorithm>
#include <array>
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
#include <shobjidl.h>

namespace Transdersal::EditorUI {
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

void RevealInExplorer(const std::filesystem::path& path) {
    if (path.empty()) return;
    const std::wstring args = L"/select,\"" + path.wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

bool BrowseForFolder(HWND owner, std::filesystem::path& outFolder) {
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(coHr);
    IFileOpenDialog* dialog = nullptr;
    bool result = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(L"Select Project Folder");
        if (SUCCEEDED(dialog->Show(owner))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR pathStr = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pathStr))) {
                    outFolder = pathStr;
                    CoTaskMemFree(pathStr);
                    result = true;
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (uninit) CoUninitialize();
    return result;
}

bool BrowseForProjectFile(HWND owner, std::filesystem::path& outPath) {
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(coHr);
    IFileOpenDialog* dialog = nullptr;
    bool result = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(L"Open Transdersal Project");
        const COMDLG_FILTERSPEC filter[] = {
            {L"Transdersal Project (*.tprojects)", L"*.tprojects"},
        };
        dialog->SetFileTypes(1, filter);
        dialog->SetDefaultExtension(L"tprojects");
        if (SUCCEEDED(dialog->Show(owner))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR pathStr = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pathStr))) {
                    outPath = pathStr;
                    CoTaskMemFree(pathStr);
                    result = true;
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (uninit) CoUninitialize();
    return result;
}

bool PromptText(HWND owner, const wchar_t* title, const wchar_t* label, std::wstring& valueInOut) {
    struct Payload { std::wstring label; std::wstring value; HWND edit = nullptr; };
    Payload payload{label, valueInOut};

    auto proc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<Payload*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<Payload*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_CREATE: {
            CreateWindowExW(0, L"STATIC", d->label.c_str(), WS_CHILD | WS_VISIBLE, 16, 16, 350, 22, hwnd, nullptr, nullptr, nullptr);
            d->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", d->value.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 16, 42, 350, 26, hwnd, reinterpret_cast<HMENU>(101), nullptr, nullptr);
            HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 198, 82, 80, 28, hwnd, reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 286, 82, 80, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), nullptr, nullptr);
            HFONT font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
            for (HWND h : {d->edit, ok, cancel}) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            SendMessageW(hwnd, DM_SETDEFID, reinterpret_cast<WPARAM>(ok), 0);
            SetFocus(d->edit);
            SendMessageW(d->edit, EM_SETSEL, 0, -1);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kPanel);
            return reinterpret_cast<LRESULT>(CreateSolidBrush(Colors::kPanel));
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kInput);
            return reinterpret_cast<LRESULT>(CreateSolidBrush(Colors::kInput));
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                int len = GetWindowTextLengthW(d->edit);
                std::wstring buf(static_cast<std::size_t>((std::max)(0, len)) + 1, L'\0');
                GetWindowTextW(d->edit, buf.data(), len + 1);
                buf.resize(static_cast<std::size_t>((std::max)(0, len)));
                d->value = buf;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) {
                d->value.clear();
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        case WM_CLOSE:
            d->value.clear();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = proc;
    wc.lpszClassName = L"TransdersalHubPromptDlg";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(Colors::kPanel);
    if (!GetClassInfoExW(inst, L"TransdersalHubPromptDlg", nullptr)) {
        RegisterClassExW(&wc);
    }

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TransdersalHubPromptDlg", title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 398, 155, owner, nullptr, inst, &payload);
    if (!dlg) return false;

    RECT pr{};
    GetWindowRect(owner, &pr);
    int x = pr.left + (pr.right - pr.left - 398) / 2;
    int y = pr.top + (pr.bottom - pr.top - 155) / 2;
    SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    MSG m{};
    bool done = false;
    while (!done && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_QUIT) { done = true; break; }
        if (!IsDialogMessageW(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (!IsWindow(dlg)) done = true;
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (!payload.value.empty()) {
        valueInOut = payload.value;
        return true;
    }
    return false;
}

template <std::size_t N>
void CopyFolderBuffer(char(&buffer)[N], const std::filesystem::path& folder) {
    std::snprintf(buffer, N, "%s", ToUtf8(folder.wstring()).c_str());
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

std::vector<ProjectFilter> BuildProjectList(const HubState& state) {
    std::vector<ProjectFilter> items;
    items.reserve(state.recentProjects.size());
    std::string needle = state.searchBuf;
    std::transform(needle.begin(), needle.end(), needle.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& entry : state.recentProjects) {
        std::error_code ec;
        const bool exists = std::filesystem::exists(entry.filePath, ec);
        if (state.showMissingOnly && exists) continue;
        if (!needle.empty()) {
            std::string haystack = entry.name + " " + entry.filePath.generic_u8string();
            std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (haystack.find(needle) == std::string::npos) continue;
        }
        items.push_back(ProjectFilter{&entry, exists});
    }
    if (state.sortMode == 0) {
        std::stable_sort(items.begin(), items.end(), [](const ProjectFilter& a, const ProjectFilter& b) {
            return a.entry->name < b.entry->name;
        });
    } else if (state.sortMode == 1) {
        std::stable_sort(items.begin(), items.end(), [](const ProjectFilter& a, const ProjectFilter& b) {
            return a.entry->filePath.generic_u8string() < b.entry->filePath.generic_u8string();
        });
    }
    return items;
}

void RemoveFromRecent(HubState& state, const RecentProjectEntry& entry) {
    ProjectManager::RemoveRecentProject(entry.filePath);
    state.recentProjects = ProjectManager::LoadRecentProjects();
    if (state.selectedPath == entry.filePath.generic_u8string()) state.selectedPath.clear();
    state.status = L"Removed from recent projects. Files were not deleted.";
    state.statusIsError = false;
}

const wchar_t* TemplateName(ProjectTemplate t) {
    switch (t) {
    case ProjectTemplate::Empty: return L"Empty Project";
    case ProjectTemplate::Basic3D: return L"Basic 3D Project";
    case ProjectTemplate::RenderingTest: return L"Rendering Test Project";
    default: return L"Project";
    }
}

const wchar_t* TemplateDesc(ProjectTemplate t) {
    switch (t) {
    case ProjectTemplate::Empty: return L"Empty folder structure with a blank startup scene.";
    case ProjectTemplate::Basic3D: return L"Ground plane, directional light and sky. Ready for level editing.";
    case ProjectTemplate::RenderingTest: return L"Starter scene plus test geometry and lights for rendering checks.";
    default: return L"";
    }
}

} // namespace

void DrawProjectCard(HubState& state, const ProjectFilter& item, float cardW, float cardH, float scale) {
    const auto& entry = *item.entry;
    const std::string key = entry.filePath.generic_u8string();
    ImGui::PushID(key.c_str());
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kPanelBg);
    ImGui::BeginChild("card", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

    ImGui::BeginGroup();
    ImGui::TextUnformatted(entry.name.c_str());
    ImGui::TextColored(item.exists ? TransdersalColors::kPlayGreen : TransdersalColors::kError,
        item.exists ? "READY" : "MISSING");
    ImGui::EndGroup();

    ImGui::Spacing();
    const std::string pathText = entry.filePath.generic_u8string();
    ImGui::TextColored(TransdersalColors::kTextSub, "%.*s", static_cast<int>(cardW / (7.0f * scale)), pathText.c_str());
    ImGui::TextColored(TransdersalColors::kTextMuted, "Modified %s",
        FormatFileTime(std::filesystem::last_write_time(entry.filePath)).c_str());

    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 36.0f * scale);
    if (item.exists) {
        if (AccentButton("Open", ImVec2(70.0f * scale, 26.0f * scale))) {
            state.pendingLaunch = entry.filePath;
        }
    } else {
        ImGui::BeginDisabled();
        ImGui::Button("Open", ImVec2(70.0f * scale, 26.0f * scale));
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::Button("...", ImVec2(30.0f * scale, 26.0f * scale))) {
        ImGui::OpenPopup("CardMenu");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("More actions");
    if (ImGui::BeginPopup("CardMenu")) {
        if (ImGui::MenuItem("Show in Explorer")) RevealInExplorer(entry.filePath);
        if (ImGui::MenuItem("Details")) state.selectedPath = key;
        ImGui::Separator();
        if (ImGui::MenuItem("Remove from recent")) RemoveFromRecent(state, entry);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (state.selectedPath == key) ImGui::TextColored(TransdersalColors::kAccent, "selected");
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopID();
}

void DrawProjectRow(HubState& state, const ProjectFilter& item, float scale) {
    const auto& entry = *item.entry;
    const std::string key = entry.filePath.generic_u8string();
    ImGui::PushID(key.c_str());
    if (ImGui::Selectable("##row", state.selectedPath == key, ImGuiSelectableFlags_None,
        ImVec2(0.0f, 30.0f * scale))) {
        state.selectedPath = key;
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
        if (ImGui::SmallButton("Open")) state.pendingLaunch = entry.filePath;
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

void DrawProjectDetails(HubState& state, const std::vector<ProjectFilter>& items, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kChildBg);
    ImGui::BeginChild("ProjectDetails", ImVec2(-1.0f, height), true);
    ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT DETAILS");
    ImGui::Separator();
    const ProjectFilter* selected = nullptr;
    for (const auto& item : items) {
        if (item.entry->filePath.generic_u8string() == state.selectedPath) selected = &item;
    }
    if (!selected) {
        ImGui::TextDisabled("Select a project to see its details.");
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return;
    }
    const auto& entry = *selected->entry;
    ImGui::TextUnformatted(entry.name.c_str());
    ImGui::Text("Manifest: %s", entry.filePath.generic_u8string().c_str());
    ImGui::Text("Folder:   %s", entry.filePath.parent_path().generic_u8string().c_str());
    ImGui::Text("Modified: %s", FormatFileTime(std::filesystem::last_write_time(entry.filePath)).c_str());
    ImGui::Text("State:    %s", selected->exists ? "available" : "missing on disk");
    if (selected->exists) {
        if (ImGui::Button("Open Project")) state.pendingLaunch = entry.filePath;
        ImGui::SameLine();
        if (ImGui::Button("Show in Explorer")) RevealInExplorer(entry.filePath);
    } else {
        if (ImGui::Button("Remove from recent")) RemoveFromRecent(state, entry);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DrawHome(HubState& state, float scale, float contentW, float contentH) {
    (void)contentW;
    (void)contentH;
    ImGui::TextUnformatted("Welcome to Transdersal Hub");
    ImGui::TextColored(TransdersalColors::kTextSub,
        "Create a project, reopen recent work, or browse a project manifest.");
    ImGui::Spacing();
    if (AccentButton("New Project", ImVec2(150.0f * scale, 34.0f * scale))) {
        state.createOpen = true;
        state.wizardStep = 0;
        state.createError.clear();
        state.createSuccess = false;
        std::snprintf(state.nameBuf, sizeof(state.nameBuf), "MyTransdersalGame");
        if (!state.preferences.defaultProjectFolder.empty()) {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                state.preferences.defaultProjectFolder.generic_u8string().c_str());
        } else {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                (std::filesystem::current_path() / "Projects").generic_u8string().c_str());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Open Project...", ImVec2(150.0f * scale, 34.0f * scale))) {
        std::filesystem::path p;
        if (BrowseForProjectFile(nullptr, p)) state.pendingLaunch = p;
    }
    ImGui::SameLine();
    if (ImGui::Button("All Projects", ImVec2(120.0f * scale, 34.0f * scale))) state.section = 1;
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

void DrawProjects(HubState& state, float scale, float contentW, float contentH) {
    const float searchW = (std::max)(140.0f, contentW * 0.30f);
    ImGui::SetNextItemWidth(searchW);
    ImGui::InputTextWithHint("##HubSearch", "Search projects...", state.searchBuf, sizeof(state.searchBuf));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f * scale);
    if (ImGui::BeginCombo("##HubSort", state.sortMode == 0 ? "Sort: Name" : state.sortMode == 1 ? "Sort: Path" : "Sort: Recent")) {
        if (ImGui::Selectable("Name", state.sortMode == 0)) state.sortMode = 0;
        if (ImGui::Selectable("Path", state.sortMode == 1)) state.sortMode = 1;
        if (ImGui::Selectable("Recent order", state.sortMode == 2)) state.sortMode = 2;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(state.viewMode == 0 ? "Grid" : "List")) state.viewMode = state.viewMode == 0 ? 1 : 0;
    ImGui::SameLine();
    ImGui::Checkbox("Only missing", &state.showMissingOnly);
    ImGui::SameLine();
    if (ImGui::Button("Add Existing...")) {
        std::filesystem::path p;
        if (BrowseForProjectFile(nullptr, p)) state.pendingLaunch = p;
    }
    ImGui::SameLine();
    if (AccentButton("New Project", ImVec2(110.0f * scale, 0.0f))) {
        state.createOpen = true;
        state.wizardStep = 0;
        state.createError.clear();
        state.createSuccess = false;
        std::snprintf(state.nameBuf, sizeof(state.nameBuf), "MyTransdersalGame");
        if (!state.preferences.defaultProjectFolder.empty()) {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                state.preferences.defaultProjectFolder.generic_u8string().c_str());
        } else {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                (std::filesystem::current_path() / "Projects").generic_u8string().c_str());
        }
    }

    ImGui::Separator();
    const auto items = BuildProjectList(state);
    const float detailsH = 132.0f * scale;
    ImGui::BeginChild("ProjectListArea", ImVec2(-1.0f, contentH - detailsH - 24.0f * scale), false);

    if (items.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled(state.recentProjects.empty()
            ? "No projects registered yet."
            : "No project matches the current search or filter.");
    } else if (state.viewMode == 0) {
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

void DrawTemplates(HubState& state, float scale) {
    ImGui::TextUnformatted("Project Templates");
    ImGui::TextColored(TransdersalColors::kTextSub, "Only templates implemented by the engine are listed.");
    ImGui::Spacing();
    static const ProjectTemplate kTemplates[] = {ProjectTemplate::Empty, ProjectTemplate::Basic3D, ProjectTemplate::RenderingTest};
    for (auto t : kTemplates) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, TransdersalColors::kPanelBg);
        ImGui::BeginChild("tplcard", ImVec2(-1.0f, 78.0f * scale), true);
        ImGui::TextUnformatted(ToUtf8(TemplateName(t)).c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 100.0f * scale);
        ImGui::TextColored(TransdersalColors::kTextSub, "TEMPLATE");
        ImGui::TextColored(TransdersalColors::kTextSub, "%s", ToUtf8(TemplateDesc(t)).c_str());
        ImGui::Spacing();
        if (AccentButton("Create from Template", ImVec2(170.0f * scale, 28.0f * scale))) {
            state.createOpen = true;
            state.wizardStep = 0;
            state.createError.clear();
            state.createSuccess = false;
            state.templateIndex = static_cast<int>(t);
            std::snprintf(state.nameBuf, sizeof(state.nameBuf), "MyTransdersalGame");
            if (!state.preferences.defaultProjectFolder.empty()) {
                std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                    state.preferences.defaultProjectFolder.generic_u8string().c_str());
            } else {
                std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                    (std::filesystem::current_path() / "Projects").generic_u8string().c_str());
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
}

void DrawPreferences(HubState& state, float scale) {
    ImGui::TextUnformatted("Preferences");
    ImGui::TextColored(TransdersalColors::kTextSub, "Personal settings. They are not stored inside projects.");
    ImGui::Spacing();

    ImGui::TextColored(TransdersalColors::kTextSub, "DEFAULT PROJECT FOLDER");
    const float browseW = 92.0f * scale;
    ImGui::SetNextItemWidth((std::max)(160.0f, ImGui::GetContentRegionAvail().x - browseW - 8.0f * scale));
    ImGui::InputText("##HubDefaultFolder", state.defaultFolderBuf, sizeof(state.defaultFolderBuf));
    ImGui::SameLine();
    if (ImGui::Button("Browse...", ImVec2(browseW, 0.0f))) {
        std::filesystem::path chosen;
        if (BrowseForFolder(nullptr, chosen)) CopyFolderBuffer(state.defaultFolderBuf, chosen);
    }

    ImGui::Spacing();
    ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT VIEW");
    if (ImGui::RadioButton("Grid", state.prefViewMode == 0)) state.prefViewMode = 0;
    ImGui::SameLine();
    if (ImGui::RadioButton("List", state.prefViewMode == 1)) state.prefViewMode = 1;
    ImGui::SameLine();
    ImGui::TextColored(TransdersalColors::kTextSub, "SORT");
    if (ImGui::RadioButton("Name", state.prefSortMode == 0)) state.prefSortMode = 0;
    ImGui::SameLine();
    if (ImGui::RadioButton("Path", state.prefSortMode == 1)) state.prefSortMode = 1;
    ImGui::SameLine();
    if (ImGui::RadioButton("Recent", state.prefSortMode == 2)) state.prefSortMode = 2;

    ImGui::Spacing();
    if (AccentButton("Save Preferences", ImVec2(170.0f * scale, 32.0f * scale))) {
        HubPreferences preferences;
        preferences.defaultProjectFolder = std::filesystem::u8path(std::string(state.defaultFolderBuf));
        preferences.viewMode = state.prefViewMode;
        preferences.sortMode = state.prefSortMode;
        ProjectManager::SaveHubPreferences(preferences);
        state.preferences = preferences;
        state.viewMode = state.prefViewMode;
        state.sortMode = state.prefSortMode;
        state.status = L"Hub preferences saved.";
        state.statusIsError = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to Defaults", ImVec2(160.0f * scale, 32.0f * scale))) {
        ProjectManager::SaveHubPreferences(HubPreferences{});
        state.preferences = HubPreferences{};
        state.prefViewMode = 0;
        state.prefSortMode = 0;
        state.viewMode = 0;
        state.sortMode = 0;
        CopyFolderBuffer(state.defaultFolderBuf, std::filesystem::current_path() / "Projects");
        state.status = L"Hub preferences reset.";
        state.statusIsError = false;
    }

    ImGui::Spacing();
    ImGui::SeparatorText("RECENT PROJECTS");
    ImGui::Text("%zu registered", state.recentProjects.size());
    if (ImGui::Button("Clear Recent Projects", ImVec2(190.0f * scale, 30.0f * scale))) {
        for (const auto& entry : state.recentProjects) ProjectManager::RemoveRecentProject(entry.filePath);
        state.recentProjects = ProjectManager::LoadRecentProjects();
        state.selectedPath.clear();
        state.status = L"Recent projects list cleared.";
        state.statusIsError = false;
    }

    ImGui::Spacing();
    ImGui::SeparatorText("ENGINE");
    if (!state.preferences.defaultProjectFolder.empty()) {
        ImGui::Text("Saved folder: %s", state.preferences.defaultProjectFolder.generic_u8string().c_str());
    } else {
        ImGui::TextDisabled("No saved folder yet.");
    }
}

void DrawAbout(HubState& state, float scale) {
    (void)scale;
    ImGui::TextUnformatted("Transdersal Hub");
    ImGui::TextColored(TransdersalColors::kTextSub, "Project entry point for Transdersal Engine.");
    ImGui::Spacing();
    ImGui::SeparatorText("BUILD INFORMATION");
    ImGui::Text("Build date: %s", __DATE__);
    ImGui::Text("Renderer: DirectX 11");
    ImGui::Text("Physics: Box3D");
    ImGui::Text("UI: Dear ImGui with docking");
    ImGui::Text("Project manifest: .tprojects");
    ImGui::Spacing();
    ImGui::SeparatorText("VERSION");
    ImGui::Text("Core: %s", TransdersalCoreVersion());
    ImGui::Spacing();
    ImGui::SeparatorText("HUB STORAGE");
    wchar_t buffer[MAX_PATH]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::filesystem::path localAppData = std::filesystem::path(buffer) / L"TransdersalEngine";
        ImGui::Text("Folder: %s", localAppData.generic_u8string().c_str());
    }
}

void DrawWizard(HubState& state, float scale, ImGuiContext*) {
    if (!state.createOpen) return;
    if (!ImGui::IsPopupOpen("New Project")) ImGui::OpenPopup("New Project");
    bool open = state.createOpen;
    ImGui::SetNextWindowSize(ImVec2(560.0f * scale, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("New Project", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(TransdersalColors::kTextSub, "NEW PROJECT");
        ImGui::Separator();
        ImGui::Spacing();

        // Step labels
        static const char* kSteps[] = {"1. Name", "2. Location", "3. Template", "4. Review & Create"};
        for (int i = 0; i < 4; ++i) {
            if (i > 0) ImGui::SameLine();
            bool active = (i == state.wizardStep);
            bool done = (i < state.wizardStep);
            ImGui::PushStyleColor(ImGuiCol_Text, active ? TransdersalColors::kAccent : (done ? TransdersalColors::kText : TransdersalColors::kTextMuted));
            ImGui::TextUnformatted(kSteps[i]);
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (state.wizardStep == 0) {
            ImGui::TextColored(TransdersalColors::kTextSub, "PROJECT NAME");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("##WizardName", state.nameBuf, sizeof(state.nameBuf));
            ImGui::TextColored(TransdersalColors::kTextSub,
                "The project name becomes the folder and .tprojects manifest name.");
        } else if (state.wizardStep == 1) {
            ImGui::TextColored(TransdersalColors::kTextSub, "LOCATION");
            const float browseW = 92.0f * scale;
            ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x - browseW - 8.0f * scale));
            ImGui::InputText("##WizardFolder", state.folderBuf, sizeof(state.folderBuf));
            ImGui::SameLine();
            if (ImGui::Button("Browse...", ImVec2(browseW, 0.0f))) {
                std::filesystem::path chosen;
                if (BrowseForFolder(nullptr, chosen)) CopyFolderBuffer(state.folderBuf, chosen);
            }
        } else if (state.wizardStep == 2) {
            ImGui::TextColored(TransdersalColors::kTextSub, "TEMPLATE");
            static const char* kTemplateLabels[] = {"Empty Project", "Basic 3D Project", "Rendering Test Project"};
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::BeginCombo("##WizardTemplate", kTemplateLabels[state.templateIndex])) {
                for (int i = 0; i < 3; ++i) {
                    if (ImGui::Selectable(kTemplateLabels[i], state.templateIndex == i)) state.templateIndex = i;
                }
                ImGui::EndCombo();
            }
            ImGui::TextColored(TransdersalColors::kTextSub, "%s", ToUtf8(TemplateDesc(static_cast<ProjectTemplate>(state.templateIndex))).c_str());
        } else {
            // Review
            const std::string projectName = state.nameBuf;
            const std::filesystem::path parent = std::filesystem::u8path(std::string(state.folderBuf));
            const std::filesystem::path finalPath = parent / ToWide(projectName);
            std::error_code ec;
            const bool folderExists = !projectName.empty() && std::filesystem::exists(finalPath, ec);
            const bool manifestExists = folderExists && std::filesystem::exists(finalPath / (projectName + ".tprojects"), ec);

            ImGui::TextColored(TransdersalColors::kTextSub, "REVIEW BEFORE CREATING");
            ImGui::Text("Name:      %s", projectName.c_str());
            ImGui::Text("Location:  %s", state.folderBuf);
            ImGui::Text("Template:  %s", ToUtf8(TemplateName(static_cast<ProjectTemplate>(state.templateIndex))).c_str());
            ImGui::Text("Final path:%s", finalPath.generic_u8string().c_str());
            if (folderExists) {
                ImGui::TextColored(TransdersalColors::kError, "A folder already exists at this path.");
            }
            if (manifestExists) {
                ImGui::TextColored(TransdersalColors::kError, "A project manifest already exists at this path.");
            }
            state.createProjectPath = finalPath;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const std::string projectName = state.nameBuf;
        const std::filesystem::path parent = std::filesystem::u8path(std::string(state.folderBuf));
        const std::filesystem::path finalPath = parent / ToWide(projectName);
        std::error_code ec;
        const bool folderExists = !projectName.empty() && std::filesystem::exists(finalPath, ec);
        const bool manifestExists = folderExists && std::filesystem::exists(finalPath / (projectName + ".tprojects"), ec);
        const bool canCreate = state.wizardStep == 3 && !projectName.empty() && state.folderBuf[0] != 0 && !folderExists && !manifestExists;

        // Navigation
        if (state.wizardStep > 0) {
            if (ImGui::Button("< Back", ImVec2(90.0f * scale, 30.0f * scale))) state.wizardStep--;
            ImGui::SameLine();
        }
        if (state.wizardStep < 3) {
            const bool stepValid = [&]() {
                switch (state.wizardStep) {
                case 0: return projectName.empty() == false;
                case 1: return state.folderBuf[0] != 0;
                case 2: return true;
                default: return true;
                }
            }();
            if (!stepValid) ImGui::BeginDisabled();
            if (ImGui::Button("Next >", ImVec2(90.0f * scale, 30.0f * scale))) state.wizardStep++;
            if (!stepValid) ImGui::EndDisabled();
        }

        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 180.0f * scale);
        if (!canCreate) ImGui::BeginDisabled();
        if (AccentButton("Create Project", ImVec2(150.0f * scale, 32.0f * scale))) {
            Project created;
            std::string err;
            if (!ProjectManager::Create(state.createProjectPath, static_cast<ProjectTemplate>(state.templateIndex), created, &err)) {
                state.createError = err;
                state.createSuccess = false;
            } else {
                state.createSuccess = true;
                state.createError.clear();
                state.recentProjects = ProjectManager::LoadRecentProjects();
                state.pendingLaunch = created.filePath;
                state.createOpen = false;
                ImGui::CloseCurrentPopup();
            }
        }
        if (!canCreate) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f * scale, 32.0f * scale))) {
            state.createOpen = false;
            ImGui::CloseCurrentPopup();
        }

        if (!state.createError.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(TransdersalColors::kError, "%s", state.createError.c_str());
        }
        if (state.createSuccess) {
            ImGui::Spacing();
            ImGui::TextColored(TransdersalColors::kPlayGreen, "Project created successfully.");
        }
        ImGui::EndPopup();
    } else if (!open) {
        state.createOpen = false;
    }
}

// DrawHub lives inside Transdersal::EditorUI (namespace closes at end of file).
std::optional<std::filesystem::path> DrawHub(ID3D11ShaderResourceView* engineIcon,
                                             const EngineFonts& fonts,
                                             HubState& state,
                                             float width, float height) {
    const float scale = fonts.scale;
    const float pad = 20.0f * scale;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, TransdersalColors::kCanvasBg);
    ImGui::Begin("##TransdersalHub", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoCollapse);

    // ---- Header ----
    ImGui::SetCursorPos(ImVec2(pad, pad * 0.7f));
    ImGui::BeginGroup();
    if (engineIcon) {
        const float iconSize = 36.0f * scale;
        ImGui::Image(reinterpret_cast<ImTextureID>(engineIcon), ImVec2(iconSize, iconSize));
        ImGui::SameLine(0.0f, 12.0f * scale);
    }
    ImGui::BeginGroup();
    if (fonts.bold) ImGui::PushFont(fonts.bold);
    ImGui::TextUnformatted("TRANSDERSAL HUB");
    if (fonts.bold) ImGui::PopFont();
    static const char* kSectionNames[] = {"Home", "Projects", "Templates", "Preferences", "About"};
    ImGui::TextColored(TransdersalColors::kTextSub, "%s", kSectionNames[(std::clamp)(state.section, 0, 4)]);
    ImGui::EndGroup();
    ImGui::EndGroup();

    const float headerButtonsW = 360.0f * scale;
    ImGui::SameLine((std::max)(240.0f, width - pad - headerButtonsW));
    if (AccentButton("New Project", ImVec2(130.0f * scale, 32.0f * scale))) {
        state.createOpen = true;
        state.wizardStep = 0;
        state.createError.clear();
        state.createSuccess = false;
        std::snprintf(state.nameBuf, sizeof(state.nameBuf), "MyTransdersalGame");
        if (!state.preferences.defaultProjectFolder.empty()) {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                state.preferences.defaultProjectFolder.generic_u8string().c_str());
        } else {
            std::snprintf(state.folderBuf, sizeof(state.folderBuf), "%s",
                (std::filesystem::current_path() / "Projects").generic_u8string().c_str());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Open Project...", ImVec2(130.0f * scale, 32.0f * scale))) {
        std::filesystem::path p;
        if (BrowseForProjectFile(nullptr, p)) state.pendingLaunch = p;
    }
    ImGui::SameLine();
    if (ImGui::Button("Preferences", ImVec2(110.0f * scale, 32.0f * scale))) {
        state.section = 3;
    }

    ImGui::SetCursorPos(ImVec2(pad, ImGui::GetCursorPosY() + 8.0f * scale));
    ImGui::Separator();

    // ---- Body ----
    const float sidebarW = 200.0f * scale;
    const float bodyTop = ImGui::GetCursorPosY();
    const float bodyH = height - bodyTop - pad * 0.6f;

    ImGui::SetCursorPos(ImVec2(pad, bodyTop));
    ImGui::BeginChild("HubSidebar", ImVec2(sidebarW, bodyH), false);
    const char* kSidebarLabels[] = {"Home", "Projects", "Templates", "Preferences", "About"};
    for (int section = 0; section < 5; ++section) {
        ImGui::PushID(section);
        if (SidebarItem(kSidebarLabels[section], state.section == section, sidebarW - 12.0f * scale, scale)) {
            state.section = section;
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(TransdersalColors::kTextMuted, "%zu recent projects", state.recentProjects.size());
    if (ImGui::Button("Refresh", ImVec2(sidebarW - 12.0f * scale, 24.0f * scale))) {
        state.recentProjects = ProjectManager::LoadRecentProjects();
    }
    ImGui::EndChild();

    const float contentX = pad + sidebarW + 16.0f * scale;
    const float contentW = width - contentX - pad;
    ImGui::SetCursorPos(ImVec2(contentX, bodyTop));
    ImGui::BeginChild("HubContent", ImVec2(contentW, bodyH), true);

    switch ((std::clamp)(state.section, 0, 4)) {
    case 0: DrawHome(state, scale, contentW, bodyH); break;
    case 1: DrawProjects(state, scale, contentW, bodyH); break;
    case 2: DrawTemplates(state, scale); break;
    case 3: DrawPreferences(state, scale); break;
    default: DrawAbout(state, scale); break;
    }

    ImGui::EndChild();

    // ---- Creation wizard modal ----
    DrawWizard(state, scale, ImGui::GetCurrentContext());

    // ---- Status line ----
    if (!state.status.empty()) {
        ImGui::SetCursorPos(ImVec2(pad, height - 24.0f * scale));
        ImGui::TextColored(state.statusIsError ? TransdersalColors::kError : TransdersalColors::kTextSub,
            "%s", ToUtf8(state.status).c_str());
    }

    ImGui::End();
    ImGui::PopStyleColor();

    return std::move(state.pendingLaunch);
}

} // namespace Transdersal::EditorUI
