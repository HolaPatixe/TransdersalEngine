#pragma once

#include <cstdint>

namespace Transdersal {
using EntityId = std::uint64_t;
using AssetId = std::uint64_t;
using Index = std::uint32_t;

inline constexpr EntityId kInvalidEntityId = 0;
inline constexpr AssetId kInvalidAssetId = 0;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

struct Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

struct Transform {
    Vec3 position{};
    Quaternion rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

struct Bounds3 {
    Vec3 minimum{};
    Vec3 maximum{};
};

enum class AssetType : std::uint8_t {
    Unknown,
    Mesh,
    Material,
    Texture,
    Shader,
    Scene,
    Blueprint,
    Audio,
    Script
};
}
