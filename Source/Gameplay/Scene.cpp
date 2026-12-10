#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace Transdersal::Gameplay {
namespace {
bool Fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool Finite(const Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool Finite2(const Vec2& value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

const char* PrimitiveName(PrimitiveType type) {
    switch (type) {
    case PrimitiveType::Plane: return "plane";
    case PrimitiveType::Cube: return "cube";
    case PrimitiveType::Sphere: return "sphere";
    case PrimitiveType::Cylinder: return "cylinder";
    }
    return "cube";
}

bool ParsePrimitive(const std::string& value, PrimitiveType& type) {
    if (value == "plane") type = PrimitiveType::Plane;
    else if (value == "cube") type = PrimitiveType::Cube;
    else if (value == "sphere") type = PrimitiveType::Sphere;
    else if (value == "cylinder") type = PrimitiveType::Cylinder;
    else return false;
    return true;
}

const char* LightName(LightType type) {
    switch (type) {
    case LightType::Directional: return "directional";
    case LightType::Point: return "point";
    case LightType::Spot: return "spot";
    case LightType::Rect: return "rect";
    }
    return "point";
}

bool ParseLight(const std::string& value, LightType& type) {
    if (value == "directional") type = LightType::Directional;
    else if (value == "point") type = LightType::Point;
    else if (value == "spot") type = LightType::Spot;
    else if (value == "rect") type = LightType::Rect;
    else return false;
    return true;
}

const char* ComponentName(ComponentType type) {
    switch (type) {
    case ComponentType::StaticMesh: return "mesh";
    case ComponentType::Light: return "light";
    case ComponentType::Camera: return "camera";
    case ComponentType::BoxCollider: return "box_collider";
    case ComponentType::SphereCollider: return "sphere_collider";
    case ComponentType::RigidBody: return "rigid_body";
    }
    return "unknown";
}

Entity* FindIn(Scene& scene, EntityId id) {
    for (auto& entity : scene.entities) if (entity.id == id) return &entity;
    return nullptr;
}

std::string MakeUniqueDuplicateName(const Scene& scene, const std::string& baseName) {
    auto exists = [&](const std::string& candidate) {
        for (const auto& e : scene.entities) if (e.name == candidate) return true;
        return false;
    };
    std::string candidate = baseName + " Copy";
    if (!exists(candidate)) return candidate;
    for (int i = 2; i < 10000; ++i) {
        candidate = baseName + " Copy " + std::to_string(i);
        if (!exists(candidate)) return candidate;
    }
    return baseName + " Copy";
}
}

Entity& Scene::CreateEntity(std::string entityName, EntityId parentId) {
    Entity entity;
    entity.id = nextEntityId++;
    entity.parentId = (parentId != 0 && Find(parentId) != nullptr) ? parentId : 0;
    entity.visible = true;
    entity.name = std::move(entityName);
    entities.push_back(std::move(entity));
    return entities.back();
}

bool Scene::DestroyEntity(EntityId id) {
    if (!Find(id)) return false;
    std::unordered_set<EntityId> toRemove;
    toRemove.insert(id);
    bool added = true;
    while (added) {
        added = false;
        for (const auto& e : entities) {
            if (e.parentId != 0 && toRemove.count(e.parentId) && !toRemove.count(e.id)) {
                toRemove.insert(e.id);
                added = true;
            }
        }
    }
    entities.erase(std::remove_if(entities.begin(), entities.end(), [&](const Entity& e) {
        return toRemove.count(e.id) > 0;
    }), entities.end());
    return true;
}

EntityId Scene::DuplicateEntity(EntityId id) {
    const Entity* original = Find(id);
    if (!original) return 0;

    // Collect subtree in scene order so parents are cloned cleanly.
    std::vector<Entity> subtree;
    std::unordered_set<EntityId> subtreeIds;
    subtreeIds.insert(id);
    bool added = true;
    while (added) {
        added = false;
        for (const auto& e : entities) {
            if (e.parentId != 0 && subtreeIds.count(e.parentId) && !subtreeIds.count(e.id)) {
                subtreeIds.insert(e.id);
                added = true;
            }
        }
    }
    for (const auto& e : entities) {
        if (subtreeIds.count(e.id)) subtree.push_back(e);
    }

    std::unordered_map<EntityId, EntityId> idMap;
    for (const auto& src : subtree) {
        idMap[src.id] = nextEntityId++;
    }
    const EntityId rootNewId = idMap[id];
    for (const auto& src : subtree) {
        Entity copy = src;
        copy.id = idMap[src.id];
        if (src.id == id) {
            copy.name = MakeUniqueDuplicateName(*this, src.name);
            copy.transform.location.x += 0.5f;
        } else {
            auto parentIt = idMap.find(src.parentId);
            copy.parentId = (parentIt != idMap.end()) ? parentIt->second : src.parentId;
        }
        entities.push_back(std::move(copy));
    }
    return rootNewId;
}

bool Scene::RenameEntity(EntityId id, const std::string& newName) {
    Entity* entity = Find(id);
    if (!entity || newName.empty()) return false;
    entity->name = newName;
    return true;
}

bool Scene::IsDescendantOf(EntityId id, EntityId potentialAncestor) const noexcept {
    if (id == 0 || potentialAncestor == 0) return false;
    EntityId current = id;
    std::size_t guard = 0;
    while (current != 0 && guard++ < entities.size()) {
        if (current == potentialAncestor) return true;
        const Entity* e = Find(current);
        if (!e) break;
        current = e->parentId;
    }
    return false;
}

bool Scene::IsEffectivelyVisible(EntityId id) const noexcept {
    EntityId current = id;
    std::size_t guard = 0;
    while (current != 0 && guard++ < entities.size()) {
        const Entity* e = Find(current);
        if (!e || !e->visible) return false;
        current = e->parentId;
    }
    return true;
}

bool Scene::ReparentEntity(EntityId id, EntityId newParentId) {
    return ReparentEntity(id, newParentId, false);
}

bool Scene::ReparentEntity(EntityId id, EntityId newParentId, bool preserveWorldTransform) {
    Entity* entity = Find(id);
    if (!entity) return false;
    if (newParentId == id) return false;
    if (newParentId != 0) {
        if (!Find(newParentId)) return false;
        if (IsDescendantOf(newParentId, id)) return false;
    }
    if (preserveWorldTransform && entity->parentId != newParentId) {
        const Math::Mat4 worldMat = ComputeWorldMatrix(id);
        if (newParentId == 0) {
            Math::Mat4::DecomposeTRS(worldMat, entity->transform.location, entity->transform.rotation, entity->transform.scale);
        } else {
            const Math::Mat4 parentWorld = ComputeWorldMatrix(newParentId);
            Math::Mat4 invParent{};
            if (Math::Mat4::Inverse(parentWorld, invParent)) {
                const Math::Mat4 localMat = Math::Mat4::Multiply(worldMat, invParent);
                Math::Mat4::DecomposeTRS(localMat, entity->transform.location, entity->transform.rotation, entity->transform.scale);
            }
        }
    }
    entity->parentId = newParentId;
    return true;
}

Entity* Scene::Find(EntityId id) noexcept { return FindIn(*this, id); }
const Entity* Scene::Find(EntityId id) const noexcept {
    for (const auto& entity : entities) if (entity.id == id) return &entity;
    return nullptr;
}

bool Scene::AddComponent(EntityId id, const Component& component) {
    Entity* entity = Find(id);
    if (!entity) return false;
    for (const auto& existing : entity->components) if (existing.type == component.type) return false;
    entity->components.push_back(component);
    return true;
}

bool Scene::RemoveComponent(EntityId id, ComponentType type) {
    Entity* entity = Find(id);
    if (!entity) return false;
    const auto before = entity->components.size();
    entity->components.erase(std::remove_if(entity->components.begin(), entity->components.end(), [&](const Component& c) {
        return c.type == type;
    }), entity->components.end());
    return entity->components.size() != before;
}

Math::Mat4 Scene::ComputeLocalMatrix(EntityId id) const noexcept {
    const Entity* entity = Find(id);
    if (!entity) return Math::Mat4::Identity();
    return Math::Mat4::TRS(entity->transform.location, entity->transform.rotation, entity->transform.scale);
}

Math::Mat4 Scene::ComputeWorldMatrix(EntityId id) const noexcept {
    const Entity* entity = Find(id);
    if (!entity) return Math::Mat4::Identity();
    Math::Mat4 result = Math::Mat4::TRS(entity->transform.location, entity->transform.rotation, entity->transform.scale);
    EntityId parent = entity->parentId;
    std::size_t depth = 0;
    while (parent != 0 && depth++ < entities.size()) {
        const Entity* parentEntity = Find(parent);
        if (!parentEntity) break;
        const Math::Mat4 parentLocal = Math::Mat4::TRS(
            parentEntity->transform.location, parentEntity->transform.rotation, parentEntity->transform.scale);
        result = Math::Mat4::Multiply(result, parentLocal);
        parent = parentEntity->parentId;
    }
    return result;
}

Vec3 Scene::ComputeWorldLocation(EntityId id) const noexcept {
    const Math::Mat4 world = ComputeWorldMatrix(id);
    return {world.m[3][0], world.m[3][1], world.m[3][2]};
}

Vec3 Scene::ComputeWorldForward(EntityId id) const noexcept {
    const Math::Mat4 world = ComputeWorldMatrix(id);
    // Local +Z is forward in DirectX left-handed coordinates.
    return Math::Normalize(world.TransformDirection({0.0f, 0.0f, 1.0f}), {0.0f, 0.0f, 1.0f});
}

Scene CreateStarterScene() {
    Scene scene;
    scene.name = "Startup";
    Entity& floor = scene.CreateEntity("Ground");
    floor.transform.location = {0.0f, -0.025f, 0.0f};
    floor.transform.scale = {20.0f, 1.0f, 20.0f};
    Component mesh;
    mesh.type = ComponentType::StaticMesh;
    mesh.primitive = PrimitiveType::Plane;
    mesh.color = {0.20f, 0.25f, 0.23f};
    floor.components.push_back(mesh);

    Component floorCol;
    floorCol.type = ComponentType::BoxCollider;
    floorCol.size = {20.0f, 0.1f, 20.0f};
    floorCol.offset = {0.0f, -0.05f, 0.0f};
    floor.components.push_back(floorCol);

    Entity& sun = scene.CreateEntity("Directional Light");
    sun.transform.location = {0.0f, 5.0f, 0.0f};
    sun.transform.rotation = {42.0f, -35.0f, 0.0f};
    Component light;
    light.type = ComponentType::Light;
    light.lightType = LightType::Directional;
    light.color = {1.0f, 0.91f, 0.76f};
    light.intensity = 2.5f;
    light.range = 30.0f;
    light.castShadows = true;
    sun.components.push_back(light);
    return scene;
}

std::string SanitizeText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c != '\r' && c != '\n') out.push_back(c);
    }
    return out;
}

bool SceneIO::Save(const std::filesystem::path& path, const Scene& scene, std::string* error) {
    std::filesystem::path tempPath = path;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::trunc);
        output.imbue(std::locale::classic());
        if (!output) return Fail(error, "Could not create the scene file: "+path.string());
        output << std::setprecision(9) << "TRANSDERSAL_SCENE 4\n"
               << "name " << std::quoted(SanitizeText(scene.name)) << '\n';
        output << "sky " << (scene.skyEnabled ? 1 : 0) << '\n';
        output << "fog " << (scene.fog.enabled ? 1 : 0) << ' ' << scene.fog.density << ' '
               << scene.fog.color.x << ' ' << scene.fog.color.y << ' ' << scene.fog.color.z << '\n';
        for (const auto& entity : scene.entities) {
            if (!entity.id || !Finite(entity.transform.location) || !Finite(entity.transform.rotation) || !Finite(entity.transform.scale))
                return Fail(error, "The scene contains an invalid entity or transform.");
            output << "entity " << entity.id << ' ' << entity.parentId << ' ' << (entity.visible ? 1 : 0)
                   << ' ' << std::quoted(SanitizeText(entity.name)) << '\n';
            const auto& t = entity.transform;
            output << "transform " << entity.id << ' '
                   << t.location.x << ' ' << t.location.y << ' ' << t.location.z << ' '
                   << t.rotation.x << ' ' << t.rotation.y << ' ' << t.rotation.z << ' '
                   << t.scale.x << ' ' << t.scale.y << ' ' << t.scale.z << '\n';
            for (const auto& component : entity.components) {
                switch (component.type) {
                case ComponentType::StaticMesh:
                    output << "mesh " << entity.id << ' ' << PrimitiveName(component.primitive) << ' '
                           << component.color.x << ' ' << component.color.y << ' ' << component.color.z << ' '
                           << std::quoted(SanitizeText(component.meshAsset)) << ' '
                           << std::quoted(SanitizeText(component.materialAsset)) << '\n';
                    break;
                case ComponentType::Light:
                    output << "light " << entity.id << ' ' << LightName(component.lightType) << ' '
                           << component.color.x << ' ' << component.color.y << ' ' << component.color.z << ' '
                           << component.intensity << ' ' << component.range << ' ' << (component.enabled ? 1 : 0) << ' '
                           << (component.castShadows ? 1 : 0) << ' ' << component.spotInnerAngle << ' '
                           << component.spotOuterAngle << ' ' << component.rectSize.x << ' ' << component.rectSize.y << '\n';
                    break;
                case ComponentType::Camera:
                    output << "camera " << entity.id << ' ' << component.fieldOfView << ' '
                           << component.nearClip << ' ' << component.farClip << ' ' << (component.isPrimary ? 1 : 0) << '\n';
                    break;
                case ComponentType::BoxCollider:
                case ComponentType::SphereCollider:
                    output << ComponentName(component.type) << ' ' << entity.id << ' '
                           << component.size.x << ' ' << component.size.y << ' ' << component.size.z << ' '
                           << component.offset.x << ' ' << component.offset.y << ' ' << component.offset.z << ' '
                           << (component.isTrigger ? 1 : 0) << '\n';
                    break;
                case ComponentType::RigidBody:
                    output << "rigid_body " << entity.id << ' ' << (component.enabled ? 1 : 0) << ' '
                           << component.mass << ' ' << (component.useGravity ? 1 : 0) << ' '
                           << (component.isKinematic ? 1 : 0) << ' ' << component.linearDamping << ' '
                           << component.restitution << ' ' << component.friction << ' '
                           << component.angularDamping << ' ' << (component.isBullet ? 1 : 0) << '\n';
                    break;
                }
            }
        }
        for (const auto& record : scene.preservedRecords) {
            if (!record.empty()) output << record << '\n';
        }
        output.flush();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Could not write the scene file: " + path.string());
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tempPath, path, ec);
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Could not finalize the scene file: " + path.string());
        }
    }
    if (error) error->clear();
    return true;
}

bool SceneIO::Load(const std::filesystem::path& path, Scene& scene, std::string* error) {
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    if (!input) return Fail(error, "Could not open the scene file: " + path.string());
    std::string line;
    if (!std::getline(input, line)) return Fail(error, "The scene file is empty.");
    if (!line.empty() && line.back() == '\r') line.pop_back();

    if (line == "TRANSDERSAL_SCENE 1") {
        Scene legacy;
        bool hasEmptyEntityList = false;
        while (std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("name=", 0) == 0) legacy.name = line.substr(5);
            else if (line.rfind("entities=", 0) == 0) {
                if (line != "entities=0") return Fail(error, "Legacy scene contains entities in an unsupported format.");
                hasEmptyEntityList = true;
            }
        }
        if (!hasEmptyEntityList) return Fail(error, "Legacy scene has no entity count.");
        Scene migrated = CreateStarterScene();
        migrated.name = legacy.name;
        scene = std::move(migrated);
        if (error) error->clear();
        return true;
    }

    int version = 0;
    if (line == "TRANSDERSAL_SCENE 2") version = 2;
    else if (line == "TRANSDERSAL_SCENE 3") version = 3;
    else if (line == "TRANSDERSAL_SCENE 4") version = 4;
    else return Fail(error, "Invalid or unsupported .tscene header.");

    Scene loaded;
    std::unordered_set<EntityId> entityIds;
    std::size_t lineNumber = 1;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') {
            loaded.preservedRecords.push_back(line);
            continue;
        }
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string kind;
        row >> kind;
        if (kind == "name") {
            if (!(row >> std::quoted(loaded.name))) return Fail(error, "Invalid scene name at line " + std::to_string(lineNumber));
            continue;
        }
        if (kind == "sky") {
            if (!(row >> loaded.skyEnabled)) return Fail(error, "Invalid sky settings at line " + std::to_string(lineNumber));
            continue;
        }
        if (kind == "fog") {
            if (!(row >> loaded.fog.enabled >> loaded.fog.density >> loaded.fog.color.x >> loaded.fog.color.y >> loaded.fog.color.z)
                || !std::isfinite(loaded.fog.density) || loaded.fog.density < 0.0f || !Finite(loaded.fog.color))
                return Fail(error, "Invalid fog settings at line " + std::to_string(lineNumber));
            continue;
        }
        EntityId id = 0;
        if (kind == "entity") {
            Entity entity;
            if (version >= 4) {
                int vis = 1;
                if (!(row >> id >> entity.parentId >> vis >> std::quoted(entity.name)) || !id || !entityIds.insert(id).second)
                    return Fail(error, "Invalid or duplicate entity at line " + std::to_string(lineNumber));
                entity.visible = vis != 0;
            } else {
                if (!(row >> id >> std::quoted(entity.name)) || !id || !entityIds.insert(id).second)
                    return Fail(error, "Invalid or duplicate entity at line " + std::to_string(lineNumber));
            }
            entity.id = id;
            loaded.entities.push_back(std::move(entity));
            loaded.nextEntityId = (std::max)(loaded.nextEntityId, id + 1);
            continue;
        }

        if (!(row >> id)) return Fail(error, "Invalid component owner at line " + std::to_string(lineNumber));
        Entity* entity = FindIn(loaded, id);
        if (!entity) {
            if (version >= 4 && kind != "transform" && kind != "mesh" && kind != "light" && kind != "camera"
                && kind != "box_collider" && kind != "sphere_collider" && kind != "rigid_body") {
                loaded.preservedRecords.push_back(line);
                continue;
            }
            return Fail(error, "Component refers to a missing entity at line " + std::to_string(lineNumber));
        }

        Component component;
        if (kind == "transform") {
            auto& t = entity->transform;
            if (!(row >> t.location.x >> t.location.y >> t.location.z >> t.rotation.x >> t.rotation.y >> t.rotation.z
                >> t.scale.x >> t.scale.y >> t.scale.z) || !Finite(t.location) || !Finite(t.rotation) || !Finite(t.scale))
                return Fail(error, "Invalid transform at line " + std::to_string(lineNumber));
            continue;
        }
        if (kind == "mesh") {
            std::string primitive;
            component.type = ComponentType::StaticMesh;
            if (!(row >> primitive) || !ParsePrimitive(primitive, component.primitive))
                return Fail(error, "Invalid mesh component at line " + std::to_string(lineNumber));
            if (version >= 4) {
                if (!(row >> component.color.x >> component.color.y >> component.color.z) || !Finite(component.color))
                    return Fail(error, "Invalid mesh color at line " + std::to_string(lineNumber));
                if (!(row >> std::quoted(component.meshAsset) >> std::quoted(component.materialAsset))) {
                    // Tolerate optional trailing asset fields if missing in early v4 drafts
                    row.clear();
                }
            }
        } else if (kind == "light") {
            std::string lightType;
            component.type = ComponentType::Light;
            if (!(row >> lightType) || !ParseLight(lightType, component.lightType)
                || !(row >> component.color.x >> component.color.y >> component.color.z >> component.intensity >> component.range >> component.enabled)
                || !Finite(component.color) || !std::isfinite(component.intensity) || !std::isfinite(component.range))
                return Fail(error, "Invalid light component at line " + std::to_string(lineNumber));
            if (version >= 4) {
                int shadows = 1;
                if (row >> shadows >> component.spotInnerAngle >> component.spotOuterAngle >> component.rectSize.x >> component.rectSize.y) {
                    component.castShadows = shadows != 0;
                    if (!std::isfinite(component.spotInnerAngle) || !std::isfinite(component.spotOuterAngle) || !Finite2(component.rectSize))
                        return Fail(error, "Invalid extended light parameters at line " + std::to_string(lineNumber));
                }
            }
        } else if (kind == "camera") {
            component.type = ComponentType::Camera;
            if (!(row >> component.fieldOfView) || !std::isfinite(component.fieldOfView))
                return Fail(error, "Invalid camera component at line " + std::to_string(lineNumber));
            if (version >= 4) {
                int primary = 0;
                if (row >> component.nearClip >> component.farClip >> primary) {
                    component.isPrimary = primary != 0;
                    if (!std::isfinite(component.nearClip) || !std::isfinite(component.farClip))
                        return Fail(error, "Invalid extended camera parameters at line " + std::to_string(lineNumber));
                }
            }
        } else if (kind == "box_collider" || kind == "sphere_collider") {
            component.type = kind == "box_collider" ? ComponentType::BoxCollider : ComponentType::SphereCollider;
            if (!(row >> component.size.x >> component.size.y >> component.size.z) || !Finite(component.size))
                return Fail(error, "Invalid collider at line " + std::to_string(lineNumber));
            if (version >= 4) {
                int trigger = 0;
                if (row >> component.offset.x >> component.offset.y >> component.offset.z >> trigger) {
                    component.isTrigger = trigger != 0;
                    if (!Finite(component.offset))
                        return Fail(error, "Invalid collider offset at line " + std::to_string(lineNumber));
                }
            }
        } else if (kind == "rigid_body") {
            component.type = ComponentType::RigidBody;
            if (!(row >> component.enabled))
                return Fail(error, "Invalid rigid body at line " + std::to_string(lineNumber));
            if (version >= 4) {
                int grav = 1, kin = 0;
                if (row >> component.mass >> grav >> kin >> component.linearDamping >> component.restitution) {
                    component.useGravity = grav != 0;
                    component.isKinematic = kin != 0;
                    if (!std::isfinite(component.mass) || !std::isfinite(component.linearDamping) || !std::isfinite(component.restitution))
                        return Fail(error, "Invalid extended rigid body parameters at line " + std::to_string(lineNumber));
                    float friction = component.friction;
                    float angDamping = component.angularDamping;
                    int bullet = 0;
                    if (row >> friction >> angDamping >> bullet) {
                        if (!std::isfinite(friction) || !std::isfinite(angDamping))
                            return Fail(error, "Invalid extended rigid body Box3D parameters at line " + std::to_string(lineNumber));
                        component.friction = friction;
                        component.angularDamping = angDamping;
                        component.isBullet = bullet != 0;
                    }
                }
            }
        } else {
            if (version >= 4) {
                loaded.preservedRecords.push_back(line);
                continue;
            }
            return Fail(error, "Unknown scene record at line " + std::to_string(lineNumber));
        }

        for (const auto& existing : entity->components) {
            if (existing.type == component.type)
                return Fail(error, "Duplicate component at line " + std::to_string(lineNumber));
        }
        entity->components.push_back(std::move(component));
    }

    if (!input.eof() && input.fail()) return Fail(error, "Could not read the scene file.");

    // Validate hierarchy parent references and ensure no cycles.
    for (auto& e : loaded.entities) {
        if (e.parentId != 0) {
            if (e.parentId == e.id || !FindIn(loaded, e.parentId)) {
                return Fail(error, "Invalid parent entity reference for entity " + std::to_string(e.id));
            }
        }
    }
    for (const auto& e : loaded.entities) {
        if (e.parentId != 0 && loaded.IsDescendantOf(e.parentId, e.id)) {
            return Fail(error, "Circular parent-child hierarchy detected in scene.");
        }
    }

    scene = std::move(loaded);
    if (error) error->clear();
    return true;
}
}
