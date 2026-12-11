#pragma once

#include "../Core/Types.h"
#include "../Gameplay/Scene.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::AI {

// Navigation query result: a sequence of waypoints from start to goal.
struct NavPath {
    std::vector<Vec3> waypoints;
    bool valid = false;
    float totalLength = 0.0f;
};

// Navigation raycast hit result.
struct NavRaycastHit {
    bool hit = false;
    Vec3 position{};
    Vec3 normal{};
    float distance = 0.0f;
};

// NavMesh wraps Recast/Detour for navigation mesh building and queries.
// This is the engine-facing interface; the recast implementation lives in
// NavMesh.cpp.
class NavMesh {
public:
    NavMesh();
    ~NavMesh();

    NavMesh(const NavMesh&) = delete;
    NavMesh& operator=(const NavMesh&) = delete;
    NavMesh(NavMesh&&) noexcept;
    NavMesh& operator=(NavMesh&&) noexcept;

    // Builds a navigation mesh from a set of navigation geometry vertices
    // and indices. Returns true on success.
    bool Build(const Vec3* vertices, std::uint32_t vertexCount,
        const std::uint32_t* indices, std::uint32_t indexCount,
        float cellSize = 0.3f, float cellHeight = 0.2f,
        std::string* error = nullptr);

    // Finds a path from start to goal on the built navmesh.
    NavPath FindPath(const Vec3& start, const Vec3& goal) const;

    // Raycasts against the navmesh (finds where a straight line hits
    // navigation geometry).
    NavRaycastHit Raycast(const Vec3& start, const Vec3& end) const;

    // Returns true if a navmesh has been built.
    bool IsBuilt() const noexcept { return built_; }

    // Serializes the navmesh to a file.
    bool Save(const std::filesystem::path& path,
        std::string* error = nullptr) const;

    // Loads a navmesh from a file.
    bool Load(const std::filesystem::path& path,
        std::string* error = nullptr);

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool built_ = false;
};

// Engine-facing component data for a nav mesh agent.
// Added to Scene.h as ComponentType::NavMeshAgent.
struct NavMeshAgentComponent {
    bool enabled = true;
    float radius = 0.5f;        // Agent radius for navigation
    float height = 1.8f;        // Agent height
    float maxSpeed = 5.0f;      // Maximum movement speed
    float acceleration = 10.0f; // Acceleration rate
    bool avoidObstacles = true; // Whether to steer around obstacles
    std::vector<Vec3> currentPath; // Current computed path
    std::size_t pathIndex = 0;   // Current waypoint index
    Vec3 targetPosition{};      // Current move target
    bool hasTarget = false;     // Whether a move target is set
};

} // namespace Transdersal::AI
