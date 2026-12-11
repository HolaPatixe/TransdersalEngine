#pragma once

#include "../Core/Math.h"
#include "../Core/ModuleApi.h"
#include "../Core/Types.h"
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Gameplay {
enum class PrimitiveType : std::uint8_t { Plane, Cube, Sphere, Cylinder };
enum class LightType : std::uint8_t { Directional, Point, Spot, Rect };
enum class ComponentType : std::uint8_t { StaticMesh, Light, Camera, BoxCollider, SphereCollider, RigidBody, AudioSource, AudioListener, NavMeshAgent, AnimationPlayer, ScriptInstance };

struct TransformComponent {
    Vec3 location{};
    Vec3 rotation{}; // Euler angles in degrees (Pitch X, Yaw Y, Roll Z).
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

struct Component {
    ComponentType type = ComponentType::StaticMesh;
    PrimitiveType primitive = PrimitiveType::Cube;
    LightType lightType = LightType::Point;
    Vec3 color{1.0f, 1.0f, 1.0f};
    Vec3 size{1.0f, 1.0f, 1.0f};
    Vec3 offset{0.0f, 0.0f, 0.0f};
    Vec2 rectSize{1.0f, 1.0f};
    float intensity = 1.0f;
    float range = 10.0f;
    float spotInnerAngle = 20.0f;
    float spotOuterAngle = 35.0f;
    float fieldOfView = 60.0f;
    float nearClip = 0.05f;
    float farClip = 250.0f;
    float mass = 1.0f;
    float linearDamping = 0.05f;
    float angularDamping = 0.05f;
    float restitution = 0.2f;
    float friction = 0.5f;
    bool enabled = true;
    bool castShadows = true;
    bool isPrimary = false;
    bool isTrigger = false;
    bool useGravity = true;
    bool isKinematic = false;
    bool isBullet = false;
    std::string meshAsset;
    std::string materialAsset;
    std::string audioClip;
    float audioVolume = 1.0f;
    float audioPitch = 1.0f;
    bool audioLooping = false;
    bool audioPlaying = false;
    float navRadius = 0.5f;
    float navHeight = 1.8f;
    float navMaxSpeed = 5.0f;
    bool navAvoidObstacles = true;
    bool navHasTarget = false;
    Vec3 navTargetPosition{};
    float animPlayRate = 1.0f;
    bool animLooping = false;
    bool animPlaying = false;
    float animCurrentTime = 0.0f;
    float animClipDuration = 5.0f;
    float animBlendWeight = 1.0f;
    std::string animClipPath;
    std::string animCurrentState;
    std::string scriptAsset;
    int scriptInstanceId = 0;
    bool scriptEnabled = false;
};

struct Entity {
    EntityId id = 0;
    EntityId parentId = 0;
    bool visible = true;
    std::string name;
    TransformComponent transform;
    std::vector<Component> components;

    Component* FindComponent(ComponentType type) noexcept {
        for (auto& c : components) if (c.type == type) return &c;
        return nullptr;
    }
    const Component* FindComponent(ComponentType type) const noexcept {
        for (const auto& c : components) if (c.type == type) return &c;
        return nullptr;
    }
};

struct FogSettings {
    bool enabled = true;
    float density = 0.012f;
    Vec3 color{0.12f, 0.18f, 0.20f};
};

class TD_GAMEPLAY_API Scene {
public:
    std::string name = "Startup";
    std::vector<Entity> entities;
    EntityId nextEntityId = 1;
    bool skyEnabled = true;
    FogSettings fog;
    std::vector<std::string> preservedRecords;

    Entity& CreateEntity(std::string name, EntityId parentId = 0);
    bool DestroyEntity(EntityId id);
    EntityId DuplicateEntity(EntityId id);
    bool RenameEntity(EntityId id, const std::string& newName);
    bool ReparentEntity(EntityId id, EntityId newParentId);
    bool ReparentEntity(EntityId id, EntityId newParentId, bool preserveWorldTransform);
    bool IsDescendantOf(EntityId id, EntityId potentialAncestor) const noexcept;
    bool IsEffectivelyVisible(EntityId id) const noexcept;

    Entity* Find(EntityId id) noexcept;
    const Entity* Find(EntityId id) const noexcept;
    bool AddComponent(EntityId id, const Component& component);
    bool RemoveComponent(EntityId id, ComponentType type);

    Math::Mat4 ComputeLocalMatrix(EntityId id) const noexcept;
    Math::Mat4 ComputeWorldMatrix(EntityId id) const noexcept;
    Vec3 ComputeWorldLocation(EntityId id) const noexcept;
    Vec3 ComputeWorldForward(EntityId id) const noexcept;
};

TD_GAMEPLAY_API Scene CreateStarterScene();

class TD_GAMEPLAY_API SceneIO {
public:
    static bool Save(const std::filesystem::path& path, const Scene& scene, std::string* error = nullptr);
    static bool Load(const std::filesystem::path& path, Scene& scene, std::string* error = nullptr);
};
}
