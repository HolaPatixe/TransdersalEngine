#include "VoxelRadianceVolume.h"
#include "Voxelizer.h"
#include <algorithm>
#include <vector>

namespace Lost {
bool VoxelRadianceVolume::Initialize(ID3D11Device* device,const MeshData& scene,
    const std::array<float,3>& minimum,const std::array<float,3>& maximum,unsigned int resolution) {
    Shutdown();
    VoxelVolumeData data=Voxelizer::Build(scene,minimum,maximum,resolution);
    if(data.mips.empty())return false;
    minimum_=data.minimum;extent_=data.extent;
    std::vector<D3D11_SUBRESOURCE_DATA> subresources(data.mips.size());
    for(std::size_t i=0;i<data.mips.size();++i) {
        const auto size=data.mips[i].size;
        subresources[i].pSysMem=data.mips[i].rgba.data();
        subresources[i].SysMemPitch=size*4;
        subresources[i].SysMemSlicePitch=size*size*4;
    }
    D3D11_TEXTURE3D_DESC textureDesc{};
    textureDesc.Width=data.mips.front().size;textureDesc.Height=data.mips.front().size;textureDesc.Depth=data.mips.front().size;
    textureDesc.MipLevels=static_cast<UINT>(data.mips.size());textureDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.Usage=D3D11_USAGE_DEFAULT;textureDesc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture3D* texture=nullptr;
    HRESULT hr=device->CreateTexture3D(&textureDesc,subresources.data(),&texture);
    if(FAILED(hr)) { wchar_t message[128]{};swprintf_s(message,L"Voxel GI texture creation failed (0x%08X).",static_cast<unsigned int>(hr));MessageBoxW(nullptr,message,L"LOST VCT",MB_ICONERROR);return false; }
    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};viewDesc.Format=textureDesc.Format;viewDesc.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE3D;
    viewDesc.Texture3D.MostDetailedMip=0;viewDesc.Texture3D.MipLevels=textureDesc.MipLevels;
    const HRESULT viewResult=device->CreateShaderResourceView(texture,&viewDesc,&shaderResource_);texture->Release();
    if(FAILED(viewResult)) { wchar_t message[128]{};swprintf_s(message,L"Voxel GI shader view creation failed (0x%08X).",static_cast<unsigned int>(viewResult));MessageBoxW(nullptr,message,L"LOST VCT",MB_ICONERROR);return false; }
    D3D11_SAMPLER_DESC samplerDesc{};samplerDesc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU=D3D11_TEXTURE_ADDRESS_CLAMP;samplerDesc.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP;samplerDesc.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MinLOD=0;samplerDesc.MaxLOD=static_cast<float>(textureDesc.MipLevels-1);
    hr=device->CreateSamplerState(&samplerDesc,&sampler_);
    if(FAILED(hr)) { wchar_t message[128]{};swprintf_s(message,L"Voxel GI sampler creation failed (0x%08X).",static_cast<unsigned int>(hr));MessageBoxW(nullptr,message,L"LOST VCT",MB_ICONERROR);Shutdown();return false; }
    return true;
}

void VoxelRadianceVolume::Bind(ID3D11DeviceContext* context,unsigned int textureSlot,unsigned int samplerSlot) const {
    context->PSSetShaderResources(textureSlot,1,&shaderResource_);
    context->PSSetSamplers(samplerSlot,1,&sampler_);
}

void VoxelRadianceVolume::Shutdown() {
    if(sampler_){sampler_->Release();sampler_=nullptr;}
    if(shaderResource_){shaderResource_->Release();shaderResource_=nullptr;}
}
}
