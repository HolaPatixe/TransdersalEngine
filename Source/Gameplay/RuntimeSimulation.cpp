#include "RuntimeSimulation.h"

#include <box3d/box3d.h>
#include <box3d/collision.h>
#include <box3d/math_functions.h>

#include "../Core/CoreApi.h"
#include "../Core/Log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Transdersal::Gameplay {
namespace {
constexpr float kFixedStep = 1.0f / 120.0f;
constexpr int kMaxSubSteps = 4;
constexpr int kBox3DSubStepCount = 4;
constexpr float kPi = 3.14159265358979323846f;

b3Vec3 ToB3(const Vec3& v) noexcept {
    return {v.x, v.y, v.z};
}

Vec3 FromB3(const b3Vec3& v) noexcept {
    return {v.x, v.y, v.z};
}

uint64_t ShapeKey(b3ShapeId id) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(id.index1)) << 32) |
           (static_cast<uint64_t>(id.world0) << 16) |
           static_cast<uint64_t>(id.generation);
}

b3Transform MatrixToB3Transform(const Math::Mat4& worldMat, Vec3& outAbsScale) noexcept {
    Vec3 loc{}, rotDeg{}, scale{};
    Math::Mat4::DecomposeTRS(worldMat, loc, rotDeg, scale);
    outAbsScale = {
        (std::max)(0.01f, std::abs(scale.x)),
        (std::max)(0.01f, std::abs(scale.y)),
        (std::max)(0.01f, std::abs(scale.z))
    };

    const Math::Mat4 rotMat = Math::Mat4::RotationRollPitchYaw(
        Math::ToRadians(rotDeg.x),
        Math::ToRadians(rotDeg.y),
        Math::ToRadians(rotDeg.z));

    b3Matrix3 m{};
    m.cx = {rotMat.m[0][0], rotMat.m[0][1], rotMat.m[0][2]};
    m.cy = {rotMat.m[1][0], rotMat.m[1][1], rotMat.m[1][2]};
    m.cz = {rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2]};

    b3Transform xf{};
    xf.p = ToB3(loc);
    xf.q = b3NormalizeQuat(b3MakeQuatFromMatrix(&m));
    return xf;
}

Math::Mat4 B3TransformToWorldMatrix(const b3Transform& xf, const Vec3& absScale) noexcept {
    const b3Vec3 rx = b3RotateVector(xf.q, {1.0f, 0.0f, 0.0f});
    const b3Vec3 ry = b3RotateVector(xf.q, {0.0f, 1.0f, 0.0f});
    const b3Vec3 rz = b3RotateVector(xf.q, {0.0f, 0.0f, 1.0f});

    Math::Mat4 world{};
    world.m[0][0] = rx.x * absScale.x;
    world.m[0][1] = rx.y * absScale.x;
    world.m[0][2] = rx.z * absScale.x;

    world.m[1][0] = ry.x * absScale.y;
    world.m[1][1] = ry.y * absScale.y;
    world.m[1][2] = ry.z * absScale.y;

    world.m[2][0] = rz.x * absScale.z;
    world.m[2][1] = rz.y * absScale.z;
    world.m[2][2] = rz.z * absScale.z;

    world.m[3][0] = xf.p.x;
    world.m[3][1] = xf.p.y;
    world.m[3][2] = xf.p.z;
    return world;
}

void ApplyWorldTransformToEntity(Scene& scene, Entity& entity, const b3Transform& xf, const Vec3& absScale) noexcept {
    const Math::Mat4 worldMat = B3TransformToWorldMatrix(xf, absScale);
    if (entity.parentId == 0) {
        Math::Mat4::DecomposeTRS(worldMat, entity.transform.location, entity.transform.rotation, entity.transform.scale);
        return;
    }

    const Math::Mat4 parentWorld = scene.ComputeWorldMatrix(entity.parentId);
    Math::Mat4 invParent{};
    if (Math::Mat4::Inverse(parentWorld, invParent)) {
        const Math::Mat4 localMat = Math::Mat4::Multiply(worldMat, invParent);
        Math::Mat4::DecomposeTRS(localMat, entity.transform.location, entity.transform.rotation, entity.transform.scale);
    } else {
        Math::Mat4::DecomposeTRS(worldMat, entity.transform.location, entity.transform.rotation, entity.transform.scale);
    }
}

struct BodyBinding {
    EntityId entityId = 0;
    b3BodyId bodyId = b3_nullBodyId;
    Vec3 absScale{1.0f, 1.0f, 1.0f};
    bool isDynamic = false;
    bool isKinematic = false;
};
} // namespace

struct RuntimeSimulation::PhysicsImpl {
    b3WorldId worldId = b3_nullWorldId;
    std::vector<BodyBinding> bindings;
    std::unordered_map<EntityId, std::size_t> entityToBinding;
    std::deque<b3BoxHull> ownedBoxHulls;
    std::vector<std::pair<uint64_t, uint64_t>> activeSensorPairs;

    void Destroy() noexcept {
        if (b3World_IsValid(worldId)) {
            b3DestroyWorld(worldId);
        }
        worldId = b3_nullWorldId;
        bindings.clear();
        entityToBinding.clear();
        ownedBoxHulls.clear();
        activeSensorPairs.clear();
    }

    b3BodyId FindBody(EntityId entity) const noexcept {
        const auto it = entityToBinding.find(entity);
        if (it == entityToBinding.end()) return b3_nullBodyId;
        return bindings[it->second].bodyId;
    }
};

RuntimeSimulation::RuntimeSimulation() = default;

RuntimeSimulation::~RuntimeSimulation() {
    End();
}

RuntimeSimulation::RuntimeSimulation(RuntimeSimulation&&) noexcept = default;
RuntimeSimulation& RuntimeSimulation::operator=(RuntimeSimulation&&) noexcept = default;

void RuntimeSimulation::SetGravity(float gravity) noexcept {
    gravity_ = gravity;
    if (running_ && physics_ && b3World_IsValid(physics_->worldId)) {
        b3World_SetGravity(physics_->worldId, {0.0f, gravity_, 0.0f});
    }
}

void RuntimeSimulation::Begin(const Scene& editScene) {
    End();
    runtimeScene_ = editScene;
    accumulator_ = 0.0f;
    activeCollisions_ = 0;
    activeTriggers_ = 0;
    running_ = true;

    physics_ = std::make_unique<PhysicsImpl>();

    b3WorldDef worldDef = b3DefaultWorldDef();
    worldDef.gravity = {0.0f, gravity_, 0.0f};
    worldDef.enableSleep = true;
    worldDef.enableContinuous = true;
    physics_->worldId = b3CreateWorld(&worldDef);

    // Initialize audio subsystem.
    std::string audioError;
    if (!audio_.Init(&audioError)) {
        Transdersal::Core::Log::Warning("Audio", "Could not initialize audio subsystem: " + audioError);
    }

    for (const auto& entity : runtimeScene_.entities) {
        if (!runtimeScene_.IsEffectivelyVisible(entity.id)) continue;

        const auto* rb = entity.FindComponent(ComponentType::RigidBody);
        const auto* box = entity.FindComponent(ComponentType::BoxCollider);
        const auto* sphere = entity.FindComponent(ComponentType::SphereCollider);
        if (!box && !sphere && !(rb && rb->enabled)) continue;

        Vec3 absScale{1.0f, 1.0f, 1.0f};
        const b3Transform xf = MatrixToB3Transform(runtimeScene_.ComputeWorldMatrix(entity.id), absScale);

        b3BodyDef bodyDef = b3DefaultBodyDef();
        bodyDef.position = xf.p;
        bodyDef.rotation = xf.q;
        bodyDef.userData = reinterpret_cast<void*>(static_cast<uintptr_t>(entity.id));

        bool isDynamic = false;
        bool isKinematic = false;
        float rbMass = 1.0f;
        float rbRestitution = 0.2f;
        float rbFriction = 0.5f;

        if (rb && rb->enabled) {
            if (rb->isKinematic) {
                bodyDef.type = b3_kinematicBody;
                isKinematic = true;
            } else {
                bodyDef.type = b3_dynamicBody;
                isDynamic = true;
            }
            rbMass = (std::max)(0.01f, rb->mass);
            rbRestitution = (std::clamp)(rb->restitution, 0.0f, 1.0f);
            rbFriction = (std::clamp)(rb->friction, 0.0f, 2.0f);
            bodyDef.linearDamping = (std::max)(0.0f, rb->linearDamping);
            bodyDef.angularDamping = (std::max)(0.0f, rb->angularDamping);
            bodyDef.gravityScale = rb->useGravity ? 1.0f : 0.0f;
            bodyDef.isBullet = rb->isBullet;
        } else {
            bodyDef.type = b3_staticBody;
        }

        const b3BodyId bodyId = b3CreateBody(physics_->worldId, &bodyDef);
        if (!b3Body_IsValid(bodyId)) continue;

        const bool hasMultipleShapes = (box != nullptr) && (sphere != nullptr);
        const float massShare = hasMultipleShapes ? 0.5f * rbMass : rbMass;

        if (box) {
            const float hx = (std::max)(0.005f, 0.5f * std::abs(box->size.x) * absScale.x);
            const float hy = (std::max)(0.005f, 0.5f * std::abs(box->size.y) * absScale.y);
            const float hz = (std::max)(0.005f, 0.5f * std::abs(box->size.z) * absScale.z);
            const float volume = (std::max)(1e-5f, 8.0f * hx * hy * hz);

            b3ShapeDef shapeDef = b3DefaultShapeDef();
            shapeDef.isSensor = box->isTrigger;
            shapeDef.enableSensorEvents = true;
            shapeDef.enableContactEvents = !box->isTrigger;
            shapeDef.density = isDynamic ? (std::max)(0.01f, massShare / volume) : 0.0f;
            shapeDef.baseMaterial.restitution = rbRestitution;
            shapeDef.baseMaterial.friction = rbFriction;

            physics_->ownedBoxHulls.push_back(b3MakeBoxHull(hx, hy, hz));
            const b3HullData* hullPtr = &physics_->ownedBoxHulls.back().base;

            const Vec3 scaledOffset{box->offset.x * absScale.x, box->offset.y * absScale.y, box->offset.z * absScale.z};
            if (Math::LengthSq(scaledOffset) > 1e-8f) {
                b3Transform localXf = b3Transform_identity;
                localXf.p = ToB3(scaledOffset);
                b3CreateTransformedHullShape(bodyId, &shapeDef, hullPtr, localXf, {1.0f, 1.0f, 1.0f});
            } else {
                b3CreateHullShape(bodyId, &shapeDef, hullPtr);
            }
        }

        if (sphere) {
            const float maxScale = (std::max)(absScale.x, (std::max)(absScale.y, absScale.z));
            const float maxSize = (std::max)(0.01f, (std::max)(std::abs(sphere->size.x), (std::max)(std::abs(sphere->size.y), std::abs(sphere->size.z))));
            const float radius = (std::max)(0.005f, 0.5f * maxSize * maxScale);
            const float volume = (std::max)(1e-5f, (4.0f / 3.0f) * kPi * radius * radius * radius);

            b3ShapeDef shapeDef = b3DefaultShapeDef();
            shapeDef.isSensor = sphere->isTrigger;
            shapeDef.enableSensorEvents = true;
            shapeDef.enableContactEvents = !sphere->isTrigger;
            shapeDef.density = isDynamic ? (std::max)(0.01f, massShare / volume) : 0.0f;
            shapeDef.baseMaterial.restitution = rbRestitution;
            shapeDef.baseMaterial.friction = rbFriction;

            b3Sphere sphereGeom{};
            sphereGeom.center = ToB3({sphere->offset.x * absScale.x, sphere->offset.y * absScale.y, sphere->offset.z * absScale.z});
            sphereGeom.radius = radius;
            b3CreateSphereShape(bodyId, &shapeDef, &sphereGeom);
        }

        const std::size_t idx = physics_->bindings.size();
        physics_->bindings.push_back({entity.id, bodyId, absScale, isDynamic, isKinematic});
        physics_->entityToBinding[entity.id] = idx;
    }

    // Build navigation mesh from static mesh geometry in the scene.
    BuildNavMeshFromScene();
}

void RuntimeSimulation::BuildNavMeshFromScene() {
    std::vector<Vec3> navVertices;
    std::vector<std::uint32_t> navIndices;

    for (const auto& entity : runtimeScene_.entities) {
        if (!entity.visible) continue;
        const auto* meshComp = entity.FindComponent(ComponentType::StaticMesh);
        if (!meshComp || !meshComp->enabled || meshComp->meshAsset.empty()) continue;

        const Math::Mat4 world = runtimeScene_.ComputeWorldMatrix(entity.id);
        const std::size_t baseIndex = navVertices.size();

        // For now, generate a simple unit cube as nav geometry per mesh entity.
        // A full implementation would load the mesh and extract its vertices.
        const float halfSize = 1.0f;
        const Vec3 cubeVerts[8] = {
            {-halfSize, -halfSize, -halfSize}, {halfSize, -halfSize, -halfSize},
            {halfSize, halfSize, -halfSize}, {-halfSize, halfSize, -halfSize},
            {-halfSize, -halfSize, halfSize}, {halfSize, -halfSize, halfSize},
            {halfSize, halfSize, halfSize}, {-halfSize, halfSize, halfSize}};
        const std::uint32_t cubeIndices[36] = {
            0,1,2, 0,2,3,   // back
            4,5,6, 4,6,7,   // front
            0,4,5, 0,5,1,   // bottom
            2,6,7, 2,7,3,   // top
            0,3,7, 0,7,4,   // left
            1,5,6, 1,6,2    // right
        };
        for (int i = 0; i < 8; ++i) {
            Vec3 v = cubeVerts[i];
            // Transform by world matrix
            Vec3 tv = {world.m[0][0]*v.x + world.m[1][0]*v.y + world.m[2][0]*v.z + world.m[3][0],
                       world.m[0][1]*v.x + world.m[1][1]*v.y + world.m[2][1]*v.z + world.m[3][1],
                       world.m[0][2]*v.x + world.m[1][2]*v.y + world.m[2][2]*v.z + world.m[3][2]};
            navVertices.push_back(tv);
        }
        for (int i = 0; i < 36; ++i) {
            navIndices.push_back(static_cast<std::uint32_t>(baseIndex + cubeIndices[i]));
        }
    }

    if (!navVertices.empty()) {
        std::string navError;
        if (!navMesh_.Build(navVertices.data(), static_cast<std::uint32_t>(navVertices.size()),
                navIndices.data(), static_cast<std::uint32_t>(navIndices.size()),
                0.3f, 0.2f, &navError)) {
            Transdersal::Core::Log::Warning("Navigation", "Failed to build navmesh: " + navError);
        }
    }
}

void RuntimeSimulation::End() {
    running_ = false;
    accumulator_ = 0.0f;
    activeCollisions_ = 0;
    activeTriggers_ = 0;
    audio_.Shutdown();
    if (physics_) {
        physics_->Destroy();
        physics_.reset();
    }
    runtimeScene_ = Scene{};
}

void RuntimeSimulation::Step(float deltaSeconds) {
    if (!running_ || !physics_ || !b3World_IsValid(physics_->worldId)) return;
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;

    accumulator_ += (std::min)(deltaSeconds, 0.1f);
    int steps = 0;
    while (accumulator_ >= kFixedStep && steps < kMaxSubSteps) {
        StepFixed(kFixedStep);
        accumulator_ -= kFixedStep;
        ++steps;
    }

    UpdateAudio(deltaSeconds);
    UpdateNavigation(deltaSeconds);
    UpdateAnimation(deltaSeconds);
}

void RuntimeSimulation::StepFixed(float fixedDt) {
    if (!physics_ || !b3World_IsValid(physics_->worldId)) return;

    // Sync kinematic bodies from Scene before stepping
    for (auto& binding : physics_->bindings) {
        if (!binding.isKinematic || !b3Body_IsValid(binding.bodyId)) continue;
        if (const auto* entity = runtimeScene_.Find(binding.entityId)) {
            Vec3 dummyScale{};
            const b3Transform xf = MatrixToB3Transform(runtimeScene_.ComputeWorldMatrix(entity->id), dummyScale);
            b3Body_SetTransform(binding.bodyId, xf.p, xf.q);
        }
    }

    b3World_Step(physics_->worldId, fixedDt, kBox3DSubStepCount);

    // Sync dynamic bodies back to Scene
    for (const auto& binding : physics_->bindings) {
        if (!binding.isDynamic || !b3Body_IsValid(binding.bodyId)) continue;
        if (auto* entity = runtimeScene_.Find(binding.entityId)) {
            const b3Transform xf = b3Body_GetTransform(binding.bodyId);
            ApplyWorldTransformToEntity(runtimeScene_, *entity, xf, binding.absScale);
        }
    }

    // Track sensor begin/end overlap pairs
    const b3SensorEvents se = b3World_GetSensorEvents(physics_->worldId);
    for (int i = 0; i < se.beginCount; ++i) {
        const auto pair = std::make_pair(ShapeKey(se.beginEvents[i].sensorShapeId), ShapeKey(se.beginEvents[i].visitorShapeId));
        if (std::find(physics_->activeSensorPairs.begin(), physics_->activeSensorPairs.end(), pair) == physics_->activeSensorPairs.end()) {
            physics_->activeSensorPairs.push_back(pair);
        }
    }
    for (int i = 0; i < se.endCount; ++i) {
        const auto pair = std::make_pair(ShapeKey(se.endEvents[i].sensorShapeId), ShapeKey(se.endEvents[i].visitorShapeId));
        physics_->activeSensorPairs.erase(
            std::remove(physics_->activeSensorPairs.begin(), physics_->activeSensorPairs.end(), pair),
            physics_->activeSensorPairs.end());
    }

    activeTriggers_ = physics_->activeSensorPairs.size();
    activeCollisions_ = static_cast<std::size_t>((std::max)(0, b3World_GetCounters(physics_->worldId).contactCount));
}

bool RuntimeSimulation::ApplyForce(EntityId entity, const Vec3& force) {
    if (!running_ || !physics_) return false;
    const b3BodyId body = physics_->FindBody(entity);
    if (!b3Body_IsValid(body)) return false;
    b3Body_ApplyForceToCenter(body, ToB3(force), true);
    return true;
}

bool RuntimeSimulation::ApplyImpulse(EntityId entity, const Vec3& impulse) {
    if (!running_ || !physics_) return false;
    const b3BodyId body = physics_->FindBody(entity);
    if (!b3Body_IsValid(body)) return false;
    b3Body_ApplyLinearImpulseToCenter(body, ToB3(impulse), true);
    return true;
}

bool RuntimeSimulation::SetLinearVelocity(EntityId entity, const Vec3& velocity) {
    if (!running_ || !physics_) return false;
    const b3BodyId body = physics_->FindBody(entity);
    if (!b3Body_IsValid(body)) return false;
    b3Body_SetLinearVelocity(body, ToB3(velocity));
    return true;
}

bool RuntimeSimulation::SetAngularVelocity(EntityId entity, const Vec3& angularVelocity) {
    if (!running_ || !physics_) return false;
    const b3BodyId body = physics_->FindBody(entity);
    if (!b3Body_IsValid(body)) return false;
    b3Body_SetAngularVelocity(body, ToB3(angularVelocity));
    return true;
}

RuntimeRaycastHit RuntimeSimulation::Raycast(const Vec3& origin, const Vec3& direction, float maxDistance) const {
    RuntimeRaycastHit out;
    if (!running_ || !physics_ || !b3World_IsValid(physics_->worldId)) return out;
    const float lenSq = Math::LengthSq(direction);
    if (lenSq < 1e-8f || maxDistance <= 0.0f) return out;

    const Vec3 dir = Math::Normalize(direction);
    const b3Vec3 translation = {dir.x * maxDistance, dir.y * maxDistance, dir.z * maxDistance};
    const b3RayResult res = b3World_CastRayClosest(
        physics_->worldId,
        {origin.x, origin.y, origin.z},
        translation,
        b3DefaultQueryFilter());

    if (!res.hit || !b3Shape_IsValid(res.shapeId)) return out;
    out.hit = true;
    out.point = {static_cast<float>(res.point.x), static_cast<float>(res.point.y), static_cast<float>(res.point.z)};
    out.normal = FromB3(res.normal);
    out.distance = res.fraction * maxDistance;

    const b3BodyId body = b3Shape_GetBody(res.shapeId);
    if (b3Body_IsValid(body)) {
        out.entity = static_cast<EntityId>(reinterpret_cast<uintptr_t>(b3Body_GetUserData(body)));
    }
    return out;
}

PhysicsStats RuntimeSimulation::GetPhysicsStats() const noexcept {
    PhysicsStats stats;
    if (!running_ || !physics_ || !b3World_IsValid(physics_->worldId)) return stats;
    const b3Counters counters = b3World_GetCounters(physics_->worldId);
    const b3Profile profile = b3World_GetProfile(physics_->worldId);
    stats.bodyCount = counters.bodyCount;
    stats.shapeCount = counters.shapeCount;
    stats.contactCount = counters.contactCount;
    stats.stepMs = profile.step;
    return stats;
}

RuntimeCameraView RuntimeSimulation::ResolvePrimaryCamera(const Scene& scene, EntityId preferredEntity) {
    RuntimeCameraView out;
    const Entity* chosen = nullptr;
    for (const auto& entity : scene.entities) {
        if (!scene.IsEffectivelyVisible(entity.id)) continue;
        if (const auto* cam = entity.FindComponent(ComponentType::Camera)) {
            if (entity.id == preferredEntity) {
                chosen = &entity;
                break;
            }
            if (cam->isPrimary) {
                chosen = &entity;
                break;
            }
            if (!chosen) chosen = &entity;
        }
    }
    if (!chosen) return out;
    const auto* cam = chosen->FindComponent(ComponentType::Camera);
    if (!cam) return out;

    const Math::Mat4 world = scene.ComputeWorldMatrix(chosen->id);
    out.valid = true;
    out.cameraEntity = chosen->id;
    out.position = {world.m[3][0], world.m[3][1], world.m[3][2]};
    out.forward = Math::Normalize(world.TransformDirection({0.0f, 0.0f, 1.0f}));
    out.up = Math::Normalize(world.TransformDirection({0.0f, 1.0f, 0.0f}));
    out.fieldOfView = (std::clamp)(cam->fieldOfView, 20.0f, 120.0f);
    out.nearClip = (std::max)(0.01f, cam->nearClip);
    out.farClip = (std::max)(out.nearClip + 1.0f, cam->farClip);
    return out;
}

void RuntimeSimulation::UpdateAudio(float deltaSeconds) {
    (void)deltaSeconds;
    if (!running_ || !audio_.IsInitialized()) return;

    // Position the listener at the primary camera.
    const auto camera = ResolvePrimaryCamera(runtimeScene_, 0);
    if (camera.valid) {
        audio_.SetListenerPosition(camera.position.x, camera.position.y, camera.position.z);
        audio_.SetListenerOrientation(camera.forward.x, camera.forward.y, camera.forward.z,
            camera.up.x, camera.up.y, camera.up.z);
    }

    // Play AudioSource components that are not yet playing.
    for (auto& entity : runtimeScene_.entities) {
        if (!entity.visible) continue;
        const auto* audioSource = entity.FindComponent(ComponentType::AudioSource);
        if (!audioSource || !audioSource->enabled) continue;
        if (audioSource->audioClip.empty()) continue;

        // Resolve the sound id by path (cached lazily per instance).
        // For simplicity, play each AudioSource once when runtime starts.
        static thread_local bool audioInitialized = false;
        if (!audioInitialized) {
            audioInitialized = true;
            // Load + play non-looping sounds once; looping sounds continue.
            std::string loadError;
            const auto soundId = audio_.LoadSound(audioSource->audioClip, &loadError);
            if (soundId != 0) {
                audio_.PlaySound(soundId, audioSource->audioLooping, &loadError);
            }
        }
    }

    audio_.Update(deltaSeconds);
}

void RuntimeSimulation::UpdateNavigation(float deltaSeconds) {
    (void)deltaSeconds;
    if (!running_ || !navMesh_.IsBuilt()) return;

    // Update nav mesh agents: move along current path toward target
    for (auto& entity : runtimeScene_.entities) {
        if (!entity.visible) continue;
        auto* agent = entity.FindComponent(ComponentType::NavMeshAgent);
        if (!agent || !agent->enabled || !agent->navHasTarget) continue;

        const Vec3 currentPos = entity.transform.location;
        const Vec3 target = agent->navTargetPosition;
        Vec3 diff = {target.x - currentPos.x, target.y - currentPos.y,
            target.z - currentPos.z};
        float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
        if (dist < agent->navRadius * 0.5f) {
            agent->navHasTarget = false;
            continue;
        }

        // Move toward target at maxSpeed
        float moveStep = agent->navMaxSpeed * deltaSeconds;
        if (moveStep > dist) moveStep = dist;
        float t = moveStep / dist;
        entity.transform.location.x += diff.x * t;
        entity.transform.location.y += diff.y * t;
        entity.transform.location.z += diff.z * t;
    }
}

void RuntimeSimulation::UpdateAnimation(float deltaSeconds) {
    if (!running_) return;

    for (auto& entity : runtimeScene_.entities) {
        if (!entity.visible) continue;
        auto* animComp = entity.FindComponent(ComponentType::AnimationPlayer);
        if (!animComp || !animComp->enabled || !animComp->animPlaying ||
            animComp->animClipPath.empty())
            continue;

        animComp->animCurrentTime += deltaSeconds * animComp->animPlayRate;
        if (animComp->animLooping) {
            if (animComp->animCurrentTime > animComp->animClipDuration)
                animComp->animCurrentTime -= animComp->animClipDuration;
        } else {
            if (animComp->animCurrentTime > animComp->animClipDuration) {
                animComp->animCurrentTime = animComp->animClipDuration;
                animComp->animPlaying = false;
            }
        }
    }
}
}
