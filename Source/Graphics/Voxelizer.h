#pragma once

#include "../Assets/Mesh.h"
#include <array>
#include <cstdint>
#include <vector>

namespace Lost {
using Transdersal::MeshData;
using Transdersal::Vertex;

struct VoxelMip {
    unsigned int size=0;
    std::vector<std::uint8_t> rgba;
};

struct VoxelVolumeData {
    std::array<float,3> minimum{};
    std::array<float,3> extent{};
    std::vector<VoxelMip> mips;
};

class Voxelizer {
public:
    static VoxelVolumeData Build(const MeshData& mesh,
        const std::array<float,3>& minimum,const std::array<float,3>& maximum,
        unsigned int resolution=64);
};
}
