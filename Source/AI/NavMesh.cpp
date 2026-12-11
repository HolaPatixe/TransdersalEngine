#include "NavMesh.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

namespace Transdersal::AI {

struct NavMesh::Impl {
    bool built = false;
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> indices;
};

NavMesh::NavMesh() {
    impl_ = new Impl();
}

NavMesh::~NavMesh() {
    if (impl_) delete impl_;
}

NavMesh::NavMesh(NavMesh&& other) noexcept
    : impl_(other.impl_), built_(other.built_) {
    other.impl_ = nullptr;
    other.built_ = false;
}

NavMesh& NavMesh::operator=(NavMesh&& other) noexcept {
    if (this != &other) {
        if (impl_) delete impl_;
        impl_ = other.impl_;
        built_ = other.built_;
        other.impl_ = nullptr;
        other.built_ = false;
    }
    return *this;
}

bool NavMesh::Build(const Vec3* vertices, std::uint32_t vertexCount,
    const std::uint32_t* indices, std::uint32_t indexCount,
    float cellSize, float cellHeight, std::string* error) {
    if (!impl_) {
        if (error) *error = "NavMesh not initialized.";
        return false;
    }

    // Stub: store the geometry for later use by recastnavigation
    // Actual recastintegration would go here.
    impl_->vertices.assign(vertices, vertices + vertexCount);
    impl_->indices.assign(indices, indices + indexCount);
    (void)cellSize;
    (void)cellHeight;

    built_ = true;
    impl_->built = true;
    if (error) error->clear();
    return true;
}

NavPath NavMesh::FindPath(const Vec3& start, const Vec3& goal) const {
    NavPath path;
    if (!impl_ || !impl_->built) return path;

    // Stub: return a straight line from start to goal
    path.valid = true;
    path.waypoints.push_back(start);
    path.waypoints.push_back(goal);
    Vec3 diff = {goal.x - start.x, goal.y - start.y, goal.z - start.z};
    path.totalLength = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
    return path;
}

NavRaycastHit NavMesh::Raycast(const Vec3& start, const Vec3& end) const {
    NavRaycastHit hit;
    hit.hit = false;
    return hit;
}

bool NavMesh::Save(const std::filesystem::path& path, std::string* error) const {
    if (!impl_ || !impl_->built) {
        if (error) *error = "No navmesh to save.";
        return false;
    }
    // Stub: write vertex count as placeholder
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    std::uint32_t count = static_cast<std::uint32_t>(impl_->vertices.size());
    output.write(reinterpret_cast<const char*>(&count), sizeof(count));
    if (error) error->clear();
    return true;
}

bool NavMesh::Load(const std::filesystem::path& path, std::string* error) {
    if (!impl_) {
        if (error) *error = "NavMesh not initialized.";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        if (error) *error = "Could not open navmesh file: " + path.string();
        return false;
    }
    built_ = true;
    impl_->built = true;
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::AI
