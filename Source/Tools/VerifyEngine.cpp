#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "Core/CoreApi.h"
#include "Core/Log.h"
#include "Core/Math.h"
#include "Assets/MaterialIO.h"
#include "Assets/MaterialGraph.h"
#include "Assets/MaterialGraphHlsl.h"
#include "Assets/MeshBuilder.h"
#include "Assets/MeshIO.h"
#include "Assets/TextureIO.h"
#include "Gameplay/RuntimeSimulation.h"
#include "Gameplay/Scene.h"
#include "Graphics/Viewport.h"
#include "Graphics/RenderResources.h"
#include "Project/Project.h"
#include "Editor/UndoSystem.h"
#include "Editor/WindowManager.h"
#include "Scripting/TSL/Lexer.h"
#include "Scripting/TSL/Parser.h"
#include "Scripting/TSL/SemanticAnalyzer.h"
#include "Scripting/TSL/CodeGenerator.h"
#include "Scripting/Core/ScriptingManager.h"

using namespace Transdersal;
using namespace Transdersal::Assets;
using namespace Transdersal::Scripting::TSL;
using namespace Transdersal::Scripting;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")\n"; \
        return 1; \
    } \
} while (0)

namespace {
bool Near(float a, float b, float eps = 0.02f) {
    return std::abs(a - b) <= eps;
}

bool WriteMinimalBmp(const std::filesystem::path& path, int w, int h) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    const int rowStride = ((w * 3 + 3) / 4) * 4;
    const int imgSize = rowStride * h;
    const int fileSize = 54 + imgSize;
    unsigned char hdr[54]{};
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = static_cast<unsigned char>(fileSize);
    hdr[3] = static_cast<unsigned char>(fileSize >> 8);
    hdr[4] = static_cast<unsigned char>(fileSize >> 16);
    hdr[5] = static_cast<unsigned char>(fileSize >> 24);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = static_cast<unsigned char>(w);
    hdr[19] = static_cast<unsigned char>(w >> 8);
    hdr[22] = static_cast<unsigned char>(h);
    hdr[23] = static_cast<unsigned char>(h >> 8);
    hdr[26] = 1;
    hdr[28] = 24;
    out.write(reinterpret_cast<const char*>(hdr), 54);
    std::vector<unsigned char> data(static_cast<std::size_t>(imgSize), 180);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

bool WriteMinimalTga(const std::filesystem::path& path, int w, int h, bool rle, bool hasAlpha) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    unsigned char hdr[18]{};
    hdr[2] = rle ? 10 : 2;
    hdr[12] = static_cast<unsigned char>(w & 0xFF);
    hdr[13] = static_cast<unsigned char>((w >> 8) & 0xFF);
    hdr[14] = static_cast<unsigned char>(h & 0xFF);
    hdr[15] = static_cast<unsigned char>((h >> 8) & 0xFF);
    hdr[16] = hasAlpha ? 32 : 24;
    hdr[17] = 0x20; // top-left
    out.write(reinterpret_cast<const char*>(hdr), 18);
    const int bpp = hasAlpha ? 4 : 3;
    if (!rle) {
        std::vector<unsigned char> px(static_cast<std::size_t>(w * h * bpp), 200);
        out.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
    } else {
        // One repeat packet per scanline: TGA runs must not cross row bounds.
        const unsigned char packet = static_cast<unsigned char>(0x80u | ((std::min)(w, 128) - 1));
        for (int y = 0; y < h; ++y) {
            out.write(reinterpret_cast<const char*>(&packet), 1);
            const unsigned char bgra[4] = {40, 180, 220, 255};
            out.write(reinterpret_cast<const char*>(bgra), bpp);
        }
    }
    return static_cast<bool>(out);
}
}

int main() {
    // Flush every line so a crash still shows how far the suite got.
    std::cout << std::unitbuf;
    std::cout << "=== Transdersal Engine Verification Suite ===\n";

    // Vertex ABI lock check for VCT prototype compatibility
    static_assert(offsetof(Vertex, position) == 0, "Vertex::position must stay at offset 0");
    static_assert(offsetof(Vertex, normal) == 12, "Vertex::normal must stay at offset 12");
    static_assert(offsetof(Vertex, color) == 24, "Vertex::color must stay at offset 24");
    static_assert(offsetof(Vertex, uv) == 40, "Vertex::uv must stay at offset 40");

    // ------------------------------------------------------------------------
    // 1. Core: Version, Math (TRS, Inverse, DecomposeTRS, Rays), Concurrent Log
    // ------------------------------------------------------------------------
    const char* ver = TransdersalCoreVersion();
    CHECK(ver && std::string(ver) == "0.1.0-dev", "Core version mismatch");

    Core::Log::Clear();
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([t]() {
                for (int i = 0; i < 20; ++i) {
                    Core::Log::Info("VerifyThread", "Msg " + std::to_string(t * 100 + i));
                }
            });
        }
        for (auto& th : threads) th.join();
    }
    CHECK(Core::Log::Entries().size() == 80, "Concurrent logging lost entries");

    const Math::Mat4 trs = Math::Mat4::TRS({2.0f, 3.0f, 4.0f}, {15.0f, 90.0f, -20.0f}, {1.5f, 2.0f, 0.75f});
    Math::Mat4 invTrs{};
    CHECK(Math::Mat4::Inverse(trs, invTrs), "Mat4::Inverse failed on valid TRS");
    const Vec3 roundTrip = invTrs.TransformPoint(trs.TransformPoint({1.0f, -2.0f, 3.0f}));
    CHECK(Near(roundTrip.x, 1.0f) && Near(roundTrip.y, -2.0f) && Near(roundTrip.z, 3.0f), "Mat4 Inverse roundtrip failed");

    Vec3 dLoc{}, dRot{}, dScale{};
    Math::Mat4::DecomposeTRS(trs, dLoc, dRot, dScale);
    CHECK(Near(dLoc.x, 2.0f) && Near(dLoc.y, 3.0f) && Near(dLoc.z, 4.0f), "DecomposeTRS location mismatch");
    CHECK(Near(dScale.x, 1.5f) && Near(dScale.y, 2.0f) && Near(dScale.z, 0.75f), "DecomposeTRS scale mismatch");
    const Math::Mat4 recomposed = Math::Mat4::TRS(dLoc, dRot, dScale);
    const Vec3 pA = trs.TransformPoint({1, 2, 3});
    const Vec3 pB = recomposed.TransformPoint({1, 2, 3});
    CHECK(Near(pA.x, pB.x) && Near(pA.y, pB.y) && Near(pA.z, pB.z), "DecomposeTRS recomposition mismatch");

    Math::Mat4 singular{};
    singular.m[0][0] = 0.0f;
    Math::Mat4 dummy{};
    CHECK(!Math::Mat4::Inverse(singular, dummy), "Singular matrix should fail Inverse");

    float hitDist = 0.0f;
    CHECK(Math::IntersectRayBounds({0, 5, 0}, {0, -1, 0}, Bounds3{{-1, -1, -1}, {1, 1, 1}}, hitDist) && Near(hitDist, 4.0f), "Ray-Bounds");
    CHECK(Math::IntersectRaySphere({0, 0, -5}, {0, 0, 1}, {0, 0, 0}, 1.0f, hitDist) && Near(hitDist, 4.0f), "Ray-Sphere");
    CHECK(Math::IntersectRayTriangle({0.2f, 0.2f, -3.0f}, {0, 0, 1}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, hitDist) && Near(hitDist, 3.0f), "Ray-Triangle");
    std::cout << "[OK] Core math, inverse/decompose, rays, and thread-safe logging passed.\n";

    // ------------------------------------------------------------------------
    // 2. Assets: MeshBuilder, MeshIO (OBJ / TMesh v2 / Corrupt), MaterialIO, TextureIO (BMP/TGA)
    // ------------------------------------------------------------------------
    const auto tempRoot = std::filesystem::temp_directory_path() / L"TransdersalVerifySuite";
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot, ec);

    constexpr float col[4] = {0.5f, 0.6f, 0.7f, 1.0f};
    const MeshData pipe2 = MeshBuilder::Pipe({{0, 0, 0}, {2, 0, 0}}, 0.5f, 0.1f, 12, col, true);
    const MeshData pipe4 = MeshBuilder::Pipe({{0, 0, 0}, {1, 0.5f, 0}, {2, 0.5f, 1}, {3, 0, 1}}, 0.4f, 0.1f, 16, col, true);
    const MeshData rock = MeshBuilder::Rock(0, 0, 0, 1.0f, 16, 10, 0.25f, 42, col);
    const MeshData cracked = MeshBuilder::CrackedWall(2.0f, 2.0f, 12, 3, 0.2f, col, col, 7);
    const MeshData relief = MeshBuilder::ReliefWall(2.0f, 2.0f, 12, 12, 0.2f, col, 7);
    CHECK(pipe2.HasValidIndices() && pipe4.HasValidIndices() && rock.HasValidIndices() &&
          cracked.HasValidIndices() && relief.HasValidIndices(), "Procedural meshes invalid");
    const Bounds3 rockBounds = rock.ComputeBounds();
    CHECK(rockBounds.maximum.x > rockBounds.minimum.x, "ComputeBounds failed");

    std::string err;
    const auto objPath = tempRoot / L"pipe.obj";
    const auto tmeshPath = tempRoot / L"pipe.tmesh";
    CHECK(Assets::MeshIO::WriteObj(objPath, pipe4, &err), "WriteObj failed: " + err);
    MeshData objLoaded;
    CHECK(Assets::MeshIO::ReadObj(objPath, objLoaded, &err) && objLoaded.HasValidIndices(), "ReadObj failed: " + err);
    CHECK(Assets::MeshIO::WriteTMesh(tmeshPath, objLoaded, &err), "WriteTMesh v2 failed: " + err);
    MeshData tmeshLoaded;
    CHECK(Assets::MeshIO::ReadTMesh(tmeshPath, tmeshLoaded, &err), "ReadTMesh v2 failed: " + err);
    CHECK(tmeshLoaded.vertices.size() == objLoaded.vertices.size(), "TMesh vertex count mismatch");

    // Corrupt checksum rejection
    {
        std::fstream corrupt(tmeshPath, std::ios::in | std::ios::out | std::ios::binary);
        corrupt.seekp(-1, std::ios::end);
        char b = 0;
        corrupt.read(&b, 1);
        corrupt.seekp(-1, std::ios::end);
        b ^= 0x55;
        corrupt.write(&b, 1);
    }
    MeshData shouldFailMesh;
    CHECK(!Assets::MeshIO::ReadTMesh(tmeshPath, shouldFailMesh, &err), "Corrupted TMesh checksum should fail");
    CHECK(Assets::MeshIO::WriteTMesh(tmeshPath, objLoaded, &err), "Rewrite valid TMesh failed");

    // MaterialIO & newline sanitization
    MaterialData mat;
    mat.name = "Test\nSteel";
    mat.baseColor = {0.7f, 0.72f, 0.75f, 1.0f};
    mat.metallic = 0.85f;
    mat.roughness = 0.25f;
    mat.emissiveColor = {0.1f, 0.2f, 0.3f};
    mat.emissiveIntensity = 1.5f;
    mat.opacity = 0.65f;
    mat.twoSided = true;
    const auto matPath = tempRoot / L"steel.tmat";
    CHECK(Assets::MaterialIO::Save(matPath, mat, &err), "MaterialIO::Save failed");
    MaterialData matLoaded;
    CHECK(Assets::MaterialIO::Load(matPath, matLoaded, &err), "MaterialIO::Load failed");
    CHECK(matLoaded.name == "TestSteel" && Near(matLoaded.metallic, 0.85f) && Near(matLoaded.opacity, 0.65f) && matLoaded.twoSided,
        "MaterialIO roundtrip mismatch");

    // TextureIO: BMP + uncompressed TGA + RLE TGA + invalid file rejection
    const auto bmpPath = tempRoot / L"albedo.bmp";
    const auto tgaRawPath = tempRoot / L"norm.tga";
    const auto tgaRlePath = tempRoot / L"rough.tga";
    CHECK(WriteMinimalBmp(bmpPath, 16, 16), "WriteMinimalBmp failed");
    CHECK(WriteMinimalTga(tgaRawPath, 16, 16, false, false), "WriteMinimalTga raw failed");
    CHECK(WriteMinimalTga(tgaRlePath, 16, 16, true, true), "WriteMinimalTga RLE failed");

    TextureImage imgBmp, imgTgaRaw, imgTgaRle, imgBad;
    const bool bmpOk = Assets::TextureIO::LoadImageFile(bmpPath, imgBmp, &err);
    if (!bmpOk || imgBmp.width != 16 || imgBmp.rgba.size() != 16 * 16 * 4)
        std::cerr << "    bmp detail: ok=" << bmpOk << " width=" << imgBmp.width
            << " bytes=" << imgBmp.rgba.size() << " err=" << err << "\n";
    CHECK(bmpOk && imgBmp.width == 16 && imgBmp.rgba.size() == 16 * 16 * 4, "Load BMP failed");
    CHECK(Assets::TextureIO::LoadImageFile(tgaRawPath, imgTgaRaw, &err) && imgTgaRaw.width == 16, "Load raw TGA failed");
    const bool rleOk = Assets::TextureIO::LoadImageFile(tgaRlePath, imgTgaRle, &err);
    if (!rleOk || imgTgaRle.width != 16 || imgTgaRle.rgba.empty() || imgTgaRle.rgba[0] != 220)
        std::cerr << "    rle tga detail: ok=" << rleOk << " width=" << imgTgaRle.width
            << " bytes=" << imgTgaRle.rgba.size()
            << " px0=" << (imgTgaRle.rgba.empty() ? -1 : static_cast<int>(imgTgaRle.rgba[0]))
            << " err=" << err << "\n";
    CHECK(rleOk && imgTgaRle.width == 16 && imgTgaRle.rgba[0] == 220, "Load RLE TGA failed");
    CHECK(!Assets::TextureIO::LoadImageFile(tempRoot / L"missing.png", imgBad, &err), "Missing texture should fail");
    std::cout << "[OK] Assets pipeline (OBJ, TMesh v2, MaterialIO, BMP/TGA TextureIO, corruption checks) passed.\n";

    // ------------------------------------------------------------------------
    // 3. Existing Project Compatibility (ViewportSmoke v2)
    // ------------------------------------------------------------------------
    const auto smokeProjPath = std::filesystem::path(L"Build/ViewportSmoke/ViewportSmoke.tprojects");
    if (std::filesystem::exists(smokeProjPath)) {
        Project smokeProj;
        CHECK(ProjectManager::Open(smokeProjPath, smokeProj, &err), "Open existing ViewportSmoke failed: " + err);
        CHECK(smokeProj.scene.entities.size() >= 3, "ViewportSmoke scene entities missing");
        std::cout << "[OK] Existing ViewportSmoke.tprojects (scene v2) loaded cleanly.\n";
    }

    // ------------------------------------------------------------------------
    // 4. Obligatory 10-Step Persistence Cycle & Project/Scene Operations
    // ------------------------------------------------------------------------
    Project proj;
    const auto projDir = tempRoot / L"TestGame";
    CHECK(ProjectManager::Create(projDir, proj, &err), "ProjectManager::Create failed: " + err);

    AssetRecord importedMesh{}, importedTex{};
    CHECK(ProjectManager::ImportAsset(proj, objPath, importedMesh, &err), "ImportAsset OBJ failed: " + err);
    CHECK(ProjectManager::ImportAsset(proj, tgaRlePath, importedTex, &err), "ImportAsset TGA failed: " + err);
    mat.albedoTexture = importedTex.path.generic_string();
    AssetRecord createdMat{};
    CHECK(ProjectManager::CreateMaterialAsset(proj, "TestSteel", mat, createdMat, &err), "CreateMaterialAsset failed: " + err);

    // Create 3-level hierarchy and attach all 6 component types
    auto& rootEnt = proj.scene.CreateEntity("HierarchyRoot");
    const EntityId rootId = rootEnt.id;
    rootEnt.transform.location = {1.0f, 3.0f, 0.0f};
    rootEnt.transform.rotation = {0.0f, 45.0f, 0.0f};
    Gameplay::Component mComp;
    mComp.type = Gameplay::ComponentType::StaticMesh;
    mComp.meshAsset = importedMesh.path.generic_string();
    mComp.materialAsset = createdMat.path.generic_string();
    CHECK(proj.scene.AddComponent(rootId, mComp), "Add StaticMesh");
    Gameplay::Component bComp;
    bComp.type = Gameplay::ComponentType::BoxCollider;
    bComp.size = {1.2f, 1.2f, 1.2f};
    CHECK(proj.scene.AddComponent(rootId, bComp), "Add BoxCollider");
    Gameplay::Component rbComp;
    rbComp.type = Gameplay::ComponentType::RigidBody;
    rbComp.mass = 2.5f;
    rbComp.useGravity = true;
    CHECK(proj.scene.AddComponent(rootId, rbComp), "Add RigidBody");

    auto& childEnt = proj.scene.CreateEntity("ChildLight", rootId);
    const EntityId childId = childEnt.id;
    childEnt.transform.location = {0.0f, 2.0f, 0.0f};
    Gameplay::Component lComp;
    lComp.type = Gameplay::ComponentType::Light;
    lComp.lightType = Gameplay::LightType::Spot;
    lComp.spotInnerAngle = 15.0f;
    lComp.spotOuterAngle = 40.0f;
    CHECK(proj.scene.AddComponent(childId, lComp), "Add Spot Light");

    auto& grandChildEnt = proj.scene.CreateEntity("GrandChildCam", childId);
    const EntityId grandChildId = grandChildEnt.id;
    grandChildEnt.transform.location = {0.0f, 0.0f, -4.0f};
    Gameplay::Component cComp;
    cComp.type = Gameplay::ComponentType::Camera;
    cComp.fieldOfView = 72.0f;
    cComp.isPrimary = true;
    CHECK(proj.scene.AddComponent(grandChildId, cComp), "Add Camera");

    // Inherited visibility + Reparent preserving world transform
    proj.scene.Find(rootId)->visible = false;
    CHECK(!proj.scene.IsEffectivelyVisible(grandChildId), "Inherited visibility failed");
    proj.scene.Find(rootId)->visible = true;
    CHECK(proj.scene.IsEffectivelyVisible(grandChildId), "Visibility restore failed");

    const Vec3 beforeWorld = proj.scene.ComputeWorldLocation(grandChildId);
    CHECK(proj.scene.ReparentEntity(grandChildId, 0, true), "ReparentEntity(preserveWorld=true) failed");
    const Vec3 afterWorld = proj.scene.ComputeWorldLocation(grandChildId);
    CHECK(Near(beforeWorld.x, afterWorld.x) && Near(beforeWorld.y, afterWorld.y) && Near(beforeWorld.z, afterWorld.z),
        "ReparentEntity did not preserve world location");
    CHECK(proj.scene.ReparentEntity(grandChildId, childId, true), "Reparent back failed");
    CHECK(!proj.scene.ReparentEntity(rootId, grandChildId, true), "Cycle reparenting should be rejected");

    // Subtree duplication & deletion check
    const std::size_t countBeforeDup = proj.scene.entities.size();
    const EntityId dupRootId = proj.scene.DuplicateEntity(rootId);
    CHECK(dupRootId != 0 && proj.scene.entities.size() == countBeforeDup + 3, "DuplicateEntity subtree count mismatch");
    CHECK(proj.scene.DestroyEntity(dupRootId) && proj.scene.entities.size() == countBeforeDup, "DestroyEntity subtree removal failed");

    // Malformed .tscene rejection
    {
        const auto badScenePath = tempRoot / L"corrupt.tscene";
        std::ofstream badOut(badScenePath);
        badOut << "INVALID_MAGIC 999\ngarbage\n";
        badOut.close();
        Gameplay::Scene badScene;
        std::string badErr;
        CHECK(!Gameplay::SceneIO::Load(badScenePath, badScene, &badErr), "Malformed .tscene should fail safely");
    }

    // Kinematic base + stacked dynamic box for Box-Box collision check
    auto& kinBox = proj.scene.CreateEntity("KinematicBase");
    const EntityId kinBoxId = kinBox.id;
    kinBox.transform.location = {-4.0f, 0.5f, 0.0f};
    Gameplay::Component kCol;
    kCol.type = Gameplay::ComponentType::BoxCollider;
    Gameplay::Component kRb;
    kRb.type = Gameplay::ComponentType::RigidBody;
    kRb.isKinematic = true;
    CHECK(proj.scene.AddComponent(kinBoxId, kCol) && proj.scene.AddComponent(kinBoxId, kRb), "Add KinematicBase");

    auto& topBox = proj.scene.CreateEntity("StackedBox");
    const EntityId topBoxId = topBox.id;
    topBox.transform.location = {-4.0f, 2.2f, 0.0f};
    Gameplay::Component tbCol;
    tbCol.type = Gameplay::ComponentType::BoxCollider;
    Gameplay::Component tbRb;
    tbRb.type = Gameplay::ComponentType::RigidBody;
    tbRb.restitution = 0.0f;
    CHECK(proj.scene.AddComponent(topBoxId, tbCol) && proj.scene.AddComponent(topBoxId, tbRb), "Add StackedBox");

    // Sphere entity for physics tests
    auto& sphereEnt = proj.scene.CreateEntity("BouncingSphere");
    const EntityId sphereId = sphereEnt.id;
    sphereEnt.transform.location = {3.0f, 2.5f, 0.0f};
    Gameplay::Component sCol;
    sCol.type = Gameplay::ComponentType::SphereCollider;
    CHECK(proj.scene.AddComponent(sphereId, sCol), "Add SphereCollider");
    Gameplay::Component sRb;
    sRb.type = Gameplay::ComponentType::RigidBody;
    sRb.restitution = 0.4f;
    CHECK(proj.scene.AddComponent(sphereId, sRb), "Add Sphere RigidBody");

    // Trigger zone
    auto& trigEnt = proj.scene.CreateEntity("TriggerZone");
    const EntityId trigId = trigEnt.id;
    trigEnt.transform.location = {3.0f, 0.5f, 0.0f};
    Gameplay::Component tCol;
    tCol.type = Gameplay::ComponentType::BoxCollider;
    tCol.size = {2.0f, 2.0f, 2.0f};
    tCol.isTrigger = true;
    CHECK(proj.scene.AddComponent(trigId, tCol), "Add Trigger collider");

    // Save Startup scene, project graphics settings, create second scene, save, reopen, verify all fields
    proj.graphics.preset = "Medium";
    proj.graphics.cascadeCount = 2;
    proj.graphics.aoSampleCount = 12;
    proj.graphics.bloomIntensity = 0.35f;
    CHECK(ProjectManager::SaveManifest(proj, &err), "SaveManifest graphics config failed");
    CHECK(ProjectManager::SaveActiveScene(proj, &err), "SaveActiveScene v4 failed");
    Gameplay::Scene secondScene;
    AssetRecord secondRec{};
    CHECK(ProjectManager::CreateSceneAsset(proj, "LevelTwo", secondScene, secondRec, &err), "CreateSceneAsset failed");

    Project reopened;
    CHECK(ProjectManager::Open(proj.filePath, reopened, &err), "Reopen project failed: " + err);
    CHECK(reopened.graphics.preset == "Medium" && reopened.graphics.cascadeCount == 2 &&
          reopened.graphics.aoSampleCount == 12 && Near(reopened.graphics.bloomIntensity, 0.35f),
        "ProjectGraphicsConfig persistence lost");
    const auto* rRoot = reopened.scene.Find(rootId);
    const auto* rChild = reopened.scene.Find(childId);
    const auto* rGrand = reopened.scene.Find(grandChildId);
    CHECK(rRoot && rChild && rGrand, "Hierarchy entities missing after reopen");
    CHECK(rChild->parentId == rootId && rGrand->parentId == childId, "Parent IDs mismatch after reopen");
    const auto* rMesh = rRoot->FindComponent(Gameplay::ComponentType::StaticMesh);
    const auto* rRb = rRoot->FindComponent(Gameplay::ComponentType::RigidBody);
    const auto* rLight = rChild->FindComponent(Gameplay::ComponentType::Light);
    const auto* rCam = rGrand->FindComponent(Gameplay::ComponentType::Camera);
    CHECK(rMesh && rMesh->meshAsset == importedMesh.path.generic_string() &&
          rMesh->materialAsset == createdMat.path.generic_string(), "StaticMesh asset refs lost");
    CHECK(rRb && Near(rRb->mass, 2.5f), "RigidBody mass lost");
    CHECK(rLight && rLight->lightType == Gameplay::LightType::Spot && Near(rLight->spotOuterAngle, 40.0f), "SpotLight params lost");
    CHECK(rCam && Near(rCam->fieldOfView, 72.0f) && rCam->isPrimary, "Camera params lost");

    // Missing asset detection
    std::filesystem::remove(reopened.rootPath / createdMat.path, ec);
    std::size_t missingCount = 0, addedCount = 0;
    CHECK(ProjectManager::RefreshCatalog(reopened, &missingCount, &addedCount, &err), "RefreshCatalog failed");
    CHECK(missingCount == 1, "RefreshCatalog missed deleted .tmat");
    CHECK(Assets::MaterialIO::Save(reopened.rootPath / createdMat.path, mat, &err), "Restore .tmat failed");

    // ------------------------------------------------------------------------
    // 5. RuntimeSimulation: Substeps, Gravity, Sphere/Box, Trigger, Scene Preservation
    // ------------------------------------------------------------------------
    const Vec3 editOrigLoc = reopened.scene.Find(sphereId)->transform.location;
    Gameplay::RuntimeSimulation sim;
    sim.Begin(reopened.scene);
    for (int step = 0; step < 120; ++step) sim.Step(1.0f / 60.0f);
    const float sphereEndY = sim.ActiveScene().Find(sphereId)->transform.location.y;
    CHECK(sphereEndY < editOrigLoc.y && sphereEndY >= 0.40f && sphereEndY <= 0.70f, "Sphere did not settle on Ground");
    const float kinEndY = sim.ActiveScene().Find(kinBoxId)->transform.location.y;
    const float topBoxEndY = sim.ActiveScene().Find(topBoxId)->transform.location.y;
    CHECK(Near(kinEndY, 0.5f, 0.01f), "Kinematic body moved unexpectedly");
    CHECK(topBoxEndY >= 1.40f && topBoxEndY <= 1.65f, "Stacked box did not settle atop kinematic box");
    CHECK(sim.ActiveTriggerCount() >= 1, "Trigger overlap not detected");
    const auto stats = sim.GetPhysicsStats();
    CHECK(stats.bodyCount >= 4 && stats.shapeCount >= 4, "Box3D physics stats invalid");
    const auto rayHit = sim.Raycast({0.0f, 10.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 25.0f);
    CHECK(rayHit.hit && rayHit.distance > 0.0f && rayHit.entity != 0, "Box3D Raycast failed");
    const auto camView = Gameplay::RuntimeSimulation::ResolvePrimaryCamera(sim.ActiveScene(), 0);
    CHECK(camView.valid && camView.cameraEntity == grandChildId, "ResolvePrimaryCamera failed on hierarchy");
    sim.End();
    CHECK(Near(reopened.scene.Find(sphereId)->transform.location.y, editOrigLoc.y), "Play contaminated edit scene");

    // 5b. Box3D Angular Dynamics, Impulse, and Trigger Exit
    {
        Gameplay::Scene b3Scene;
        auto& floor = b3Scene.CreateEntity("Floor");
        floor.transform.location = {0.0f, -0.5f, 0.0f};
        Gameplay::Component floorCol{};
        floorCol.type = Gameplay::ComponentType::BoxCollider;
        floorCol.size = {20.0f, 1.0f, 20.0f};
        b3Scene.AddComponent(floor.id, floorCol);

        auto& dynBox = b3Scene.CreateEntity("DynamicBox");
        dynBox.transform.location = {0.0f, 2.0f, 0.0f};
        dynBox.transform.rotation = {0.0f, 0.0f, 25.0f};
        Gameplay::Component boxCol{};
        boxCol.type = Gameplay::ComponentType::BoxCollider;
        boxCol.size = {1.0f, 1.0f, 1.0f};
        b3Scene.AddComponent(dynBox.id, boxCol);
        Gameplay::Component boxRb{};
        boxRb.type = Gameplay::ComponentType::RigidBody;
        boxRb.mass = 2.0f;
        boxRb.friction = 0.6f;
        boxRb.restitution = 0.1f;
        boxRb.isBullet = true;
        b3Scene.AddComponent(dynBox.id, boxRb);

        auto& trig = b3Scene.CreateEntity("ExitTrigger");
        trig.transform.location = {5.0f, 2.0f, 0.0f};
        Gameplay::Component trigCol{};
        trigCol.type = Gameplay::ComponentType::BoxCollider;
        trigCol.size = {1.5f, 1.5f, 1.5f};
        trigCol.isTrigger = true;
        b3Scene.AddComponent(trig.id, trigCol);

        auto& mover = b3Scene.CreateEntity("TriggerMover");
        mover.transform.location = {5.0f, 2.0f, 0.0f};
        Gameplay::Component mCol{};
        mCol.type = Gameplay::ComponentType::SphereCollider;
        mCol.size = {0.8f, 0.8f, 0.8f};
        b3Scene.AddComponent(mover.id, mCol);
        Gameplay::Component mRb{};
        mRb.type = Gameplay::ComponentType::RigidBody;
        mRb.useGravity = false;
        mRb.linearDamping = 0.0f;
        b3Scene.AddComponent(mover.id, mRb);

        Gameplay::RuntimeSimulation b3Sim;
        b3Sim.Begin(b3Scene);
        b3Sim.Step(1.0f / 60.0f);
        CHECK(b3Sim.ActiveTriggerCount() == 1, "Box3D trigger enter failed");
        CHECK(b3Sim.SetLinearVelocity(mover.id, {8.0f, 0.0f, 0.0f}), "Box3D SetLinearVelocity failed");
        for (int s = 0; s < 60; ++s) b3Sim.Step(1.0f / 60.0f);
        CHECK(b3Sim.ActiveTriggerCount() == 0, "Box3D trigger exit failed");
        CHECK(b3Sim.ActiveScene().Find(mover.id)->transform.location.x > 8.0f, "Box3D velocity integration failed");
        const auto* settledBox = b3Sim.ActiveScene().Find(dynBox.id);
        CHECK(settledBox->transform.location.y >= 0.4f && settledBox->transform.location.y <= 1.0f, "Box3D tilted box did not settle on floor");
        CHECK(std::abs(settledBox->transform.rotation.z) < 15.0f, "Box3D angular dynamics did not tip/settle tilted box");
        b3Sim.End();
    }
    std::cout << "[OK] Persistence cycle (10 steps), hierarchy, catalog, and Box3D RuntimeSimulation passed.\n";

    // ------------------------------------------------------------------------
    // 6. Editor CommandHistory (Scene + Material Undo/Redo)
    // ------------------------------------------------------------------------
    EditorUI::CommandHistory history;
    const Gameplay::Scene sceneBefore = reopened.scene;
    reopened.scene.RenameEntity(rootId, "RenamedRoot");
    history.RecordChange("Rename", sceneBefore, rootId, reopened.scene, rootId);
    const MaterialData matBefore = mat;
    mat.metallic = 0.1f;
    history.RecordMaterialChange("Edit Metallic", matBefore, mat);
    EditorUI::UndoKind uKind{};
    EntityId selOut = rootId;
    CHECK(history.UndoAny(reopened.scene, selOut, mat, uKind) && uKind == EditorUI::UndoKind::Material && Near(mat.metallic, 0.85f),
        "Material Undo failed");
    CHECK(history.UndoAny(reopened.scene, selOut, mat, uKind) && uKind == EditorUI::UndoKind::Scene && reopened.scene.Find(rootId)->name == "HierarchyRoot",
        "Scene Undo failed");
    CHECK(history.RedoAny(reopened.scene, selOut, mat, uKind) && reopened.scene.Find(rootId)->name == "RenamedRoot",
        "Scene Redo failed");
    std::cout << "[OK] CommandHistory Scene + Material Undo/Redo passed.\n";

    EditorUI::CommandHistory materialDocuments;
    MaterialData materialA, materialB;
    materialDocuments.SetMaterialDocumentKey("Materials/A.tmat");
    const MaterialData beforeA = materialA;
    materialA.metallic = 0.25f;
    materialDocuments.RecordMaterialChange("Edit A", beforeA, materialA);
    materialDocuments.SetMaterialDocumentKey("Materials/B.tmat");
    const MaterialData beforeB = materialB;
    materialB.roughness = 0.2f;
    materialDocuments.RecordMaterialChange("Edit B", beforeB, materialB);
    CHECK(!materialDocuments.CanUndo("Materials/C.tmat") && materialDocuments.CanUndo("Materials/A.tmat") &&
          materialDocuments.UndoDescription("Materials/A.tmat") == "Edit A",
        "Material document Undo availability leaked across tabs");
    EditorUI::UndoKind isolatedKind{};
    CHECK(materialDocuments.UndoAny(reopened.scene, selOut, materialA, isolatedKind, "Materials/A.tmat") &&
          isolatedKind == EditorUI::UndoKind::Material && Near(materialA.metallic, MaterialData{}.metallic) &&
          Near(materialB.roughness, 0.2f),
        "Undo from one material tab changed another material");
    CHECK(materialDocuments.RedoAny(reopened.scene, selOut, materialA, isolatedKind, "Materials/A.tmat") &&
          Near(materialA.metallic, 0.25f),
        "Redo from one material tab failed after another tab was edited");
    materialDocuments.ForgetMaterialDocument("Materials/A.tmat");
    CHECK(!materialDocuments.CanUndo("Materials/A.tmat") && materialDocuments.CanUndo("Materials/B.tmat") &&
          materialDocuments.UndoDescription("Materials/B.tmat") == "Edit B",
        "Closing a material document did not discard only its own history");
    materialDocuments.ClearSceneHistory();
    CHECK(materialDocuments.CanUndo("Materials/B.tmat"),
        "Switching scenes discarded an open material document's history");
    std::cout << "[OK] Per-document material Undo/Redo isolation passed.\n";

    // ------------------------------------------------------------------------
    // 7. Window Management, Docking, Floating, Layouts & Monitor Clamping
    // ------------------------------------------------------------------------
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"TransdersalVerifyHost";
    RegisterClassExW(&wc);
    HWND host = CreateWindowExW(0, L"TransdersalVerifyHost", L"VerifyHost", WS_OVERLAPPEDWINDOW,
        0, 0, 1280, 760, nullptr, nullptr, wc.hInstance, nullptr);
    CHECK(host != nullptr, "Create host HWND failed");

    {
        EditorUI::WindowManager wm;
        EditorUI::ThemeMetrics metrics{};
        metrics.Update(144); // Test 150% DPI scaling
        const RECT workArea{0, 66, 1280, 734};
        wm.ComputeLayout(workArea, metrics);
        CHECK(!wm.VisibleLeaves().empty(), "WindowManager Default layout produced no visible leaves");
        CHECK(wm.FindPanelByKey("GraphicsSettings") == EditorUI::PanelId::GraphicsSettings, "FindPanelByKey failed");

        // Dock & Tab operations without duplicates
        auto* vpLeaf = wm.FindLeafContaining(EditorUI::PanelId::Viewport);
        CHECK(vpLeaf != nullptr, "Viewport leaf missing");
        CHECK(wm.DockPanel(EditorUI::PanelId::GraphicsDiagnostics, vpLeaf, EditorUI::DockZone::Left), "DockPanel Left failed");
        wm.ComputeLayout(workArea, metrics);
        CHECK(wm.IsPanelRenderedInMainWorkspace(EditorUI::PanelId::GraphicsDiagnostics), "Docked panel not active");

        // Hide / restore panel preserving identity
        CHECK(wm.SetPanelVisible(EditorUI::PanelId::Outliner, false, host, DefWindowProcW, nullptr), "Hide Outliner failed");
        wm.ComputeLayout(workArea, metrics);
        CHECK(!wm.IsPanelRenderedInMainWorkspace(EditorUI::PanelId::Outliner), "Hidden Outliner still rendered");
        CHECK(wm.SetPanelVisible(EditorUI::PanelId::Outliner, true, host, DefWindowProcW, nullptr), "Restore Outliner failed");
        wm.ComputeLayout(workArea, metrics);
        CHECK(wm.IsPanelRenderedInMainWorkspace(EditorUI::PanelId::Outliner), "Restored Outliner missing");

        // Floating window + DockBackFromFloat roundtrip + Duplicate prevention
        CHECK(wm.FloatPanel(EditorUI::PanelId::MaterialEditor, {100, 100, 460, 480}, host, DefWindowProcW, nullptr), "FloatPanel failed");
        CHECK(wm.FloatingHosts().size() == 1, "Floating host not created");
        CHECK(wm.FloatPanel(EditorUI::PanelId::MaterialEditor, {200, 200, 560, 580}, host, DefWindowProcW, nullptr) && wm.FloatingHosts().size() == 1,
            "Duplicate floating window should not be created");
        CHECK(wm.DockBackFromFloat(EditorUI::PanelId::MaterialEditor, EditorUI::DockZone::Right), "DockBackFromFloat failed");
        CHECK(wm.FloatingHosts().empty(), "Floating host remained after redock");

        // Offscreen multi-monitor recovery clamp
        const RECT clamped = EditorUI::WindowManager::ClampRectToMonitors({-50000, -50000, -49500, -49500});
        CHECK(clamped.left >= -4000 && clamped.right - clamped.left >= 240, "Offscreen monitor clamp failed");

        // Layout save/load persistence + corrupt recovery
        const auto layoutPath = tempRoot / L"test_layout.tlayout";
        CHECK(wm.SaveLayouts(layoutPath, &err), "SaveLayouts failed: " + err);
        wm.ApplyPreset(EditorUI::LayoutPreset::Compact);
        CHECK(wm.ActivePreset() == EditorUI::LayoutPreset::Compact, "ApplyPreset Compact failed");
        CHECK(wm.LoadLayouts(layoutPath, host, DefWindowProcW, nullptr, &err), "LoadLayouts failed: " + err);
        CHECK(wm.ActivePreset() == EditorUI::LayoutPreset::Custom, "Loaded layout preset mismatch");

        // Corrupt layout file should back up to .corrupt and recover cleanly to Default
        {
            std::ofstream bad(layoutPath, std::ios::trunc);
            // An unsupported version quarantines the file; a readable v1/v2 file
            // is migrated in place instead, so use 99 to exercise the backup.
            bad << "TRANSDERSAL_LAYOUT 99\nTREE_BEGIN\nGARBAGE\n";
        }
        CHECK(!wm.LoadLayouts(layoutPath, host, DefWindowProcW, nullptr, &err), "Corrupt layout must fail cleanly");
        CHECK(std::filesystem::exists(layoutPath.wstring() + L".corrupt"), "Corrupt layout backup not created");
        CHECK(wm.ActivePreset() == EditorUI::LayoutPreset::Default, "Failed layout did not reset to Default");
        std::cout << "[OK] WindowManager (Dock/Tab/Float/DPI/MonitorClamp/SaveLoad/CorruptRecovery) passed.\n";
    }

    // ------------------------------------------------------------------------
    // 8. Graphics D3D11 CSM, Local Shadows, SSAO, PostPipeline, Presets & Diagnostic Scene
    // ------------------------------------------------------------------------
    HWND floatHost = CreateWindowExW(0, L"TransdersalVerifyHost", L"VerifyFloat", WS_OVERLAPPEDWINDOW,
        40, 40, 640, 480, host, nullptr, wc.hInstance, nullptr);
    CHECK(floatHost != nullptr, "Create floatHost HWND failed");

    {
        // Enrich diagnostic scene with displaced geometry + emissive material + extra lights
        auto& farBox = reopened.scene.CreateEntity("DisplacedShadowCaster");
        farBox.transform.location = {500.0f, 1.5f, -400.0f};
        Gameplay::Component fm;
        fm.type = Gameplay::ComponentType::StaticMesh;
        fm.primitive = Gameplay::PrimitiveType::Cube;
        fm.materialAsset = createdMat.path.generic_string();
        reopened.scene.AddComponent(farBox.id, fm);

        auto& pointEnt = reopened.scene.CreateEntity("DiagPointLight");
        pointEnt.transform.location = {2.0f, 2.2f, 1.5f};
        Gameplay::Component pl;
        pl.type = Gameplay::ComponentType::Light;
        pl.lightType = Gameplay::LightType::Point;
        pl.intensity = 4.0f;
        reopened.scene.AddComponent(pointEnt.id, pl);

        auto& rectEnt = reopened.scene.CreateEntity("DiagRectLight");
        rectEnt.transform.location = {-2.0f, 2.4f, -1.0f};
        rectEnt.transform.rotation = {25.0f, 20.0f, 0.0f};
        Gameplay::Component rl;
        rl.type = Gameplay::ComponentType::Light;
        rl.lightType = Gameplay::LightType::Rect;
        rl.intensity = 3.0f;
        reopened.scene.AddComponent(rectEnt.id, rl);

        // Go beyond the old four-light local shadow limit and exercise repeated light types.
        auto addLocalShadowLight = [&](const char* name, Gameplay::LightType type, Vec3 position) {
            auto& entity = reopened.scene.CreateEntity(name);
            entity.transform.location = position;
            Gameplay::Component light;
            light.type = Gameplay::ComponentType::Light;
            light.lightType = type;
            light.intensity = 2.0f;
            reopened.scene.AddComponent(entity.id, light);
        };
        addLocalShadowLight("DiagPointLight_2", Gameplay::LightType::Point, {-3.0f, 2.0f, 2.0f});
        addLocalShadowLight("DiagSpotLight_2", Gameplay::LightType::Spot, {3.0f, 2.0f, 2.0f});
        addLocalShadowLight("DiagRectLight_2", Gameplay::LightType::Rect, {0.0f, 3.0f, -3.0f});
        addLocalShadowLight("DiagDirectionalLight_2", Gameplay::LightType::Directional, {1.0f, 4.0f, -2.0f});

        Graphics::Viewport vp;
        CHECK(vp.Create(host), "Viewport::Create failed");
        vp.SetProjectRoot(reopened.rootPath);
        vp.SetScene(&reopened.scene, rootId);
        vp.FocusOnEntity(rootId);
        vp.SetGizmoMode(Graphics::GizmoMode::Rotate);

        // Cycle Presets: Low -> Medium -> High -> Ultra (render 4 frames each so N-2 GPU timestamp queries settle)
        vp.SetBounds(0, 0, 1280, 720);
        for (auto preset : {Graphics::QualityPreset::Low, Graphics::QualityPreset::Medium, Graphics::QualityPreset::High, Graphics::QualityPreset::Ultra}) {
            vp.ApplyPreset(preset);
            for (int f = 0; f < 4; ++f) {
                SendMessageW(vp.Handle(), WM_PAINT, 0, 0);
                Sleep(5);
            }
            const auto st = vp.Stats();
            const auto dg = vp.Diagnostics();
            CHECK(st.gpuReady && dg.shaderErrors.empty(), "Shader errors or GPU failure during preset test");
            CHECK(dg.renderTargetBytes > 0, "RenderTarget memory diagnostic zero");
            std::wcout << L"    Preset[" << Graphics::QualityPresetLabel(preset) << L"] "
                       << dg.renderWidth << L"x" << dg.renderHeight
                       << L" CSM=" << dg.activeCascades << L"@" << dg.shadowResolution
                       << L" AdditionalShadowLights=" << dg.activeAdditionalShadowLights
                       << L" Draws=" << st.drawCalls << L" CPU=" << st.cpuFrameMs << L"ms"
                       << L" GPU=" << dg.gpuFrameMs << L"ms RT=" << (dg.renderTargetBytes / (1024 * 1024)) << L"MB\n";
        }

        // Test Orthographic + ViewModes (Lit, Unlit, Wireframe, CSM, AO Only/Raw/Blur, Post Debug)
        auto opts = vp.RenderOptions();
        opts.renderer.projectionMode = Graphics::CameraProjectionMode::Orthographic;
        opts.renderer.showShadowFrustumDebug = true;
        for (auto vm : {Graphics::ViewportViewMode::Lit, Graphics::ViewportViewMode::Unlit, Graphics::ViewportViewMode::Wireframe,
                        Graphics::ViewportViewMode::CascadeIndexDebug, Graphics::ViewportViewMode::AoOnly,
                        Graphics::ViewportViewMode::AoRaw, Graphics::ViewportViewMode::PostBloom}) {
            opts.renderer.viewMode = vm;
            vp.SetRenderOptions(opts);
            SendMessageW(vp.Handle(), WM_PAINT, 0, 0);
            CHECK(vp.Stats().gpuReady, "Viewport failed rendering view mode");
        }

        // Reparent test (simulating floating Viewport) + RenderScale + Resize
        CHECK(vp.Reparent(floatHost), "Viewport::Reparent failed");
        opts.renderer.projectionMode = Graphics::CameraProjectionMode::Perspective;
        opts.renderer.viewMode = Graphics::ViewportViewMode::Lit;
        opts.renderer.renderScale = 0.75f;
        vp.SetRenderOptions(opts);
        const int sizes[4][2] = {{640, 480}, {1280, 720}, {320, 240}, {1024, 768}};
        for (const auto& sz : sizes) {
            vp.SetBounds(0, 0, sz[0], sz[1]);
            SendMessageW(vp.Handle(), WM_PAINT, 0, 0);
            const auto st = vp.Stats();
            CHECK(st.gpuReady && st.triangles > 0 && st.drawCalls > 0, "Viewport render failed after resize/reparent");
        }
        vp.InvalidateAssetCaches();
        SendMessageW(vp.Handle(), WM_PAINT, 0, 0);
        const auto finalStats = vp.Stats();
        const auto finalDiag = vp.Diagnostics();
        CHECK(finalDiag.activeCascades == 4 && finalDiag.activeAdditionalShadowLights >= 7,
            "Expected 4 CSM cascades plus shadow maps for additional Directional, Point, Spot, and Rect lights in Ultra");
        std::cout << "[OK] D3D11 CSM(" << finalDiag.activeCascades << ") + AdditionalShadowLights(" << finalDiag.activeAdditionalShadowLights
                  << ") + SSAO(" << finalDiag.aoScaleLabel << ") + PostPipeline + Presets + Reparent/Resize passed (Draws="
                  << finalStats.drawCalls << ", Tris=" << finalStats.triangles
                  << ", CPU=" << finalStats.cpuFrameMs << " ms, RT="
                  << (finalDiag.renderTargetBytes / (1024 * 1024)) << " MB).\n";
    }

    DestroyWindow(floatHost);
    DestroyWindow(host);
    ProjectManager::RemoveRecentProject(proj.filePath);
    std::filesystem::remove_all(tempRoot, ec);

    // ------------------------------------------------------------------------
    // 8. Material System (.tmat serialization + Material Graph)
    // ------------------------------------------------------------------------
    {
        // Defaults.
        MaterialData m;
        CHECK(m.name == "DefaultMaterial", "Default material name");
        CHECK(Near(m.baseColor.x, 0.72f) && Near(m.baseColor.y, 0.76f) && Near(m.baseColor.z, 0.74f) && Near(m.baseColor.w, 1.0f), "Default base color");
        CHECK(Near(m.metallic, 0.05f) && Near(m.roughness, 0.55f) && Near(m.opacity, 1.0f), "Default scalar properties");
        CHECK(!m.twoSided && m.useGraph == false, "Default flags");

        // Property modification.
        m.metallic = 0.8f; m.roughness = 0.2f; m.emissiveIntensity = 2.0f;
        CHECK(Near(m.metallic, 0.8f) && Near(m.roughness, 0.2f) && Near(m.emissiveIntensity, 2.0f), "Material property modification");

        // Serialization round-trip (planar material).
        std::filesystem::path matPath = tempRoot / "test_material.tmat";
        std::filesystem::create_directories(tempRoot, ec);
        std::string err;
        bool saved = MaterialIO::Save(matPath, m, &err);
        if (!saved) std::cerr << "    save err: " << err << "\n";
        CHECK(saved, "Save planar material");
        MaterialData m2;
        CHECK(MaterialIO::Load(matPath, m2, &err), "Load planar material");
        CHECK(m2.name == m.name, "Round-trip name");
        CHECK(Near(m2.metallic, m.metallic) && Near(m2.roughness, m.roughness) && Near(m2.emissiveIntensity, m.emissiveIntensity), "Round-trip scalars");
        CHECK(!m2.useGraph, "Round-trip useGraph false");

        // Graph material: FloatConstant -> MaterialOutput.Base Color.
        MaterialGraph g;
        GraphNode fc; fc.id = 1; fc.type = "Float3Constant"; fc.label = "Float3Constant";
        GraphPin fcOut; fcOut.id = 20; fcOut.name = "Value"; fcOut.type = GraphPinType::Float3; fcOut.isOutput = true; fcOut.nodeId = 1; fc.outputs.push_back(fcOut);
        GraphNode out; out.id = 2; out.type = "MaterialOutput"; out.label = "MaterialOutput";
        GraphPin outBase; outBase.id = 30; outBase.name = "Base Color"; outBase.type = GraphPinType::Float3; outBase.isOutput = false; outBase.nodeId = 2; out.inputs.push_back(outBase);
        g.nodes.push_back(fc); g.nodes.push_back(out);
        GraphLink link; link.id = 100; link.outputNodeId = 1; link.outputPinId = 20; link.inputNodeId = 2; link.inputPinId = 30; g.links.push_back(link);

        auto validateOk = [&](const MaterialGraph& gg, bool expectValid) {
            auto r = ValidateGraph(gg);
            CHECK(r.valid == expectValid, "Graph validation result mismatch");
            for (auto& e : r.errors) std::cerr << "    graph error: " << e.message << "\n";
        };
        validateOk(g, true);
        {
            MaterialGraph withExtension = g;
            GraphNode unknown; unknown.id = 77; unknown.type = "ExtensionNode"; unknown.label = "Not Installed";
            withExtension.nodes.push_back(unknown);
            const auto diagnostics = ValidateGraph(withExtension);
            CHECK(diagnostics.valid && !diagnostics.warnings.empty(), "Disconnected extension nodes are retained as warnings");
            auto generated = GenerateMaterialShaderHlsl(withExtension);
            CHECK(!generated.hlsl.empty() && generated.hlsl.find("ExtensionNode") == std::string::npos,
                "Disconnected extension nodes do not enter generated shader code");
        }

        // Cycle detection: Add1.Result -> Add2.A, Add2.Result -> Add1.A.
        MaterialGraph cg;
        GraphNode a; a.id = 1; a.type = "Add";
        GraphPin aout; aout.id = 10; aout.name = "Result"; aout.type = GraphPinType::Float; aout.isOutput = true; aout.nodeId = 1; a.outputs.push_back(aout);
        GraphPin ainA; ainA.id = 11; ainA.name = "A"; ainA.type = GraphPinType::Float; ainA.isOutput = false; ainA.nodeId = 1; a.inputs.push_back(ainA);
        GraphNode b; b.id = 2; b.type = "Add";
        GraphPin bout; bout.id = 20; bout.name = "Result"; bout.type = GraphPinType::Float; bout.isOutput = true; bout.nodeId = 2; b.outputs.push_back(bout);
        GraphPin binA; binA.id = 21; binA.name = "A"; binA.type = GraphPinType::Float; binA.isOutput = false; binA.nodeId = 2; b.inputs.push_back(binA);
        GraphLink cl1; cl1.id = 1; cl1.outputNodeId = 1; cl1.outputPinId = 10; cl1.inputNodeId = 2; cl1.inputPinId = 21;
        GraphLink cl2; cl2.id = 2; cl2.outputNodeId = 2; cl2.outputPinId = 20; cl2.inputNodeId = 1; cl2.inputPinId = 11;
        cg.nodes.push_back(a); cg.nodes.push_back(b); cg.links.push_back(cl1); cg.links.push_back(cl2);
        const auto cycleResult = ValidateGraph(cg);
        CHECK(!cycleResult.valid && std::any_of(cycleResult.errors.begin(), cycleResult.errors.end(), [](const auto& error) {
            return error.message.find("dependency cycle") != std::string::npos;
        }), "Dependency cycle is reported explicitly");
        CHECK(Assets::WouldCreateDependencyCycle(g, 2, 1) &&
              !Assets::WouldCreateDependencyCycle(g, 3, 1),
            "Graph connection preflight distinguishes cyclic and safe links");

        // Graph mutations are shared by the editor and the Assets graph system.
        {
            MaterialGraph mutations = g;
            std::string mutationError;
            bool changed = false;
            CHECK(Assets::ConnectGraphPins(mutations, 1, 20, 2, 30, &mutationError, &changed) &&
                  !changed && mutations.links.size() == 1,
                "Reconnecting the same pins is idempotent");

            GraphNode alternate = fc;
            alternate.id = 3;
            alternate.outputs[0].id = 40;
            alternate.outputs[0].nodeId = alternate.id;
            mutations.nodes.push_back(alternate);
            CHECK(Assets::ConnectGraphPins(mutations, 3, 40, 2, 30, &mutationError, &changed) &&
                  changed && mutations.links.size() == 1 && mutations.links[0].outputNodeId == 3,
                "Connecting a used input replaces its previous link");

            GraphNode textureParameter;
            textureParameter.id = 4;
            textureParameter.type = "TextureParameter";
            GraphPin textureOutput;
            textureOutput.id = 50;
            textureOutput.name = "Texture";
            textureOutput.type = GraphPinType::Texture2D;
            textureOutput.isOutput = true;
            textureOutput.nodeId = textureParameter.id;
            textureParameter.outputs.push_back(textureOutput);
            mutations.nodes.push_back(textureParameter);
            const auto priorLinks = mutations.links;
            CHECK(!Assets::ConnectGraphPins(mutations, 4, 50, 2, 30, &mutationError, &changed) &&
                  !changed && mutations.links.size() == priorLinks.size() &&
                  mutationError.find("incompatible") != std::string::npos,
                "Incompatible graph links are rejected without mutation");

            MaterialGraph cycleMutation;
            cycleMutation.nodes = {a, b};
            CHECK(Assets::ConnectGraphPins(cycleMutation, 1, 10, 2, 21, &mutationError, &changed) && changed,
                "A valid graph link is accepted");
            const auto cycleLinkCount = cycleMutation.links.size();
            CHECK(!Assets::ConnectGraphPins(cycleMutation, 2, 20, 1, 11, &mutationError, &changed) &&
                  !changed && cycleMutation.links.size() == cycleLinkCount &&
                  mutationError.find("cycle") != std::string::npos,
                "Cyclic graph links are rejected without mutation");

            CHECK(Assets::RemoveGraphNode(mutations, 3) && mutations.links.empty() &&
                  !Assets::RemoveGraphNode(mutations, 3),
                "Deleting a graph node removes its links");
            CHECK(Assets::RemoveGraphLink(cycleMutation, cycleMutation.links[0].id) &&
                  cycleMutation.links.empty() && !Assets::RemoveGraphLink(cycleMutation, 999),
                "Graph links can be removed by stable id");
        }

        {
            MaterialGraph wrongPinType = g;
            wrongPinType.nodes[0].outputs[0].type = GraphPinType::Float2;
            const auto typeDiagnostics = ValidateGraph(wrongPinType);
            CHECK(!typeDiagnostics.valid && std::any_of(typeDiagnostics.errors.begin(), typeDiagnostics.errors.end(),
                [](const auto& error) { return error.message.find("registered node type") != std::string::npos; }),
                "Built-in node pins are checked against their registered types");

            MaterialGraph nonFiniteNodeValue = g;
            nonFiniteNodeValue.nodes[0].params[0] = std::numeric_limits<float>::quiet_NaN();
            const auto finiteDiagnostics = ValidateGraph(nonFiniteNodeValue);
            CHECK(!finiteDiagnostics.valid && std::any_of(finiteDiagnostics.errors.begin(), finiteDiagnostics.errors.end(),
                [](const auto& error) { return error.message.find("non-finite") != std::string::npos; }),
                "Non-finite node properties are rejected");
        }

        MaterialGraph detachedCycle = g;
        GraphNode detachedA = a;
        detachedA.id = 11;
        for (auto& pin : detachedA.inputs) pin.nodeId = detachedA.id;
        for (auto& pin : detachedA.outputs) pin.nodeId = detachedA.id;
        GraphNode detachedB = b;
        detachedB.id = 12;
        for (auto& pin : detachedB.inputs) pin.nodeId = detachedB.id;
        for (auto& pin : detachedB.outputs) pin.nodeId = detachedB.id;
        detachedCycle.nodes.push_back(detachedA);
        detachedCycle.nodes.push_back(detachedB);
        detachedCycle.links.push_back({11, 11, 10, 12, 21});
        detachedCycle.links.push_back({12, 12, 20, 11, 11});
        const auto detachedCycleResult = ValidateGraph(detachedCycle);
        CHECK(!detachedCycleResult.valid && std::any_of(detachedCycleResult.errors.begin(), detachedCycleResult.errors.end(), [](const auto& error) {
            return error.message.find("dependency cycle") != std::string::npos;
        }), "Dependency cycles are rejected even in disconnected graph regions");

        // Graph serialization round-trip.
        MaterialData gm; gm.useGraph = true; gm.graph = g;
        gm.previewPrimitive = 1;
        gm.graph.nodes[0].position = {137.5f, 289.25f};
        gm.graphParameterValues["501"] = {0.1f, 0.2f, 0.3f, 0.4f};
        std::filesystem::path graphPath = tempRoot / "test_graph.tmat";
        CHECK(MaterialIO::Save(graphPath, gm, &err), "Save graph material");
        MaterialData gm2;
        bool loadedOk = MaterialIO::Load(graphPath, gm2, &err);
        if (!loadedOk) std::cerr << "    load err: " << err << "\n";
        CHECK(loadedOk, "Load graph material");
        CHECK(gm2.useGraph, "Loaded useGraph true");
        CHECK(gm2.previewPrimitive == 1, "Material preview geometry round-trip");
        CHECK(Near(gm2.graph.nodes[0].position.x, 137.5f) && Near(gm2.graph.nodes[0].position.y, 289.25f),
            "Graph node canvas positions round-trip");
        CHECK(Near(gm2.graphParameterValues.at("501").z, 0.3f), "Material graph parameter override round-trip");
        CHECK(gm2.graph.nodes.size() == 2 && gm2.graph.links.size() == 1, "Graph structure preserved");
        CHECK(gm2.graph.nodes[0].id == 1 && gm2.graph.nodes[1].id == 2, "Stable node ids");
        CHECK(gm2.graph.links[0].outputNodeId == 1 && gm2.graph.links[0].inputNodeId == 2, "Stable link endpoints");

        // v4 retains generator versions, node versions, unknown node records,
        // unknown graph records, and future pin type ids during round trips.
        {
            MaterialData forward = gm;
            forward.graph.generator = "Transdersal Material Graph Test Generator";
            forward.graph.preservedData.push_back("future_graph_option=kept");
            GraphNode future; future.id = 90; future.type = "ExtensionNode"; future.label = "From Plugin";
            future.version = 4;
            future.preservedData.push_back("plugin_payload=opaque");
            GraphPin futurePin; futurePin.id = 901; futurePin.nodeId = 90; futurePin.name = "Future Pin";
            futurePin.type = GraphPinType::Invalid; futurePin.rawTypeValue = 74; futurePin.isOutput = true;
            future.outputs.push_back(futurePin);
            forward.graph.nodes.push_back(future);
            const auto futurePath = tempRoot / "future_node_roundtrip.tmat";
            CHECK(MaterialIO::Save(futurePath, forward, &err), "Save future node extension data");
            MaterialData restored;
            CHECK(MaterialIO::Load(futurePath, restored, &err), "Load future node extension data");
            CHECK(restored.graph.generator == forward.graph.generator && restored.graph.version == forward.graph.version,
                "Graph generator and version round-trip");
            CHECK(restored.graph.preservedData == forward.graph.preservedData, "Unknown graph records round-trip");
            CHECK(restored.graph.nodes.back().version == 4 && restored.graph.nodes.back().preservedData == future.preservedData,
                "Unknown node version and records round-trip");
            CHECK(restored.graph.nodes.back().outputs[0].rawTypeValue == 74, "Unknown pin type id round-trip");
        }

        // Material instances save only parent references and parameter
        // overrides, then resolve the parent's graph at load time.
        {
            const auto root = tempRoot / "material_instances";
            std::filesystem::create_directories(root, ec);
            MaterialData base = gm;
            base.name = "BaseGraph";
            base.graphParameterValues["Tint"] = {0.8f, 0.7f, 0.6f, 1.0f};
            const auto basePath = root / "base.tmat";
            CHECK(MaterialIO::Save(basePath, base, &err), "Save material instance parent");
            MaterialData instance;
            instance.name = "TintedInstance";
            instance.isMaterialInstance = true;
            instance.parentMaterial = "base.tmat";
            instance.previewPrimitive = 0;
            instance.instanceParameterOverrides["Tint"] = {0.2f, 0.3f, 0.4f, 1.0f};
            const auto instancePath = root / "instance.tmat";
            CHECK(MaterialIO::Save(instancePath, instance, &err), "Save material instance overrides");
            MaterialData resolved;
            CHECK(MaterialIO::LoadResolved(root, "instance.tmat", resolved, &err), "Resolve material instance");
            CHECK(resolved.isMaterialInstance && resolved.graph.nodes.size() == base.graph.nodes.size(),
                "Material instance resolves its inherited graph");
            CHECK(resolved.previewPrimitive == 0, "Material instance keeps its own preview geometry");
            CHECK(Near(resolved.graphParameterValues["Tint"].x, 0.2f) &&
                  Near(resolved.inheritedGraphParameterValues["Tint"].x, 0.8f),
                "Material instance overrides and inherited defaults remain distinct");
            MaterialData rawInstance;
            CHECK(MaterialIO::Load(instancePath, rawInstance, &err), "Load raw material instance asset");
            CHECK(rawInstance.graph.nodes.empty() && Near(rawInstance.graphParameterValues["Tint"].x, 0.2f),
                "Material instance asset does not duplicate the parent graph");
            MaterialData reloadedBase;
            CHECK(MaterialIO::LoadResolved(root, "base.tmat", reloadedBase, &err) &&
                  Near(reloadedBase.graphParameterValues["Tint"].x, 0.8f),
                "Saving a material instance does not alter its parent defaults");

            MaterialData cycleA;
            cycleA.name = "CycleA";
            cycleA.isMaterialInstance = true;
            cycleA.parentMaterial = "cycle_b.tmat";
            MaterialData cycleB;
            cycleB.name = "CycleB";
            cycleB.isMaterialInstance = true;
            cycleB.parentMaterial = "cycle_a.tmat";
            CHECK(MaterialIO::Save(root / "cycle_a.tmat", cycleA, &err) &&
                  MaterialIO::Save(root / "cycle_b.tmat", cycleB, &err), "Save cyclic material instance fixtures");
            MaterialData cyclic;
            std::string cycleError;
            CHECK(!MaterialIO::LoadResolved(root, "cycle_a.tmat", cyclic, &cycleError) &&
                  cycleError.find("cycle") != std::string::npos,
                "Material instance parent cycles are rejected with a diagnostic");
        }

        // HLSL generation.
        auto gen = Assets::GenerateMaterialShaderHlsl(gm.graph);
        CHECK(!gen.hlsl.empty(), "HLSL generation produced output");
        CHECK(gen.hlsl.find("GraphMeshPS") != std::string::npos, "HLSL has entry point");
        CHECK(gen.hlsl.find("SurfaceEvalResult") != std::string::npos, "HLSL has surface result struct");
        auto gen2 = Assets::GenerateMaterialShaderHlsl(gm.graph);
        CHECK(gen.hlsl == gen2.hlsl, "HLSL generation deterministic");
        {
            ID3DBlob* shaderBlob = nullptr;
            ID3DBlob* diagnostics = nullptr;
            const HRESULT compileResult = D3DCompile(gen.hlsl.data(), gen.hlsl.size(), "VerifyMaterialGraph", nullptr, nullptr,
                "GraphMeshPS", "ps_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &shaderBlob, &diagnostics);
            CHECK(SUCCEEDED(compileResult) && shaderBlob != nullptr, "Generated graph HLSL compiles for DX11");
            if (diagnostics) diagnostics->Release();
            if (shaderBlob) shaderBlob->Release();
        }

        // Exercise the runtime shader cache with a WARP device: successful
        // compilation is reused, editor override cleanup leaves the compiled
        // shader alive, and a later invalid graph keeps that last good shader.
        {
            ID3D11Device* materialTestDevice = nullptr;
            ID3D11DeviceContext* materialTestContext = nullptr;
            D3D_FEATURE_LEVEL featureLevel{};
            const HRESULT deviceResult = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                nullptr, 0, D3D11_SDK_VERSION, &materialTestDevice, &featureLevel, &materialTestContext);
            CHECK(SUCCEEDED(deviceResult) && materialTestDevice != nullptr && materialTestContext != nullptr &&
                  featureLevel >= D3D_FEATURE_LEVEL_10_0,
                "Create WARP device for material shader cache verification");
            {
                Graphics::RenderResourceCache cache;
                cache.Initialize(materialTestDevice);
                const auto materialCacheRoot = tempRoot / "material_cache_test";
                std::filesystem::create_directories(materialCacheRoot / "Materials", ec);
                MaterialData savedMaterial = gm;
                savedMaterial.name = "SavedMaterial";
                CHECK(MaterialIO::Save(materialCacheRoot / "Materials/cache_test.tmat", savedMaterial, &err),
                    "Write saved material for override cleanup verification");
                cache.SetProjectRoot(materialCacheRoot);
                std::string cacheError;
                bool pending = false;
                auto* shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", gm, &cacheError, &pending);
                CHECK(pending && shader == nullptr, "Initial material shader compile is asynchronous");
                for (int attempt = 0; attempt < 5000 && pending; ++attempt) {
                    Sleep(1);
                    shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", gm, &cacheError, &pending);
                }
                CHECK(shader != nullptr && !pending && cacheError.empty(),
                    "Material shader compiles and becomes ready from the runtime cache");
                ID3D11PixelShader* lastGoodShader = shader;

                auto makeBuiltInNode = [](const char* typeName, std::uint64_t id) {
                    GraphNode node;
                    node.id = id;
                    const auto* descriptor = FindNodeType(typeName);
                    if (!descriptor) return node;
                    node.type = descriptor->typeName;
                    node.label = descriptor->label;
                    node.paramCount = descriptor->defaultParamCount;
                    for (int i = 0; i < 4; ++i) node.params[i] = descriptor->defaultParams[i];
                    std::uint64_t pinId = id * 100;
                    for (const auto& spec : descriptor->inputPins) {
                        GraphPin pin;
                        pin.id = pinId++;
                        pin.nodeId = id;
                        pin.name = spec.first;
                        pin.type = spec.second;
                        pin.isOutput = false;
                        pin.defaultCount = static_cast<int>((std::max)(std::size_t{1}, GraphPinComponentCount(pin.type)));
                        if (typeName == std::string("MaterialOutput") && pin.name == "Base Color")
                            pin.defaultValue[0] = pin.defaultValue[1] = pin.defaultValue[2] = 0.8f;
                        if (typeName == std::string("MaterialOutput") && pin.name == "Roughness") pin.defaultValue[0] = 0.5f;
                        if (typeName == std::string("MaterialOutput") &&
                            (pin.name == "Ambient Occlusion" || pin.name == "Opacity")) pin.defaultValue[0] = 1.0f;
                        node.inputs.push_back(pin);
                    }
                    for (const auto& spec : descriptor->outputPins) {
                        GraphPin pin;
                        pin.id = pinId++;
                        pin.nodeId = id;
                        pin.name = spec.first;
                        pin.type = spec.second;
                        pin.isOutput = true;
                        node.outputs.push_back(pin);
                    }
                    return node;
                };
                GraphNode outputNode = makeBuiltInNode("MaterialOutput", 1);
                GraphNode textureNode = makeBuiltInNode("TextureSample", 2);
                textureNode.stringParam = "Textures/cache_probe.png";
                const auto rgbPin = std::find_if(textureNode.outputs.begin(), textureNode.outputs.end(), [](const GraphPin& pin) {
                    return pin.name == "RGB";
                });
                const auto basePin = std::find_if(outputNode.inputs.begin(), outputNode.inputs.end(), [](const GraphPin& pin) {
                    return pin.name == "Base Color";
                });
                CHECK(rgbPin != textureNode.outputs.end() && basePin != outputNode.inputs.end(),
                    "Create graph texture binding test pins");
                MaterialData textureMaterial;
                textureMaterial.useGraph = true;
                textureMaterial.graph.nodes = {outputNode, textureNode};
                textureMaterial.graph.links.push_back({1, textureNode.id, rgbPin->id, outputNode.id, basePin->id});
                shader = cache.GetOrCreateMaterialShader("Materials/texture_cache_test.tmat", textureMaterial,
                    &cacheError, &pending);
                for (int attempt = 0; attempt < 5000 && pending; ++attempt) {
                    Sleep(1);
                    shader = cache.GetOrCreateMaterialShader("Materials/texture_cache_test.tmat", textureMaterial,
                        &cacheError, &pending);
                }
                CHECK(shader != nullptr && !pending && cacheError.empty(),
                    "Texture sampling material compiles in the shader cache");
                cache.BindMaterialShader(materialTestContext, "Materials/texture_cache_test.tmat", shader, textureMaterial);
                ID3D11ShaderResourceView* boundGraphTexture = nullptr;
                materialTestContext->PSGetShaderResources(6, 1, &boundGraphTexture);
                CHECK(boundGraphTexture != nullptr,
                    "Compiled material retains and binds its generated texture binding");
                boundGraphTexture->Release();

                cache.SetMaterialOverride("Materials/cache_test.tmat", gm);
                cache.ClearMaterialOverride("Materials/cache_test.tmat");
                const MaterialData* reloadedMaterial = cache.GetMaterial("Materials/cache_test.tmat");
                CHECK(reloadedMaterial && reloadedMaterial->name == "SavedMaterial" &&
                      reloadedMaterial->useGraph && reloadedMaterial->graph.nodes.size() == gm.graph.nodes.size(),
                    "Closing an override restores the saved material from disk");
                shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", *reloadedMaterial, &cacheError, &pending);
                CHECK(shader == lastGoodShader && cacheError.empty(),
                    "Clearing an editor override retains and reuses the compiled shader");

                MaterialData changedGraph = gm;
                changedGraph.graph.nodes[0].params[0] = 0.35f;
                shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", changedGraph,
                    &cacheError, &pending);
                CHECK(shader == lastGoodShader && pending,
                    "Last valid shader remains active while a changed graph compiles");
                for (int attempt = 0; attempt < 5000 && pending; ++attempt) {
                    Sleep(1);
                    shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", changedGraph,
                        &cacheError, &pending);
                }
                CHECK(shader != nullptr && !pending && cacheError.empty(),
                    "Changed material graph replaces the cached shader after compilation");
                lastGoodShader = shader;

                MaterialData invalidGraph = gm;
                invalidGraph.graph.nodes.erase(std::remove_if(invalidGraph.graph.nodes.begin(), invalidGraph.graph.nodes.end(),
                    [](const GraphNode& node) { return node.type == "MaterialOutput"; }), invalidGraph.graph.nodes.end());
                shader = cache.GetOrCreateMaterialShader("Materials/cache_test.tmat", invalidGraph, &cacheError, &pending);
                CHECK(shader == lastGoodShader && !cacheError.empty(),
                    "Invalid material graph preserves the last known-good shader");
            }
            materialTestContext->Release();
            materialTestDevice->Release();
        }

        // Graph hash changes when the graph changes.
        std::uint64_t h1 = Assets::HashGraphForShader(gm.graph);
        MaterialGraph gm3 = gm.graph;
        GraphNode extra; extra.id = 99; extra.type = "FloatConstant"; gm3.nodes.push_back(extra);
        std::uint64_t h2 = Assets::HashGraphForShader(gm3);
        CHECK(h1 == h2, "Disconnected nodes do not invalidate compiled shader cache");
        MaterialGraph exposedParameterGraph = g;
        exposedParameterGraph.nodes[0].type = "VectorParameter";
        exposedParameterGraph.nodes[0].label = "Tint";
        const std::uint64_t parameterHash = Assets::HashGraphForShader(exposedParameterGraph);
        exposedParameterGraph.nodes[0].params[0] = 0.95f;
        CHECK(Assets::HashGraphForShader(exposedParameterGraph) == parameterHash,
            "Exposed parameter defaults do not change the structural shader cache key");
        CHECK(Assets::GetMaterialOutputDependencies(g).size() == 2, "Dependency walk excludes unused nodes");

        // v3 channels: metallic / AO / emissive textures, material AO, UV transform.
        MaterialData ch;
        ch.metallicTexture = "Textures/metal.png";
        ch.aoTexture = "Textures/ao.png";
        ch.emissiveTexture = "Textures/glow.png";
        ch.ambientOcclusion = 0.42f;
        ch.uvTiling = {2.0f, 3.0f};
        ch.uvOffset = {0.25f, 0.5f};
        std::filesystem::path chPath = tempRoot / "test_channels.tmat";
        CHECK(MaterialIO::Save(chPath, ch, &err), "Save material channels");
        MaterialData ch2;
        CHECK(MaterialIO::Load(chPath, ch2, &err), "Load material channels");
        CHECK(ch2.metallicTexture == ch.metallicTexture && ch2.aoTexture == ch.aoTexture &&
              ch2.emissiveTexture == ch.emissiveTexture, "Round-trip texture channels");
        CHECK(Near(ch2.ambientOcclusion, 0.42f) && Near(ch2.uvTiling.x, 2.0f) && Near(ch2.uvTiling.y, 3.0f) &&
              Near(ch2.uvOffset.x, 0.25f) && Near(ch2.uvOffset.y, 0.5f), "Round-trip AO and UV transform");

        // Legacy format migrations preserve the documented defaults.
        {
            const auto v1Path = tempRoot / "legacy_v1.tmat";
            std::ofstream v1(v1Path, std::ios::trunc);
            v1 << "TRANSDERSAL_MATERIAL 1\nname \"Legacy v1\"\n";
            v1.close();
            MaterialData legacy;
            CHECK(MaterialIO::Load(v1Path, legacy, &err) && legacy.name == "Legacy v1" &&
                  legacy.previewPrimitive == 2 && Near(legacy.roughness, 0.55f),
                "Load legacy v1 material with current defaults");
        }

        // Version 5 predates the preview-geometry field introduced in v6.
        {
            const auto v5Path = tempRoot / "legacy_v5.tmat";
            std::ofstream v5(v5Path, std::ios::trunc);
            v5 << "TRANSDERSAL_MATERIAL 5\nname \"Legacy v5\"\n";
            v5.close();
            MaterialData legacy;
            CHECK(MaterialIO::Load(v5Path, legacy, &err) && legacy.previewPrimitive == 2,
                "Legacy v5 material receives the default preview geometry");
        }

        {
            std::filesystem::path v2Path = tempRoot / "legacy_v2.tmat";
            std::ofstream v2(v2Path, std::ios::trunc);
            v2 << "TRANSDERSAL_MATERIAL 2\n"
               << "name \"Legacy\"\n"
               << "base_color 0.5 0.5 0.5 1\n"
               << "metallic 0.3\n"
               << "roughness 0.4\n"
               << "emissive 0 0 0 0\n"
               << "opacity 1\n"
               << "two_sided 0\n"
               << "shader \"StandardPBR\"\n"
               << "albedo_texture \"\"\n"
               << "normal_texture \"\"\n"
               << "roughness_texture \"\"\n"
               << "use_graph 0\n";
            v2.close();
            MaterialData legacy;
            CHECK(MaterialIO::Load(v2Path, legacy, &err), "Load legacy v2 material");
            CHECK(legacy.name == "Legacy" && Near(legacy.metallic, 0.3f), "Legacy v2 values preserved");
            CHECK(Near(legacy.ambientOcclusion, 1.0f) && Near(legacy.uvTiling.x, 1.0f) &&
                  legacy.metallicTexture.empty(), "Legacy v2 defaults for new fields");
        }

        // Backward compatibility: v3 graph records remain readable after the
        // v4 format added graph and node versions.
        {
            const auto v3Path = tempRoot / "legacy_v3.tmat";
            std::ofstream v3(v3Path, std::ios::trunc);
            v3 << "TRANSDERSAL_MATERIAL 3\n"
               << "name \"Legacy v3\"\n"
               << "use_graph 1\n"
               << "graph_begin\n"
               << "node 1 \"MaterialOutput\" \"Output\" 0 0 0 0 0 0 1 \"\"\n"
               << "pin_in 10 \"Base Color\" 3 0 0.8 0.8 0.8 0 3\n"
               << "graph_end\n";
            v3.close();
            MaterialData legacy;
            CHECK(MaterialIO::Load(v3Path, legacy, &err), "Load legacy v3 material graph");
            CHECK(legacy.graph.nodes.size() == 1 && legacy.graph.nodes[0].version == 1,
                "Legacy v3 graph nodes receive current default version");
        }

        {
            const auto v4Path = tempRoot / "legacy_v4.tmat";
            std::ofstream v4(v4Path, std::ios::trunc);
            v4 << "TRANSDERSAL_MATERIAL 4\n"
               << "name \"Legacy v4\"\n"
               << "use_graph 1\n"
               << "graph_begin\n"
               << "graph_meta 1 \"Transdersal Material Graph 1\"\n"
               << "node 1 1 \"MaterialOutput\" \"Output\" 0 0 0 0 0 0 1 \"\"\n"
               << "pin_in 10 \"Base Color\" 3 0 0.8 0.8 0.8 0 3\n"
               << "graph_end\n";
            v4.close();
            MaterialData legacy;
            CHECK(MaterialIO::Load(v4Path, legacy, &err) && legacy.graph.nodes.size() == 1 &&
                  legacy.graph.nodes[0].version == 1 && legacy.graph.nodes[0].inputs[0].id == 10,
                "Load legacy v4 graph and preserve explicit node versions and pin ids");
        }

        // Unsupported future version is rejected with an error message.
        {
            std::filesystem::path futurePath = tempRoot / "future.tmat";
            std::ofstream f(futurePath, std::ios::trunc);
            f << "TRANSDERSAL_MATERIAL 9\n";
            f.close();
            MaterialData future;
            std::string futureErr;
            CHECK(!MaterialIO::Load(futurePath, future, &futureErr) && !futureErr.empty(),
                "Future .tmat version rejected");
        }

        // Type mismatch on a connection is rejected.
        {
            MaterialGraph bad;
            GraphNode fc; fc.id = 1; fc.type = "FloatConstant";
            // Scalar-to-vector broadcasting is allowed on purpose, so use a
            // texture output against a vector input as the incompatible pair.
            GraphPin fout; fout.id = 10; fout.name = "Texture"; fout.type = GraphPinType::Texture2D;
            fout.isOutput = true; fout.nodeId = 1; fc.outputs.push_back(fout);
            GraphNode outn; outn.id = 2; outn.type = "MaterialOutput";
            GraphPin base; base.id = 20; base.name = "Base Color"; base.type = GraphPinType::Float3;
            base.isOutput = false; base.nodeId = 2; outn.inputs.push_back(base);
            bad.nodes = {fc, outn};
            GraphLink l; l.id = 1; l.outputNodeId = 1; l.outputPinId = 10; l.inputNodeId = 2; l.inputPinId = 20;
            bad.links.push_back(l);
            CHECK(!ValidateGraph(bad).valid, "Type mismatch connection rejected");
        }

        // Two links into the same input pin are rejected.
        {
            MaterialGraph dup = g;
            GraphLink second; second.id = 101; second.outputNodeId = 1; second.outputPinId = 20;
            second.inputNodeId = 2; second.inputPinId = 30;
            dup.links.push_back(second);
            CHECK(!ValidateGraph(dup).valid, "Duplicate input link rejected");
        }

        // Node parameters and texture paths survive a save / load round trip.
        {
            MaterialGraph tg;
            GraphNode tex; tex.id = 7; tex.type = "TextureSample"; tex.label = "Albedo";
            tex.stringParam = "Textures/brick.png";
            GraphPin texOut; texOut.id = 70; texOut.name = "RGBA"; texOut.type = GraphPinType::Float4;
            texOut.isOutput = true; texOut.nodeId = 7; tex.outputs.push_back(texOut);
            GraphNode outn; outn.id = 8; outn.type = "MaterialOutput";
            GraphPin base; base.id = 80; base.name = "Base Color"; base.type = GraphPinType::Float3;
            base.isOutput = false; base.nodeId = 8; outn.inputs.push_back(base);
            tg.nodes = {tex, outn};
            GraphLink l; l.id = 9; l.outputNodeId = 7; l.outputPinId = 70; l.inputNodeId = 8; l.inputPinId = 80;
            tg.links.push_back(l);

            MaterialData tm; tm.useGraph = true; tm.graph = tg;
            std::filesystem::path texPath = tempRoot / "test_texnode.tmat";
            CHECK(MaterialIO::Save(texPath, tm, &err), "Save texture-node material");
            MaterialData tm2;
            CHECK(MaterialIO::Load(texPath, tm2, &err), "Load texture-node material");
            CHECK(tm2.graph.nodes.size() == 2 && tm2.graph.nodes[0].stringParam == "Textures/brick.png",
                "Texture node path preserved");
            CHECK(tm2.graph.nodes[0].id == 7 && tm2.graph.nodes[1].id == 8, "Node ids stable after round trip");

            // Exposed graph parameters survive the save / load round trip.
            MaterialData pm;
            pm.useGraph = true;
            pm.graph = tg;
            GraphExposedParameter ep;
            ep.id = 55; ep.name = "Tint"; ep.type = GraphPinType::Float;
            ep.defaultValue[0] = 0.75f; ep.defaultCount = 1;
            pm.graph.exposedParameters.push_back(ep);
            std::filesystem::path paramPath = tempRoot / "test_param.tmat";
            CHECK(MaterialIO::Save(paramPath, pm, &err), "Save material with exposed parameter");
            MaterialData pm2;
            CHECK(MaterialIO::Load(paramPath, pm2, &err), "Load material with exposed parameter");
            CHECK(pm2.graph.exposedParameters.size() == 1, "Exposed parameter count preserved");
            CHECK(pm2.graph.exposedParameters[0].name == "Tint" && Near(pm2.graph.exposedParameters[0].defaultValue[0], 0.75f),
                "Exposed parameter name and value preserved");

            auto texGen = GenerateMaterialShaderHlsl(tm2.graph);
            CHECK(texGen.hlsl.find("register(t6)") != std::string::npos, "Generated HLSL declares graph texture slot");
            CHECK(texGen.textureBindings.size() == 1 && texGen.textureBindings[0].texturePath == "Textures/brick.png",
                "Generated HLSL reports texture binding");

            // The generated pixel shader must compile with the engine's D3D compiler.
            ID3DBlob* blob = nullptr;
            ID3DBlob* errors = nullptr;
            const HRESULT hr = D3DCompile(texGen.hlsl.c_str(), texGen.hlsl.size(), "material_test", nullptr, nullptr,
                "GraphMeshPS", "ps_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
            if (FAILED(hr) && errors) std::cerr << "    shader error: " << static_cast<const char*>(errors->GetBufferPointer()) << "\n";
            if (errors) errors->Release();
            CHECK(SUCCEEDED(hr) && blob != nullptr, "Generated material HLSL compiles");
            if (blob) blob->Release();
        }

        // Texture Parameter -> Texture Sample uses a stable parameter-node id
        // for per-material overrides, and the sample exposes each channel.
        {
            MaterialGraph pg;
            auto makeNode = [&](const char* typeName, std::uint64_t id) {
                GraphNode node;
                node.id = id;
                node.type = typeName;
                const auto* descriptor = FindNodeType(typeName);
                if (!descriptor) return node;
                node.label = descriptor->label;
                std::uint64_t pinId = id * 100;
                for (const auto& spec : descriptor->inputPins) {
                    GraphPin pin; pin.id = pinId++; pin.nodeId = id; pin.name = spec.first;
                    pin.type = spec.second; pin.isOutput = false;
                    pin.defaultCount = static_cast<int>((std::max)(std::size_t{1}, GraphPinComponentCount(pin.type)));
                    if (typeName == std::string("MaterialOutput") && pin.name == "Base Color")
                        pin.defaultValue[0] = pin.defaultValue[1] = pin.defaultValue[2] = 0.8f;
                    if (typeName == std::string("MaterialOutput") && pin.name == "Roughness") pin.defaultValue[0] = 0.5f;
                    if (typeName == std::string("MaterialOutput") && (pin.name == "Opacity" || pin.name == "Ambient Occlusion")) pin.defaultValue[0] = 1.0f;
                    node.inputs.push_back(pin);
                }
                for (const auto& spec : descriptor->outputPins) {
                    GraphPin pin; pin.id = pinId++; pin.nodeId = id; pin.name = spec.first;
                    pin.type = spec.second; pin.isOutput = true;
                    node.outputs.push_back(pin);
                }
                return node;
            };
            GraphNode outn = makeNode("MaterialOutput", 10);
            GraphNode sample = makeNode("TextureSample", 20);
            GraphNode coords = makeNode("UVCoordinates", 30);
            GraphNode textureParam = makeNode("TextureParameter", 40);
            textureParam.label = "Albedo Map";
            textureParam.stringParam = "Textures/default_albedo.png";
            // Intentionally store nodes out of dependency order to verify that
            // links are reconstructed and generated by stable ids.
            pg.nodes = {outn, sample, coords, textureParam};
            const auto findPin = [](const GraphNode& n, bool output, const char* name) -> std::uint64_t {
                const auto& pins = output ? n.outputs : n.inputs;
                const auto it = std::find_if(pins.begin(), pins.end(), [&](const GraphPin& pin) { return pin.name == name; });
                return it == pins.end() ? 0 : it->id;
            };
            pg.links = {
                {1, 40, findPin(textureParam, true, "Texture"), 20, findPin(sample, false, "Texture")},
                {2, 30, findPin(coords, true, "UV"), 20, findPin(sample, false, "UV")},
                {3, 20, findPin(sample, true, "RGB"), 10, findPin(outn, false, "Base Color")}
            };
            const auto textureParams = CollectExposedParameters(pg);
            CHECK(textureParams.size() == 1 && textureParams[0].type == GraphPinType::Texture2D,
                "Texture Parameter is exposed to material properties");
            const auto paramGen = GenerateMaterialShaderHlsl(pg);
            CHECK(!paramGen.hlsl.empty() && paramGen.textureBindings.size() == 1,
                "Texture Parameter graph generates a shader binding");
            CHECK(paramGen.textureBindings[0].nodeId == 40 &&
                  paramGen.textureBindings[0].texturePath == "Textures/default_albedo.png",
                "Texture binding retains its exposed node id and default path");
            CHECK(paramGen.hlsl.find(".rgb") != std::string::npos && paramGen.hlsl.find(".a;") != std::string::npos,
                "Texture Sample emits RGB and Alpha channels");
        }

        std::cout << "[OK] Material System (.tmat v6 serialization, channels, Material Graph, HLSL generation + compile) passed.\n";
    }

    // ========================================================================
    // TSL (Transdersal Script Language) Tests
    // ========================================================================
    {
        // ---- Lexer Tests ----
        {
            std::string src = R"(
class "Player" {
    public exposed {
        variable health = 100;
        variable speed = 300.0;
    }
    tick {
        Add(10, 20);
    }
}
)";
            auto tokens = Tokenize(src, "Test.tsl");
            CHECK(!tokens.empty(), "Lexer should produce tokens");
            bool hasClass = false;
            for (const auto& t : tokens) {
                if (t.type == TokenType::Class) hasClass = true;
            }
            CHECK(hasClass, "Lexer should find 'class' keyword");
        }

        // ---- Parser Tests ----
        {
            std::string src = R"(
class "Test" {
    public exposed {
        variable x = 42;
    }
}
)";
            auto tokens = Tokenize(src, "Test.tsl");
            Parser parser(std::move(tokens), "Test.tsl");
            std::string parseError;
            auto ast = parser.Parse(&parseError);
            CHECK(ast != nullptr, "Parser should produce AST");
            CHECK(parseError.empty(), "Parser should not error: " + parseError);
        }

        // ---- Semantic Analyzer Tests ----
        {
            std::string src = R"(
class "Test" {
    public exposed {
        variable health = 100;
    }
    tick {
        health = health + 1;
    }
}
)";
            auto tokens = Tokenize(src, "Test.tsl");
            Parser parser(std::move(tokens), "Test.tsl");
            auto ast = parser.Parse();
            CHECK(ast != nullptr, "Parser should produce AST for valid script");

            Diagnostics::DiagnosticCollector collector;
            SemanticAnalyzer analyzer;
            CHECK(analyzer.Analyze(ast.get(), collector), "Semantic analyzer should pass for valid script");
            CHECK(!collector.HasErrors(), "No semantic errors expected");
        }

        // ---- Code Generator Tests ----
        {
            std::string src = R"(
class "Test" {
    public exposed {
        variable x = 42;
    }
    tick {
        Add(10, 20);
    }
}
)";
            auto tokens = Tokenize(src, "Test.tsl");
            Parser parser(std::move(tokens), "Test.tsl");
            auto ast = parser.Parse();
            CHECK(ast != nullptr, "Parser should produce AST");

            CodeGenerator generator;
            auto result = generator.Generate(ast.get());
            CHECK(result.success, "Code generator should succeed: " + result.error);
            CHECK(!result.luaSource.empty(), "Generated Lua should not be empty");
        }

        // ---- Runtime Tests ----
        {
            ScriptingManager sm;
            CHECK(sm.Initialize(), "ScriptingManager should initialize");

            // Test loading a simple script
            std::string scriptPath = "Scripts/TestMaterial.tsl";
            // Create a temporary script file for testing
            std::filesystem::path testScriptPath = "Assets/Scripts/TestMaterial.tsl";
            std::filesystem::create_directories(testScriptPath.parent_path());
            std::ofstream scriptFile(testScriptPath);
            scriptFile << R"(
class "TestMaterial" {
    public exposed {
        variable intensity = 1.0;
    }
    tick {
        Add(1.0, 2.0);
    }
}
)";
            scriptFile.close();

            bool loadOk = sm.LoadScript(testScriptPath);
            CHECK(loadOk, "Script should load successfully");

            int instanceId = sm.CreateInstance(testScriptPath, "TestMaterial");
            CHECK(instanceId != 0, "Script instance should be created");

            ScriptInstance* inst = sm.GetInstance(instanceId);
            CHECK(inst != nullptr, "Instance should be retrievable");
            CHECK(inst->isInitialized, "Instance should be initialized");

            sm.TickAll(0.016f);
            CHECK(!inst->isDestroyed, "Instance should not be destroyed after tick");

            sm.DestroyInstance(instanceId);
            CHECK(inst->isDestroyed, "Instance should be destroyed");

            sm.Shutdown();
        }
    }

    std::cout << "[OK] Transdersal Script Language (TSL) tests passed.\n";

    std::cout << "=== ALL VERIFICATION TESTS PASSED ===\n";
    return 0;
}
