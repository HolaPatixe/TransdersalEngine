#pragma once

#include "../Assets/Mesh.h"
#include "../Graphics/Viewport.h"
#include "../Project/Project.h"
#include <windows.h>
#include <filesystem>
#include <string>

namespace Transdersal::EditorUI::Dialogs {
bool BrowseForFolder(HWND owner, std::filesystem::path& outFolder);
bool PickColorRGB(HWND owner, Vec3& colorInOut);
bool PromptText(HWND owner, const wchar_t* title, const wchar_t* label, std::wstring& valueInOut);

struct ProceduralMeshRequest {
    int typeIndex = 0; // 0=Box, 1=UvSphere, 2=Pipe, 3=Rock, 4=CrackedWall, 5=ReliefWall, 6=Plane
    std::string assetName = "ProceduralMesh";
    float paramA = 1.0f; // radius/width/size
    float paramB = 0.2f; // wallThickness/roughness/height/relief
    float paramC = 0.2f; // jaggedness/length
    int segments = 24;
    unsigned int seed = 714;
    bool spawnInScene = true;
};

bool ShowProceduralMeshDialog(HWND owner, ProceduralMeshRequest& reqOut);
MeshData BuildRequestedProceduralMesh(const ProceduralMeshRequest& req);

bool ShowProjectSettingsDialog(HWND owner, Project& project);
bool ShowEditorPreferencesDialog(HWND owner, Graphics::ViewportRenderOptions& options);
void ShowAboutAndLogDialog(HWND owner, const std::wstring& engineSummary);
}
