#include "Project.h"
#include "../Assets/MaterialIO.h"
#include "../Assets/MeshIO.h"
#include "../Assets/TextureIO.h"
#include "../Core/Log.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace Transdersal {
namespace {
bool Fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    Core::Log::Error("Project", message);
    return false;
}

bool IsSafeRelative(const std::filesystem::path& path) {
    if (path.empty() || path.is_absolute()) return false;
    for (const auto& component : path) if (component == "..") return false;
    return true;
}

std::wstring LowerExt(const std::filesystem::path& path) {
    std::wstring ext = path.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return ext;
}

std::string TypeCode(AssetType type) {
    switch (type) {
    case AssetType::Mesh: return "mesh";
    case AssetType::Material: return "material";
    case AssetType::Texture: return "texture";
    case AssetType::Shader: return "shader";
    case AssetType::Scene: return "scene";
    case AssetType::Blueprint: return "blueprint";
    default: return "unknown";
    }
}

bool ParseType(const std::string& text, AssetType& type) {
    if (text == "mesh") type = AssetType::Mesh;
    else if (text == "material") type = AssetType::Material;
    else if (text == "texture") type = AssetType::Texture;
    else if (text == "shader") type = AssetType::Shader;
    else if (text == "scene") type = AssetType::Scene;
    else if (text == "blueprint") type = AssetType::Blueprint;
    else return false;
    return true;
}

bool IsInterchangeMeshFormat(const std::wstring& ext) {
    return ext == L".obj" || ext == L".fbx" || ext == L".gltf" || ext == L".glb" ||
        ext == L".dae" || ext == L".3ds" || ext == L".ply" || ext == L".stl" || ext == L".blend";
}

AssetType InferAssetTypeFromPath(const std::filesystem::path& path) {
    const std::wstring ext = LowerExt(path);
    if (ext == L".tmesh") return AssetType::Mesh;
    if (ext == L".tmat") return AssetType::Material;
    if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" || ext == L".tga" ||
        ext == L".tif" || ext == L".tiff" || ext == L".dds" || ext == L".hdr") return AssetType::Texture;
    if (ext == L".hlsl") return AssetType::Shader;
    if (ext == L".tscene") return AssetType::Scene;
    if (ext == L".tbp" || ext == L".blueprint") return AssetType::Blueprint;
    return AssetType::Unknown;
}

bool WriteCatalog(const Project& project, std::string* error) {
    std::filesystem::path tempPath = project.assetRegistryPath;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::trunc);
        output.imbue(std::locale::classic());
        if (!output) return Fail(error, "Could not create Content.tassets.");
        output << "TRANSDERSAL_ASSET_CATALOG 1\n";
        for (const auto& asset : project.assets) {
            output << std::hex << std::setw(16) << std::setfill('0') << asset.id << std::dec << '\t'
                   << TypeCode(asset.type) << '\t' << asset.path.generic_string() << '\n';
        }
        output.flush();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Could not write Content.tassets.");
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, project.assetRegistryPath, ec);
    if (ec) {
        std::filesystem::remove(project.assetRegistryPath, ec);
        ec.clear();
        std::filesystem::rename(tempPath, project.assetRegistryPath, ec);
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Could not finalize Content.tassets.");
        }
    }
    return true;
}

bool ReadCatalog(Project& project, std::string* error) {
    std::ifstream input(project.assetRegistryPath);
    input.imbue(std::locale::classic());
    if (!input) return Fail(error, "The project asset catalog is missing: " + project.assetRegistryPath.string());
    std::string line;
    if (!std::getline(input, line)) return Fail(error, "Invalid .tassets header or unsupported catalog version.");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "TRANSDERSAL_ASSET_CATALOG 1")
        return Fail(error, "Invalid .tassets header or unsupported catalog version.");
    std::vector<AssetRecord> assets;
    std::unordered_set<AssetId> seenIds;
    std::unordered_set<std::string> seenPaths;
    std::size_t lineNumber = 1;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const std::size_t first = line.find('\t');
        const std::size_t second = first == std::string::npos ? first : line.find('\t', first + 1);
        if (first == std::string::npos || second == std::string::npos)
            return Fail(error, "Malformed .tassets record at line " + std::to_string(lineNumber));
        AssetRecord record;
        try {
            record.id = std::stoull(line.substr(0, first), nullptr, 16);
        } catch (...) {
            return Fail(error, "Invalid asset ID at .tassets line " + std::to_string(lineNumber));
        }
        if (!ParseType(line.substr(first + 1, second - first - 1), record.type))
            return Fail(error, "Unknown asset type at .tassets line " + std::to_string(lineNumber));
        record.path = std::filesystem::u8path(line.substr(second + 1));
        if (!record.id || !IsSafeRelative(record.path))
            return Fail(error, "Unsafe asset path or empty ID at .tassets line " + std::to_string(lineNumber));
        if (!seenIds.insert(record.id).second || !seenPaths.insert(record.path.generic_string()).second) {
            Core::Log::Warning("Project", "Skipping duplicate catalog entry: " + record.path.generic_string());
            continue;
        }
        record.missing = !std::filesystem::exists(project.rootPath / record.path);
        assets.push_back(std::move(record));
    }
    project.assets = std::move(assets);
    return true;
}

std::filesystem::path UniqueDestinationPath(const std::filesystem::path& folder, const std::wstring& stem, const std::wstring& ext) {
    const std::wstring cleanStem = stem.empty() ? L"Asset" : stem;
    for (unsigned int suffix = 0; suffix < 10000; ++suffix) {
        const std::wstring tail = suffix == 0 ? L"" : L"_" + std::to_wstring(suffix);
        std::filesystem::path candidate = folder / (cleanStem + tail + ext);
        if (!std::filesystem::exists(candidate)) return candidate;
    }
    return {};
}

std::filesystem::path HubPreferencesFilePath() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buffer) / L"TransdersalEngine" / L"hub_preferences.txt";
    }
#endif
    return std::filesystem::temp_directory_path() / L"TransdersalEngine" / L"hub_preferences.txt";
}

std::filesystem::path RecentProjectsFilePath() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buffer) / L"TransdersalEngine" / L"recent_projects.txt";
    }
#endif
    return std::filesystem::temp_directory_path() / L"TransdersalEngine" / L"recent_projects.txt";
}

void SaveRecentProjects(const std::vector<RecentProjectEntry>& entries) {
    const auto path = RecentProjectsFilePath();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return;
    std::ofstream output(path, std::ios::trunc);
    output.imbue(std::locale::classic());
    if (!output) return;
    std::size_t count = 0;
    for (const auto& entry : entries) {
        if (count++ >= 12) break;
        output << entry.name << '\t' << entry.filePath.generic_string() << '\n';
    }
}
}

AssetId ProjectManager::ComputeAssetId(const std::filesystem::path& relativePath) {
    const std::string value = relativePath.generic_string();
    AssetId hash = 14695981039346656037ull;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash ? hash : 1;
}

bool ProjectManager::Create(const std::filesystem::path& location, Project& project, std::string* error) {
    return Create(location, ProjectTemplate::Basic3D, project, error);
}

namespace {
Gameplay::Scene BuildTemplateScene(ProjectTemplate templateType, const std::string& projectName) {
    Gameplay::Scene scene;
    scene.name = projectName.empty() ? std::string("Startup") : projectName;
    if (templateType == ProjectTemplate::Empty) {
        return scene;
    }
    scene = Gameplay::CreateStarterScene();
    scene.name = projectName.empty() ? std::string("Startup") : projectName;
    if (templateType == ProjectTemplate::RenderingTest) {
        // Add test geometry and lights so the template exercises the renderer.
        Gameplay::Entity& cube = scene.CreateEntity("Test Cube");
        cube.transform.location = {0.0f, 1.0f, 0.0f};
        cube.transform.scale = {1.0f, 1.0f, 1.0f};
        Gameplay::Component cm{};
        cm.type = Gameplay::ComponentType::StaticMesh;
        cm.primitive = Gameplay::PrimitiveType::Cube;
        cm.color = {0.6f, 0.7f, 0.9f};
        scene.AddComponent(cube.id, cm);

        Gameplay::Entity& sphere = scene.CreateEntity("Test Sphere");
        sphere.transform.location = {2.5f, 1.0f, 0.0f};
        sphere.transform.scale = {0.8f, 0.8f, 0.8f};
        Gameplay::Component cs{};
        cs.type = Gameplay::ComponentType::StaticMesh;
        cs.primitive = Gameplay::PrimitiveType::Sphere;
        cs.color = {0.9f, 0.7f, 0.5f};
        scene.AddComponent(sphere.id, cs);

        Gameplay::Entity& point = scene.CreateEntity("Point Light");
        point.transform.location = {-3.0f, 4.0f, 2.0f};
        Gameplay::Component cl{};
        cl.type = Gameplay::ComponentType::Light;
        cl.lightType = Gameplay::LightType::Point;
        cl.color = {0.7f, 0.8f, 1.0f};
        cl.intensity = 6.0f;
        cl.range = 12.0f;
        cl.castShadows = true;
        scene.AddComponent(point.id, cl);
    }
    return scene;
}
} // namespace

bool ProjectManager::Create(const std::filesystem::path& location, ProjectTemplate templateType,
    Project& project, std::string* error) {
    if (location.empty()) return Fail(error, "Choose a location for the new project.");
    std::filesystem::path root = location;
    std::filesystem::path filePath;
    if (location.extension() == ".tprojects") {
        filePath = location;
        root = location.parent_path();
        if (root.empty()) root = std::filesystem::current_path();
    } else {
        const std::string folderName = location.filename().string();
        if (folderName.empty()) return Fail(error, "The project folder needs a name.");
        filePath = location / (std::filesystem::u8path(folderName + ".tprojects"));
    }
    if (std::filesystem::exists(filePath)) return Fail(error, "A .tprojects project already exists at that location.");

    const bool rootExistedBefore = std::filesystem::exists(root);
    std::error_code filesystemError;
    std::filesystem::create_directories(root, filesystemError);
    if (filesystemError) return Fail(error, "Could not create project folder: " + filesystemError.message());

    auto cleanupRoot = [&]() {
        if (!rootExistedBefore) {
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
        }
    };

    Project created;
    created.settings.BindRegistry(&ProjectSettings::GetGlobalSettingsRegistry());
    ProjectSettings::RegisterAllSettings();
    created.name = root.filename().string();
    created.filePath = filePath;
    created.rootPath = root;
    created.assetRegistryPath = root / "Content.tassets";
    created.contentRoot = root / "Assets";
    created.startupScenePath = root / "Scenes" / "Startup.tscene";
    created.activeScenePath = created.startupScenePath;
    for (const auto& folder : {
            created.contentRoot / "Meshes",
            created.contentRoot / "Materials",
            created.contentRoot / "Textures",
            created.contentRoot / "Shaders",
            created.contentRoot / "Blueprints",
            created.rootPath / "Scenes",
            created.rootPath / "Builds"}) {
        std::filesystem::create_directories(folder, filesystemError);
        if (filesystemError) {
            cleanupRoot();
            return Fail(error, "Could not create project structure: " + filesystemError.message());
        }
    }

    created.assets.push_back({ComputeAssetId(std::filesystem::path("Scenes/Startup.tscene")), AssetType::Scene, "Scenes/Startup.tscene", false});
    created.scene = BuildTemplateScene(templateType, created.name);
    if (!Gameplay::SceneIO::Save(created.startupScenePath, created.scene, error)) {
        cleanupRoot();
        return false;
    }
    if (!SaveManifest(created, error)) {
        cleanupRoot();
        return false;
    }
    if (!WriteCatalog(created, error)) {
        cleanupRoot();
        return false;
    }

    RecordRecentProject(created);
    project = std::move(created);
    if (error) error->clear();
    return true;
}

bool ProjectManager::Open(const std::filesystem::path& filePath, Project& project, std::string* error) {
    if (filePath.extension() != ".tprojects") return Fail(error, "Select a Transdersal .tprojects file.");
    std::ifstream input(filePath);
    input.imbue(std::locale::classic());
    if (!input) return Fail(error, "Could not open project: " + filePath.string());
    std::string line;
    if (!std::getline(input, line)) return Fail(error, "Invalid .tprojects header or unsupported version.");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "TRANSDERSAL_PROJECTS 1") return Fail(error, "Invalid .tprojects header or unsupported version.");

    std::unordered_map<std::string, std::string> fields;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        fields[line.substr(0, equals)] = line.substr(equals + 1);
    }
    for (const char* required : {"name", "asset_catalog", "content_root", "startup_scene"}) {
        if (fields.find(required) == fields.end())
            return Fail(error, std::string("Missing project setting: ") + required);
    }

    Project opened;
    opened.name = fields["name"];
    opened.filePath = filePath;
    opened.rootPath = filePath.parent_path();
    const auto catalogRelative = std::filesystem::u8path(fields["asset_catalog"]);
    const auto contentRelative = std::filesystem::u8path(fields["content_root"]);
    const auto sceneRelative = std::filesystem::u8path(fields["startup_scene"]);
    if (!IsSafeRelative(catalogRelative) || !IsSafeRelative(contentRelative) || !IsSafeRelative(sceneRelative))
        return Fail(error, "Project paths must stay inside their project folder.");
    opened.assetRegistryPath = opened.rootPath / catalogRelative;
    opened.contentRoot = opened.rootPath / contentRelative;
    opened.startupScenePath = opened.rootPath / sceneRelative;
    opened.activeScenePath = opened.startupScenePath;
    if (auto it = fields.find("shadow_quality"); it != fields.end() && !it->second.empty()) {
        opened.shadowQuality = it->second;
        if (opened.shadowQuality == "Off") opened.graphics.shadowsEnabled = false;
        else if (opened.shadowQuality == "Medium") {
            opened.graphics.preset = "Medium";
            opened.graphics.shadowResolution = 1024;
            opened.graphics.cascadeCount = 2;
        }
    }
    if (auto it = fields.find("default_gravity"); it != fields.end()) {
        try {
            const float g = std::stof(it->second);
            if (std::isfinite(g)) opened.defaultGravity = g;
        } catch (...) {}
    }

    auto readBoolField = [&](const char* key, bool& dst) {
        if (auto it = fields.find(key); it != fields.end()) {
            dst = (it->second == "1" || it->second == "true");
        }
    };
    auto readIntField = [&](const char* key, int& dst, int lo, int hi) {
        if (auto it = fields.find(key); it != fields.end()) {
            try { dst = (std::clamp)(std::stoi(it->second), lo, hi); } catch (...) {}
        }
    };
    auto readFloatField = [&](const char* key, float& dst, float lo, float hi) {
        if (auto it = fields.find(key); it != fields.end()) {
            try {
                const float v = std::stof(it->second);
                if (std::isfinite(v)) dst = (std::clamp)(v, lo, hi);
            } catch (...) {}
        }
    };
    if (auto it = fields.find("graphics_preset"); it != fields.end() && !it->second.empty()) {
        opened.graphics.preset = it->second;
    }
    readBoolField("shadows_enabled", opened.graphics.shadowsEnabled);
    readIntField("shadow_resolution", opened.graphics.shadowResolution, 512, 4096);
    readIntField("cascade_count", opened.graphics.cascadeCount, 1, 4);
    readFloatField("shadow_distance", opened.graphics.shadowDistance, 15.0f, 350.0f);
    readBoolField("spot_shadows_enabled", opened.graphics.localShadowsEnabled);
    readBoolField("ao_enabled", opened.graphics.aoEnabled);
    readBoolField("ao_half_resolution", opened.graphics.aoHalfResolution);
    readIntField("ao_sample_count", opened.graphics.aoSampleCount, 4, 32);
    readFloatField("ao_radius", opened.graphics.aoRadius, 0.1f, 5.0f);
    readFloatField("ao_intensity", opened.graphics.aoIntensity, 0.0f, 3.0f);
    readBoolField("post_enabled", opened.graphics.postEnabled);
    readBoolField("bloom_enabled", opened.graphics.bloomEnabled);
    readFloatField("bloom_intensity", opened.graphics.bloomIntensity, 0.0f, 4.0f);
    readFloatField("bloom_threshold", opened.graphics.bloomThreshold, 0.1f, 16.0f);
    readBoolField("auto_exposure", opened.graphics.autoExposure);
    readFloatField("exposure", opened.graphics.exposure, 0.05f, 16.0f);
    readFloatField("contrast", opened.graphics.contrast, 0.5f, 2.0f);
    readFloatField("saturation", opened.graphics.saturation, 0.0f, 2.5f);
    readFloatField("vignette_intensity", opened.graphics.vignetteIntensity, 0.0f, 1.0f);
    readFloatField("sharpening", opened.graphics.sharpening, 0.0f, 1.0f);
    readFloatField("render_scale", opened.graphics.renderScale, 0.5f, 1.5f);
    readBoolField("vsync", opened.graphics.vsync);

    if (!std::filesystem::exists(opened.startupScenePath)) return Fail(error, "The startup scene is missing.");
    if (!Gameplay::SceneIO::Load(opened.startupScenePath, opened.scene, error)) return false;
    if (!ReadCatalog(opened, error)) return false;

    opened.settings.BindRegistry(&ProjectSettings::GetGlobalSettingsRegistry());
    ProjectSettings::RegisterAllSettings();

    // Deserialize settings from the manifest file.
    {
        std::ifstream input(filePath);
        input.imbue(std::locale::classic());
        if (input) {
            std::string line;
            bool inSettings = false;
            std::stringstream settingsStream;
            while (std::getline(input, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line == "[ProjectSettings]") {
                    inSettings = true;
                    continue;
                }
                if (inSettings) {
                    if (line.empty() || line[0] == '[') break;
                    settingsStream << line << "\n";
                }
            }
            if (!settingsStream.str().empty()) {
                opened.settings.Deserialize(settingsStream, error);
            }
        }
    }

    RecordRecentProject(opened);
    project = std::move(opened);
    if (error) error->clear();
    return true;
}

bool ProjectManager::SaveManifest(const Project& project, std::string* error) {
    if (project.filePath.empty() || project.rootPath.empty())
        return Fail(error, "Invalid project manifest path.");
    std::error_code ec;
    auto relCatalog = std::filesystem::relative(project.assetRegistryPath, project.rootPath, ec);
    if (ec || !IsSafeRelative(relCatalog)) relCatalog = "Content.tassets";
    ec.clear();
    auto relContent = std::filesystem::relative(project.contentRoot, project.rootPath, ec);
    if (ec || !IsSafeRelative(relContent)) relContent = "Assets";
    ec.clear();
    auto relStartup = std::filesystem::relative(project.startupScenePath, project.rootPath, ec);
    if (ec || !IsSafeRelative(relStartup)) relStartup = "Scenes/Startup.tscene";

    std::filesystem::path tempPath = project.filePath;
    tempPath += L".tmp";
    {
        std::ofstream manifest(tempPath, std::ios::trunc);
        manifest.imbue(std::locale::classic());
        if (!manifest) return Fail(error, "Could not create the .tprojects file.");
        manifest << "TRANSDERSAL_PROJECTS 1\n"
                 << "name=" << project.name << '\n'
                 << "asset_catalog=" << relCatalog.generic_string() << '\n'
                 << "content_root=" << relContent.generic_string() << '\n'
                 << "startup_scene=" << relStartup.generic_string() << '\n'
                 << "shadow_quality=" << (project.shadowQuality.empty() ? std::string("High") : project.shadowQuality) << '\n'
                 << "default_gravity=" << project.defaultGravity << '\n'
                 << "graphics_preset=" << (project.graphics.preset.empty() ? std::string("High") : project.graphics.preset) << '\n';
        project.settings.Serialize(manifest);
        manifest << "shadows_enabled=" << (project.graphics.shadowsEnabled ? 1 : 0) << '\n'
                 << "shadow_resolution=" << project.graphics.shadowResolution << '\n'
                 << "cascade_count=" << project.graphics.cascadeCount << '\n'
                 << "shadow_distance=" << project.graphics.shadowDistance << '\n'
                 << "spot_shadows_enabled=" << (project.graphics.localShadowsEnabled ? 1 : 0) << '\n'
                 << "ao_enabled=" << (project.graphics.aoEnabled ? 1 : 0) << '\n'
                 << "ao_half_resolution=" << (project.graphics.aoHalfResolution ? 1 : 0) << '\n'
                 << "ao_sample_count=" << project.graphics.aoSampleCount << '\n'
                 << "ao_radius=" << project.graphics.aoRadius << '\n'
                 << "ao_intensity=" << project.graphics.aoIntensity << '\n'
                 << "post_enabled=" << (project.graphics.postEnabled ? 1 : 0) << '\n'
                 << "bloom_enabled=" << (project.graphics.bloomEnabled ? 1 : 0) << '\n'
                 << "bloom_intensity=" << project.graphics.bloomIntensity << '\n'
                 << "bloom_threshold=" << project.graphics.bloomThreshold << '\n'
                 << "auto_exposure=" << (project.graphics.autoExposure ? 1 : 0) << '\n'
                 << "exposure=" << project.graphics.exposure << '\n'
                 << "contrast=" << project.graphics.contrast << '\n'
                 << "saturation=" << project.graphics.saturation << '\n'
                 << "vignette_intensity=" << project.graphics.vignetteIntensity << '\n'
                 << "sharpening=" << project.graphics.sharpening << '\n'
                 << "render_scale=" << project.graphics.renderScale << '\n'
                 << "vsync=" << (project.graphics.vsync ? 1 : 0) << '\n';
        manifest.flush();
        if (!manifest) {
            std::filesystem::remove(tempPath, ec);
            return Fail(error, "Could not write the .tprojects file.");
        }
    }
    ec.clear();
    std::filesystem::rename(tempPath, project.filePath, ec);
    if (ec) {
        std::filesystem::remove(project.filePath, ec);
        ec.clear();
        std::filesystem::rename(tempPath, project.filePath, ec);
        if (ec) {
            std::filesystem::remove(tempPath, ec);
            return Fail(error, "Could not finalize the .tprojects file.");
        }
    }
    if (error) error->clear();
    return true;
}

bool ProjectManager::SaveCatalog(const Project& project, std::string* error) {
    return WriteCatalog(project, error);
}

bool ProjectManager::RefreshCatalog(Project& project, std::size_t* missingCount, std::size_t* addedCount, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "No project loaded.");
    std::size_t missing = 0;
    std::size_t added = 0;
    std::unordered_set<std::string> knownPaths;
    for (auto& record : project.assets) {
        const std::string key = record.path.generic_string();
        knownPaths.insert(key);
        record.missing = !std::filesystem::exists(project.rootPath / record.path);
        if (record.missing) ++missing;
    }

    std::error_code ec;
    for (const auto& scanRoot : {project.contentRoot, project.rootPath / "Scenes"}) {
        if (!std::filesystem::exists(scanRoot, ec)) continue;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(scanRoot, ec)) {
            if (!entry.is_regular_file()) continue;
            const AssetType inferred = InferAssetTypeFromPath(entry.path());
            if (inferred == AssetType::Unknown) continue;
            const auto rel = std::filesystem::relative(entry.path(), project.rootPath, ec);
            if (ec || !IsSafeRelative(rel)) continue;
            const std::string key = rel.generic_string();
            if (knownPaths.insert(key).second) {
                project.assets.push_back({ComputeAssetId(rel), inferred, rel.generic_string(), false});
                ++added;
            }
        }
    }

    if (missingCount) *missingCount = missing;
    if (addedCount) *addedCount = added;
    if (added > 0 && !WriteCatalog(project, error)) return false;

    // Validate material texture dependencies and active scene asset references without mutating catalog.
    for (const auto& record : project.assets) {
        if (record.missing || record.type != AssetType::Material) continue;
        MaterialData mat;
        if (Assets::MaterialIO::Load(project.rootPath / record.path, mat, nullptr)) {
            for (const auto& texRel : {mat.albedoTexture, mat.normalTexture, mat.roughnessTexture}) {
                if (!texRel.empty() && !std::filesystem::exists(project.rootPath / std::filesystem::u8path(texRel))) {
                    Core::Log::Warning("Project", "Material '" + record.path.generic_string() + "' references missing texture '" + texRel + "'");
                }
            }
        }
    }
    for (const auto& entity : project.scene.entities) {
        if (const auto* mesh = entity.FindComponent(Gameplay::ComponentType::StaticMesh)) {
            if (!mesh->meshAsset.empty() && !std::filesystem::exists(project.rootPath / std::filesystem::u8path(mesh->meshAsset))) {
                Core::Log::Warning("Project", "Entity '" + entity.name + "' references missing mesh '" + mesh->meshAsset + "'");
            }
            if (!mesh->materialAsset.empty() && !std::filesystem::exists(project.rootPath / std::filesystem::u8path(mesh->materialAsset))) {
                Core::Log::Warning("Project", "Entity '" + entity.name + "' references missing material '" + mesh->materialAsset + "'");
            }
        }
    }

    if (error) error->clear();
    return true;
}

bool ProjectManager::ImportObj(const std::filesystem::path& projectFile, const std::filesystem::path& sourceObj,
    AssetRecord& imported, std::string* error) {
    if (LowerExt(sourceObj) != L".obj") return Fail(error, "Choose an OBJ mesh to import.");
    Project project;
    if (!Open(projectFile, project, error)) return false;
    return ImportAsset(project, sourceObj, imported, error);
}

bool ProjectManager::ImportAsset(Project& project, const std::filesystem::path& sourceFile, AssetRecord& imported, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project before importing assets.");
    if (!std::filesystem::exists(sourceFile)) return Fail(error, "Source asset does not exist: " + sourceFile.string());
    const std::wstring ext = LowerExt(sourceFile);
    std::error_code ec;

    if (IsInterchangeMeshFormat(ext)) {
        MeshData mesh;
        if (!Assets::MeshIO::ReadModel(sourceFile, mesh, error)) return false;
        std::filesystem::create_directories(project.contentRoot / "Meshes", ec);
        const auto outputPath = UniqueDestinationPath(project.contentRoot / "Meshes", sourceFile.stem().wstring(), L".tmesh");
        if (outputPath.empty()) return Fail(error, "Too many assets with the same mesh name in this project.");
        if (!Assets::MeshIO::WriteTMesh(outputPath, mesh, error)) return false;
        const auto rel = std::filesystem::relative(outputPath, project.rootPath);
        AssetRecord record{ComputeAssetId(rel), AssetType::Mesh, rel.generic_string(), false};
        project.assets.push_back(record);
        if (!WriteCatalog(project, error)) {
            project.assets.pop_back();
            std::filesystem::remove(outputPath, ec);
            return false;
        }
        imported = std::move(record);
        if (error) error->clear();
        return true;
    }

    if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" || ext == L".tga" ||
        ext == L".tif" || ext == L".tiff" || ext == L".dds" || ext == L".hdr") {
        TextureImage testDecode;
        if (!Assets::TextureIO::LoadImageFile(sourceFile, testDecode, error)) return false;
        std::filesystem::create_directories(project.contentRoot / "Textures", ec);
        const auto outputPath = UniqueDestinationPath(project.contentRoot / "Textures", sourceFile.stem().wstring(), ext);
        if (outputPath.empty()) return Fail(error, "Too many textures with the same name.");
        std::filesystem::copy_file(sourceFile, outputPath, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) return Fail(error, "Could not copy texture into project: " + ec.message());
        const auto rel = std::filesystem::relative(outputPath, project.rootPath);
        AssetRecord record{ComputeAssetId(rel), AssetType::Texture, rel.generic_string(), false};
        project.assets.push_back(record);
        if (!WriteCatalog(project, error)) {
            project.assets.pop_back();
            std::filesystem::remove(outputPath, ec);
            return false;
        }
        imported = std::move(record);
        if (error) error->clear();
        return true;
    }

    if (ext == L".hlsl") {
        std::filesystem::create_directories(project.contentRoot / "Shaders", ec);
        const auto outputPath = UniqueDestinationPath(project.contentRoot / "Shaders", sourceFile.stem().wstring(), L".hlsl");
        if (outputPath.empty()) return Fail(error, "Too many shaders with the same name.");
        std::filesystem::copy_file(sourceFile, outputPath, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) return Fail(error, "Could not copy shader into project: " + ec.message());
        const auto rel = std::filesystem::relative(outputPath, project.rootPath);
        AssetRecord record{ComputeAssetId(rel), AssetType::Shader, rel.generic_string(), false};
        project.assets.push_back(record);
        if (!WriteCatalog(project, error)) {
            project.assets.pop_back();
            std::filesystem::remove(outputPath, ec);
            return false;
        }
        imported = std::move(record);
        if (error) error->clear();
        return true;
    }

    return Fail(error, "Unsupported import format. Supported: .obj, .png, .jpg, .bmp, .tga, .hlsl");
}

bool ProjectManager::CreateMaterialAsset(Project& project, const std::string& name, const MaterialData& material,
    AssetRecord& created, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project first.");
    std::error_code ec;
    std::filesystem::create_directories(project.contentRoot / "Materials", ec);
    const std::filesystem::path stem = std::filesystem::u8path(name.empty() ? std::string("NewMaterial") : name);
    const auto outputPath = UniqueDestinationPath(project.contentRoot / "Materials", stem.wstring(), L".tmat");
    if (outputPath.empty()) return Fail(error, "Could not allocate material filename.");
    MaterialData mat = material;
    mat.name = outputPath.stem().string();
    if (!Assets::MaterialIO::Save(outputPath, mat, error)) return false;
    const auto rel = std::filesystem::relative(outputPath, project.rootPath);
    AssetRecord record{ComputeAssetId(rel), AssetType::Material, rel.generic_string(), false};
    project.assets.push_back(record);
    if (!WriteCatalog(project, error)) {
        project.assets.pop_back();
        std::filesystem::remove(outputPath, ec);
        return false;
    }
    created = std::move(record);
    if (error) error->clear();
    return true;
}

bool ProjectManager::CreateProceduralMeshAsset(Project& project, const std::string& name, const MeshData& mesh,
    AssetRecord& created, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project first.");
    std::error_code ec;
    std::filesystem::create_directories(project.contentRoot / "Meshes", ec);
    const std::filesystem::path stem = std::filesystem::u8path(name.empty() ? std::string("ProceduralMesh") : name);
    const auto outputPath = UniqueDestinationPath(project.contentRoot / "Meshes", stem.wstring(), L".tmesh");
    if (outputPath.empty()) return Fail(error, "Could not allocate mesh filename.");
    if (!Assets::MeshIO::WriteTMesh(outputPath, mesh, error)) return false;
    const auto rel = std::filesystem::relative(outputPath, project.rootPath);
    AssetRecord record{ComputeAssetId(rel), AssetType::Mesh, rel.generic_string(), false};
    project.assets.push_back(record);
    if (!WriteCatalog(project, error)) {
        project.assets.pop_back();
        std::filesystem::remove(outputPath, ec);
        return false;
    }
    created = std::move(record);
    if (error) error->clear();
    return true;
}

bool ProjectManager::CreateSceneAsset(Project& project, const std::string& name, Gameplay::Scene& newScene,
    AssetRecord& created, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project first.");
    std::error_code ec;
    std::filesystem::create_directories(project.rootPath / "Scenes", ec);
    const std::filesystem::path stem = std::filesystem::u8path(name.empty() ? std::string("NewScene") : name);
    const auto outputPath = UniqueDestinationPath(project.rootPath / "Scenes", stem.wstring(), L".tscene");
    if (outputPath.empty()) return Fail(error, "Could not allocate scene filename.");
    newScene = Gameplay::CreateStarterScene();
    newScene.name = outputPath.stem().string();
    if (!Gameplay::SceneIO::Save(outputPath, newScene, error)) return false;
    const auto rel = std::filesystem::relative(outputPath, project.rootPath);
    AssetRecord record{ComputeAssetId(rel), AssetType::Scene, rel.generic_string(), false};
    project.assets.push_back(record);
    if (!WriteCatalog(project, error)) {
        project.assets.pop_back();
        std::filesystem::remove(outputPath, ec);
        return false;
    }
    created = std::move(record);
    if (error) error->clear();
    return true;
}

bool ProjectManager::SwitchScene(Project& project, const std::filesystem::path& scenePath, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project first.");
    std::filesystem::path resolved = scenePath.is_absolute() ? scenePath : (project.rootPath / scenePath);
    if (!std::filesystem::exists(resolved)) return Fail(error, "Scene file does not exist: " + resolved.string());
    Gameplay::Scene loaded;
    if (!Gameplay::SceneIO::Load(resolved, loaded, error)) return false;
    project.scene = std::move(loaded);
    project.activeScenePath = resolved;
    if (error) error->clear();
    return true;
}

bool ProjectManager::SaveActiveScene(const Project& project, std::string* error) {
    const auto& target = project.activeScenePath.empty() ? project.startupScenePath : project.activeScenePath;
    if (target.empty()) return Fail(error, "No active scene path.");
    return Gameplay::SceneIO::Save(target, project.scene, error);
}

bool ProjectManager::SaveSceneAs(Project& project, const std::filesystem::path& targetPath, AssetRecord* created, std::string* error) {
    if (project.rootPath.empty()) return Fail(error, "Open a project first.");
    std::filesystem::path dest = targetPath.is_absolute() ? targetPath : (project.rootPath / targetPath);
    if (dest.extension() != ".tscene") dest += L".tscene";
    if (!Gameplay::SceneIO::Save(dest, project.scene, error)) return false;
    project.activeScenePath = dest;

    std::error_code ec;
    const auto rel = std::filesystem::relative(dest, project.rootPath, ec);
    if (!ec && IsSafeRelative(rel)) {
        const AssetId id = ComputeAssetId(rel);
        auto it = std::find_if(project.assets.begin(), project.assets.end(), [&](const AssetRecord& r) { return r.id == id; });
        if (it == project.assets.end()) {
            AssetRecord record{id, AssetType::Scene, rel.generic_string(), false};
            project.assets.push_back(record);
            WriteCatalog(project, nullptr);
            if (created) *created = record;
        } else {
            it->missing = false;
            if (created) *created = *it;
        }
    }
    if (error) error->clear();
    return true;
}

bool ProjectManager::RemoveAsset(Project& project, AssetId id, bool deleteFileFromDisk, std::string* error) {
    auto it = std::find_if(project.assets.begin(), project.assets.end(), [&](const AssetRecord& r) { return r.id == id; });
    if (it == project.assets.end()) return Fail(error, "Asset not found in catalog.");
    const auto diskPath = project.rootPath / it->path;
    if (diskPath == project.activeScenePath || diskPath == project.startupScenePath)
        return Fail(error, "Cannot remove the currently active or startup scene.");
    const auto backup = *it;
    project.assets.erase(it);
    if (!WriteCatalog(project, error)) {
        project.assets.push_back(backup);
        return false;
    }
    if (deleteFileFromDisk && std::filesystem::exists(diskPath)) {
        std::error_code ec;
        std::filesystem::remove(diskPath, ec);
    }
    if (error) error->clear();
    return true;
}

std::vector<RecentProjectEntry> ProjectManager::LoadRecentProjects() {
    std::vector<RecentProjectEntry> result;
    std::ifstream input(RecentProjectsFilePath());
    input.imbue(std::locale::classic());
    if (!input) return result;
    std::string line;
    std::unordered_set<std::string> seen;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        RecentProjectEntry entry;
        entry.name = line.substr(0, tab);
        entry.filePath = std::filesystem::u8path(line.substr(tab + 1));
        const std::string key = entry.filePath.generic_string();
        if (key.empty() || !seen.insert(key).second) continue;
        entry.exists = std::filesystem::exists(entry.filePath);
        result.push_back(std::move(entry));
    }
    return result;
}

void ProjectManager::RecordRecentProject(const Project& project) {
    if (project.filePath.empty()) return;
    auto entries = LoadRecentProjects();
    const std::string targetKey = project.filePath.generic_string();
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const RecentProjectEntry& e) {
        return e.filePath.generic_string() == targetKey;
    }), entries.end());
    entries.insert(entries.begin(), RecentProjectEntry{project.name, project.filePath, true});
    SaveRecentProjects(entries);
}

void ProjectManager::RemoveRecentProject(const std::filesystem::path& filePath) {
    auto entries = LoadRecentProjects();
    const std::string targetKey = filePath.generic_string();
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const RecentProjectEntry& e) {
        return e.filePath.generic_string() == targetKey;
    }), entries.end());
    SaveRecentProjects(entries);
}

HubPreferences ProjectManager::LoadHubPreferences() {
    HubPreferences preferences;
    std::ifstream input(HubPreferencesFilePath());
    input.imbue(std::locale::classic());
    if (!input) return preferences;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        if (key == "default_folder" && !value.empty()) {
            preferences.defaultProjectFolder = std::filesystem::u8path(value);
        } else if (key == "view_mode") {
            preferences.viewMode = std::clamp(value.empty() ? 0 : std::atoi(value.c_str()), 0, 1);
        } else if (key == "sort_mode") {
            preferences.sortMode = std::clamp(value.empty() ? 0 : std::atoi(value.c_str()), 0, 2);
        }
    }
    return preferences;
}

void ProjectManager::SaveHubPreferences(const HubPreferences& preferences) {
    const auto path = HubPreferencesFilePath();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return;
    std::ofstream output(path, std::ios::trunc);
    output.imbue(std::locale::classic());
    if (!output) return;
    output << "default_folder=" << preferences.defaultProjectFolder.generic_string() << '\n';
    output << "view_mode=" << preferences.viewMode << '\n';
    output << "sort_mode=" << preferences.sortMode << '\n';
}
}
