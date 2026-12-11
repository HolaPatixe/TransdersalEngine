#pragma once

#include "../Assets/Material.h"
#include "../Assets/Mesh.h"
#include "../Core/ModuleApi.h"
#include "../Core/Types.h"
#include "../Gameplay/Scene.h"
#include "../Project/Settings/ProjectSettingsCore.h"
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal {
struct AssetRecord {
    AssetId id = 0;
    AssetType type = AssetType::Unknown;
    std::filesystem::path path;
    bool missing = false;
};

struct RecentProjectEntry {
    std::string name;
    std::filesystem::path filePath;
    bool exists = false;
};

// Personal Hub settings. Kept in the user profile, never inside a project.
struct HubPreferences {
    std::filesystem::path defaultProjectFolder;
    int viewMode = 0;   // 0 = grid, 1 = list
    int sortMode = 0;   // 0 = name, 1 = path, 2 = recent order
};

// Project creation templates. Additive only: existing call sites keep working
// via the default parameter.
enum class ProjectTemplate : std::uint8_t {
    Empty,          // Folder structure only, empty startup scene.
    Basic3D,        // Starter scene: ground plane + directional light.
    RenderingTest,  // Starter scene plus test geometry and lights.
};

struct ProjectGraphicsConfig {
    std::string preset = "High"; // Low, Medium, High, Ultra, Custom
    bool shadowsEnabled = true;
    int shadowResolution = 2048;
    int cascadeCount = 3;
    float shadowDistance = 95.0f;
    bool localShadowsEnabled = true;
    bool aoEnabled = true;
    bool aoHalfResolution = true;
    int aoSampleCount = 16;
    float aoRadius = 0.75f;
    float aoIntensity = 1.15f;
    bool postEnabled = true;
    bool bloomEnabled = true;
    float bloomIntensity = 0.22f;
    float bloomThreshold = 1.05f;
    bool autoExposure = false;
    float exposure = 1.0f;
    float contrast = 1.04f;
    float saturation = 1.05f;
    float vignetteIntensity = 0.22f;
    float sharpening = 0.28f;
    float renderScale = 1.0f;
    bool vsync = true;
};

struct Project {
    std::string name;
    std::filesystem::path filePath;
    std::filesystem::path rootPath;
    std::filesystem::path assetRegistryPath;
    std::filesystem::path contentRoot;
    std::filesystem::path startupScenePath;
    std::filesystem::path activeScenePath;
    std::string shadowQuality = "High";
    float defaultGravity = -9.81f;
    ProjectGraphicsConfig graphics;
    ProjectSettings::ProjectSettingsManager settings;
    std::vector<AssetRecord> assets;
    Gameplay::Scene scene;
};

class TD_PROJECT_API ProjectManager {
public:
    // Pass a project folder or an explicit .tprojects path.
    static bool Create(const std::filesystem::path& location, Project& project, std::string* error = nullptr);
    static bool Create(const std::filesystem::path& location, ProjectTemplate templateType, Project& project,
                       std::string* error = nullptr);
    static bool Open(const std::filesystem::path& filePath, Project& project, std::string* error = nullptr);
    static bool ImportObj(const std::filesystem::path& projectFile, const std::filesystem::path& sourceObj, AssetRecord& imported, std::string* error = nullptr);

    static bool SaveManifest(const Project& project, std::string* error = nullptr);
    static bool SaveCatalog(const Project& project, std::string* error = nullptr);
    static bool RefreshCatalog(Project& project, std::size_t* missingCount = nullptr, std::size_t* addedCount = nullptr, std::string* error = nullptr);

    static bool ImportAsset(Project& project, const std::filesystem::path& sourceFile, AssetRecord& imported, std::string* error = nullptr);
    static bool CreateMaterialAsset(Project& project, const std::string& name, const MaterialData& material, AssetRecord& created, std::string* error = nullptr);
    static bool CreateProceduralMeshAsset(Project& project, const std::string& name, const MeshData& mesh, AssetRecord& created, std::string* error = nullptr);
    static bool CreateSceneAsset(Project& project, const std::string& name, Gameplay::Scene& newScene, AssetRecord& created, std::string* error = nullptr);
    static bool SwitchScene(Project& project, const std::filesystem::path& scenePath, std::string* error = nullptr);
    static bool SaveActiveScene(const Project& project, std::string* error = nullptr);
    static bool SaveSceneAs(Project& project, const std::filesystem::path& targetPath, AssetRecord* created = nullptr, std::string* error = nullptr);
    static bool RemoveAsset(Project& project, AssetId id, bool deleteFileFromDisk, std::string* error = nullptr);

    static AssetId ComputeAssetId(const std::filesystem::path& relativePath);
    static std::vector<RecentProjectEntry> LoadRecentProjects();
    static void RecordRecentProject(const Project& project);
    static void RemoveRecentProject(const std::filesystem::path& filePath);
    static HubPreferences LoadHubPreferences();
    static void SaveHubPreferences(const HubPreferences& preferences);
};
}
