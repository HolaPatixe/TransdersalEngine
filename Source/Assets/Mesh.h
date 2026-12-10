#pragma once

#include "../Core/Types.h"
#include <algorithm>
#include <cstddef>
#include <vector>

namespace Transdersal {
using MeshPoint = Vec3;

// The fourth color component stores the Transdersal material ID used by the shader.
struct Vertex {
    float position[3]{};
    float normal[3]{};
    float color[4]{1.0f, 1.0f, 1.0f, 0.10f};
    float uv[2]{0.0f, 0.0f};
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<Index> indices;

    bool IsTriangleList() const noexcept { return !indices.empty() && indices.size() % 3u == 0u; }
    bool HasValidIndices() const noexcept {
        if (!IsTriangleList() || vertices.empty()) return false;
        for (Index index : indices) if (index >= vertices.size()) return false;
        return true;
    }

    Bounds3 ComputeBounds() const noexcept {
        if (vertices.empty()) return Bounds3{};
        Bounds3 bounds{};
        bounds.minimum = {vertices[0].position[0], vertices[0].position[1], vertices[0].position[2]};
        bounds.maximum = bounds.minimum;
        for (std::size_t i = 1; i < vertices.size(); ++i) {
            const auto& p = vertices[i].position;
            bounds.minimum.x = (std::min)(bounds.minimum.x, p[0]);
            bounds.minimum.y = (std::min)(bounds.minimum.y, p[1]);
            bounds.minimum.z = (std::min)(bounds.minimum.z, p[2]);
            bounds.maximum.x = (std::max)(bounds.maximum.x, p[0]);
            bounds.maximum.y = (std::max)(bounds.maximum.y, p[1]);
            bounds.maximum.z = (std::max)(bounds.maximum.z, p[2]);
        }
        return bounds;
    }
};

static_assert(sizeof(Vertex) == sizeof(float) * 12, "Vertex must stay tightly packed for the GPU input layout.");
}
