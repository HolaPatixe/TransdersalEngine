#pragma once

#include "Scene.h"
#include "../Core/ModuleApi.h"
#include "../Audio/AudioSubsystem.h"
#include "../AI/NavMesh.h"
#include "../Animation/AnimationPlayer.h"
#include <memory>

namespace Transdersal::Gameplay {
struct RuntimeCameraView {
    bool valid = false;
    Vec3 position{};
    Vec3 forward{0.0f, 0.0f, 1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float fieldOfView = 60.0f;
    float nearClip = 0.05f;
    float farClip = 250.0f;
    EntityId cameraEntity = 0;
};

struct RuntimeRaycastHit {
    bool hit = false;
    EntityId entity = 0;
    Vec3 point{};
    Vec3 normal{};
    float distance = 0.0f;
};

struct PhysicsStats {
    int bodyCount = 0;
    int shapeCount = 0;
    int contactCount = 0;
    float stepMs = 0.0f;
};

class TD_GAMEPLAY_API RuntimeSimulation {
public:
    RuntimeSimulation();
    ~RuntimeSimulation();
    RuntimeSimulation(const RuntimeSimulation&) = delete;
    RuntimeSimulation& operator=(const RuntimeSimulation&) = delete;
    RuntimeSimulation(RuntimeSimulation&&) noexcept;
    RuntimeSimulation& operator=(RuntimeSimulation&&) noexcept;

    void Begin(const Scene& editScene);
    void Step(float deltaSeconds);
    void End();

    bool IsRunning() const noexcept { return running_; }
    Scene& ActiveScene() noexcept { return runtimeScene_; }
    const Scene& ActiveScene() const noexcept { return runtimeScene_; }
    float Gravity() const noexcept { return gravity_; }
    void SetGravity(float gravity) noexcept;
    std::size_t ActiveCollisionCount() const noexcept { return activeCollisions_; }
    std::size_t ActiveTriggerCount() const noexcept { return activeTriggers_; }

    bool ApplyForce(EntityId entity, const Vec3& force);
    bool ApplyImpulse(EntityId entity, const Vec3& impulse);
    bool SetLinearVelocity(EntityId entity, const Vec3& velocity);
    bool SetAngularVelocity(EntityId entity, const Vec3& angularVelocity);
    RuntimeRaycastHit Raycast(const Vec3& origin, const Vec3& direction, float maxDistance) const;
    PhysicsStats GetPhysicsStats() const noexcept;

    // Navigation (recastnavigation) access for the runtime simulation.
    AI::NavMesh& NavSystem() noexcept { return navMesh_; }
    const AI::NavMesh& NavSystem() const noexcept { return navMesh_; }

    // Animation (ozz-animation) access for the runtime simulation.
    Animation::AnimationPlayer& AnimationSystem() noexcept { return animPlayer_; }
    const Animation::AnimationPlayer& AnimationSystem() const noexcept { return animPlayer_; }

    static RuntimeCameraView ResolvePrimaryCamera(const Scene& scene, EntityId preferredEntity = 0);

private:
    void StepFixed(float fixedDt);
    void UpdateAudio(float deltaSeconds);
    void UpdateNavigation(float deltaSeconds);
    void UpdateAnimation(float deltaSeconds);
    void BuildNavMeshFromScene();

    struct PhysicsImpl;

    bool running_ = false;
    float gravity_ = -9.81f;
    float accumulator_ = 0.0f;
    std::size_t activeCollisions_ = 0;
    std::size_t activeTriggers_ = 0;
    Scene runtimeScene_;
    std::unique_ptr<PhysicsImpl> physics_;
    Audio::AudioSubsystem audio_;
    AI::NavMesh navMesh_;
    Animation::AnimationPlayer animPlayer_;
};
}
