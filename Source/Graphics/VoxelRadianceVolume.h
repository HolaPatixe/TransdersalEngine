#pragma once

#include "../Assets/Mesh.h"
#include <d3d11.h>
#include <array>

namespace Lost {
using Transdersal::MeshData;

class VoxelRadianceVolume {
public:
    bool Initialize(ID3D11Device* device,const MeshData& scene,
        const std::array<float,3>& minimum,const std::array<float,3>& maximum,unsigned int resolution=64);
    void Bind(ID3D11DeviceContext* context,unsigned int textureSlot=0,unsigned int samplerSlot=0) const;
    void Shutdown();
    const std::array<float,3>& Minimum() const { return minimum_; }
    const std::array<float,3>& Extent() const { return extent_; }
private:
    ID3D11ShaderResourceView* shaderResource_=nullptr;
    ID3D11SamplerState* sampler_=nullptr;
    std::array<float,3> minimum_{};
    std::array<float,3> extent_{};
};
}
