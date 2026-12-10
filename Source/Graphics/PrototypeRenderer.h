#pragma once

#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <vector>
#include <string>
#include "../Assets/Mesh.h"
#include "../Assets/MeshBuilder.h"
#include "VoxelRadianceVolume.h"
#include "../Gameplay/PrototypePlayer.h"
#include "../Gameplay/PrototypeContainmentRoom.h"

namespace Lost {
using Transdersal::MeshBuilder;
using Transdersal::MeshData;
using Transdersal::Vertex;

class Renderer {
public:
    bool Initialize(HWND window,int width,int height);
    void Shutdown();
    void Resize(int width,int height);
    void MovePlayer(float horizontal,float forward,float dt,bool sprinting);
    void SetPlayerCrouching(bool crouching);
    bool IsPlayerCrouching() const { return player_.IsCrouching(); }
    float PlayerStamina() const { return player_.Stamina(); }
    void LookPlayer(float deltaX,float deltaY);
    float FrameDeltaSeconds();
    void Draw();
    std::wstring TryInteract();
    std::wstring InteractionPrompt() const;
    bool ClueCollected(int index) const { return index>=0&&index<4&&collectedClues_[index]; }
    bool BayEvidenceFound(int index) const { return index>=0&&index<3&&collectedBayEvidence_[index]; }
private:
    struct Constants {
        float viewProjection[16];
        float reflectionViewProjection[16];
        float cameraPosition[4];
        float voxelMinimum[4];
        float voxelExtent[4];
        float lightPositionRadius[4][4];
        float lightColorIntensity[4][4];
        float renderParameters[4];
    };
    bool CreateBackBuffer();
    bool CreatePlanarReflectionTarget(int width,int height);
    bool CreateDepthBuffer(int width,int height);
    bool CreateShaders();
    bool BuildScene();
    HWND window_=nullptr;
    ID3D11Device* device_=nullptr;
    ID3D11DeviceContext* context_=nullptr;
    IDXGISwapChain* swapChain_=nullptr;
    ID3D11RenderTargetView* renderTarget_=nullptr;
    ID3D11Texture2D* planarReflectionTexture_=nullptr;
    ID3D11RenderTargetView* planarReflectionTarget_=nullptr;
    ID3D11ShaderResourceView* planarReflectionView_=nullptr;
    ID3D11DepthStencilView* depthView_=nullptr;
    ID3D11VertexShader* vertexShader_=nullptr;
    ID3D11PixelShader* pixelShader_=nullptr;
    ID3D11InputLayout* inputLayout_=nullptr;
    ID3D11RasterizerState* rasterizerState_=nullptr;
    ID3D11RasterizerState* reflectedRasterizerState_=nullptr;
    ID3D11Buffer* vertexBuffer_=nullptr;
    ID3D11Buffer* indexBuffer_=nullptr;
    ID3D11Buffer* constantBuffer_=nullptr;
    VoxelRadianceVolume voxelRadiance_;
    MeshData sceneMesh_;
    std::uint32_t indexCount_=0;
    Player player_;
    ContainmentRoom room_;
    bool collectedClues_[4]{};
    bool collectedBayEvidence_[3]{};
    int width_=1280,height_=720;
    ULONGLONG previousTick_=0;
};
}
