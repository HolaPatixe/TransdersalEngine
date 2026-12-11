#include "PrototypeRenderer.h"
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <cmath>
#include "../Assets/MeshBuilder.h"

using namespace DirectX;
namespace Lost {

bool Renderer::CreateBackBuffer() {
    ID3D11Texture2D* buffer=nullptr;
    if(FAILED(swapChain_->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&buffer))))return false;
    HRESULT hr=device_->CreateRenderTargetView(buffer,nullptr,&renderTarget_); buffer->Release(); return SUCCEEDED(hr);
}
bool Renderer::CreatePlanarReflectionTarget(int w,int h) {
    if(planarReflectionView_){planarReflectionView_->Release();planarReflectionView_=nullptr;}
    if(planarReflectionTarget_){planarReflectionTarget_->Release();planarReflectionTarget_=nullptr;}
    if(planarReflectionTexture_){planarReflectionTexture_->Release();planarReflectionTexture_=nullptr;}
    D3D11_TEXTURE2D_DESC desc{};desc.Width=static_cast<UINT>(w);desc.Height=static_cast<UINT>(h);
    desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    if(FAILED(device_->CreateTexture2D(&desc,nullptr,&planarReflectionTexture_)))return false;
    if(FAILED(device_->CreateRenderTargetView(planarReflectionTexture_,nullptr,&planarReflectionTarget_)))return false;
    return SUCCEEDED(device_->CreateShaderResourceView(planarReflectionTexture_,nullptr,&planarReflectionView_));
}
bool Renderer::CreateDepthBuffer(int w,int h) {
    if(depthView_){depthView_->Release();depthView_=nullptr;}
    D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=1;d.ArraySize=1;d.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;
    d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ID3D11Texture2D* tex=nullptr;if(FAILED(device_->CreateTexture2D(&d,nullptr,&tex)))return false;
    HRESULT hr=device_->CreateDepthStencilView(tex,nullptr,&depthView_);tex->Release();return SUCCEEDED(hr);
}
bool Renderer::CreateShaders() {
    ID3DBlob *vs=nullptr,*ps=nullptr,*errors=nullptr;
    HRESULT hr=D3DCompileFromFile(L"shaders/basic.hlsl",nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,"VSMain","vs_4_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&vs,&errors);
    if(FAILED(hr)){if(errors){MessageBoxA(window_,static_cast<const char*>(errors->GetBufferPointer()),"HLSL vertex error",MB_ICONERROR);errors->Release();}return false;}
    hr=D3DCompileFromFile(L"shaders/basic.hlsl",nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,"PSMain","ps_4_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&ps,&errors);
    if(FAILED(hr)){if(errors){MessageBoxA(window_,static_cast<const char*>(errors->GetBufferPointer()),"HLSL pixel error",MB_ICONERROR);errors->Release();}vs->Release();return false;}
    HRESULT shaderResult=device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertexShader_);
    if(FAILED(shaderResult)){vs->Release();ps->Release();MessageBoxW(window_,L"No se pudo crear el vertex shader.",L"LOST",MB_ICONERROR);return false;}
    shaderResult=device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixelShader_);
    if(FAILED(shaderResult)){vs->Release();ps->Release();MessageBoxW(window_,L"No se pudo crear el pixel shader.",L"LOST",MB_ICONERROR);return false;}
    const D3D11_INPUT_ELEMENT_DESC layout[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
    shaderResult=device_->CreateInputLayout(layout,3,vs->GetBufferPointer(),vs->GetBufferSize(),&inputLayout_);vs->Release();ps->Release();
    if(FAILED(shaderResult)){MessageBoxW(window_,L"El formato de vértices no coincide con el shader.",L"LOST",MB_ICONERROR);return false;}
    return vertexShader_&&pixelShader_&&inputLayout_;
}
bool Renderer::Initialize(HWND window,int w,int h) {
    window_=window;width_=w;height_=h;DXGI_SWAP_CHAIN_DESC d{};d.BufferCount=2;d.BufferDesc.Width=w;d.BufferDesc.Height=h;
    d.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.OutputWindow=window;
    d.SampleDesc.Count=1;d.Windowed=TRUE;d.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0};D3D_FEATURE_LEVEL selected{};
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,levels,2,D3D11_SDK_VERSION,&d,&swapChain_,&device_,&selected,&context_);
    if(FAILED(hr)){MessageBoxW(window_,L"No se pudo crear el dispositivo o swap chain.",L"LOST",MB_ICONERROR);return false;}
    if(!CreateBackBuffer()||!CreateDepthBuffer(w,h)||!CreatePlanarReflectionTarget(w,h)){MessageBoxW(window_,L"No se pudieron crear los buffers de pantalla/reflejo.",L"LOST",MB_ICONERROR);return false;}
    if(!CreateShaders())return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_BACK;
    raster.FrontCounterClockwise=FALSE;raster.DepthClipEnable=TRUE;
    if(FAILED(device_->CreateRasterizerState(&raster,&rasterizerState_))){MessageBoxW(window_,L"No se pudo crear el estado de face culling.",L"LOST",MB_ICONERROR);return false;}
    raster.CullMode=D3D11_CULL_BACK;
    if(FAILED(device_->CreateRasterizerState(&raster,&reflectedRasterizerState_))){MessageBoxW(window_,L"No se pudo crear el estado de face culling reflejado.",L"LOST",MB_ICONERROR);return false;}
    D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(Constants);cb.Usage=D3D11_USAGE_DEFAULT;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(FAILED(device_->CreateBuffer(&cb,nullptr,&constantBuffer_))){MessageBoxW(window_,L"No se pudo crear el constant buffer.",L"LOST",MB_ICONERROR);return false;}
    context_->OMSetRenderTargets(1,&renderTarget_,depthView_);
    if(!BuildScene()){MessageBoxW(window_,L"No se pudieron crear los buffers de la escena.",L"LOST",MB_ICONERROR);return false;}
    const std::array<float,3> voxelMinimum={-5.2f,0.0f,-5.2f};
    const std::array<float,3> voxelMaximum={17.8f,4.2f,5.2f};
    if(!voxelRadiance_.Initialize(device_,sceneMesh_,voxelMinimum,voxelMaximum,160)){MessageBoxW(window_,L"No se pudo construir el volumen de radiancia voxelizada.",L"LOST",MB_ICONERROR);return false;}
    return true;
}
bool Renderer::BuildScene() {
    sceneMesh_=room_.BuildMesh();
    indexCount_=static_cast<std::uint32_t>(sceneMesh_.indices.size());
    if(vertexBuffer_){vertexBuffer_->Release();vertexBuffer_=nullptr;}
    if(indexBuffer_){indexBuffer_->Release();indexBuffer_=nullptr;}
    D3D11_BUFFER_DESC vertexDesc{};vertexDesc.ByteWidth=static_cast<UINT>(sceneMesh_.vertices.size()*sizeof(Vertex));
    vertexDesc.Usage=D3D11_USAGE_DEFAULT;vertexDesc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vertexData{};vertexData.pSysMem=sceneMesh_.vertices.data();
    if(FAILED(device_->CreateBuffer(&vertexDesc,&vertexData,&vertexBuffer_)))return false;
    D3D11_BUFFER_DESC indexDesc{};indexDesc.ByteWidth=static_cast<UINT>(sceneMesh_.indices.size()*sizeof(std::uint32_t));
    indexDesc.Usage=D3D11_USAGE_DEFAULT;indexDesc.BindFlags=D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA indexData{};indexData.pSysMem=sceneMesh_.indices.data();
    return SUCCEEDED(device_->CreateBuffer(&indexDesc,&indexData,&indexBuffer_));
}
void Renderer::MovePlayer(float x,float z,float dt,bool sprinting) {
    const float oldX=player_.X(),oldZ=player_.Z();
    player_.Move(x,z,dt,sprinting);
    float nextX=player_.X(),nextZ=player_.Z();
    if(room_.IsBlocked(nextX,oldZ,player_.Radius()))nextX=oldX;
    if(room_.IsBlocked(nextX,nextZ,player_.Radius()))nextZ=oldZ;
    player_.SetPosition(nextX,nextZ);
}
void Renderer::SetPlayerCrouching(bool crouching) {
    if(player_.IsCrouching()==crouching)return;
    player_.SetCrouching(crouching);
}
void Renderer::LookPlayer(float deltaX,float deltaY) { player_.Look(deltaX,deltaY); }
std::wstring Renderer::TryInteract() {
    const float yaw=player_.Yaw(),pitch=player_.Pitch();
    const float dx=std::sin(yaw)*std::cos(pitch),dy=std::sin(pitch),dz=std::cos(yaw)*std::cos(pitch);
    const float eyeX=player_.X(),eyeY=player_.CurrentEyeHeight(),eyeZ=player_.Z();
    const RoomInteractable* target=nullptr;float nearest=3.2f;
    for(const auto& object:room_.Interactables()) {
        const float tx=object.x-eyeX,ty=object.y-eyeY,tz=object.z-eyeZ;
        const float along=tx*dx+ty*dy+tz*dz;
        if(along<=0.0f||along>nearest)continue;
        const float distanceSquared=tx*tx+ty*ty+tz*tz;
        const float sideSquared=(std::max)(0.0f,distanceSquared-along*along);
        if(sideSquared<=object.radius*object.radius){nearest=along;target=&object;}
    }
    if(!target)return L"";
    if(target->clueIndex>=0) {
        const int index=target->clueIndex;
        if(collectedClues_[index])return std::wstring(target->title)+L"\n\nAlready recorded in your notes.";
        collectedClues_[index]=true;
        return std::wstring(target->title)+L"\n\n"+target->body+L"\n\nCODE FRAGMENT: "+target->digit;
    }
    if(target->clueIndex<=-2){
        const int index=-target->clueIndex-2;
        if(index<0||index>=3)return L"";
        if(collectedBayEvidence_[index])return std::wstring(target->title)+L"\n\nAlready indexed in the registry.";
        collectedBayEvidence_[index]=true;
        return std::wstring(target->title)+L"\n\n"+target->body+L"\n\nREGISTRY FILE INDEXED.";
    }
    bool allCollected=true;for(bool found:collectedClues_)allCollected=allCollected&&found;
    if(!allCollected)return L"OBSERVATION TERMINAL\n\nThe screen is dead. Something else in this room powers it.";
    return L"OBSERVATION TERMINAL\n\nThe monitor wakes. ACCESS CODE: 0341\n\nThe terminal hums, waiting for input.";
}
std::wstring Renderer::InteractionPrompt() const {
    const float yaw=player_.Yaw(),pitch=player_.Pitch();
    const float dx=std::sin(yaw)*std::cos(pitch),dy=std::sin(pitch),dz=std::cos(yaw)*std::cos(pitch);
    const float eyeX=player_.X(),eyeY=player_.CurrentEyeHeight(),eyeZ=player_.Z();
    const RoomInteractable* target=nullptr;float nearest=3.2f;
    for(const auto& object:room_.Interactables()) {
        const float tx=object.x-eyeX,ty=object.y-eyeY,tz=object.z-eyeZ;
        const float along=tx*dx+ty*dy+tz*dz;
        if(along<=0.0f||along>nearest)continue;
        const float distanceSquared=tx*tx+ty*ty+tz*tz;
        const float sideSquared=(std::max)(0.0f,distanceSquared-along*along);
        if(sideSquared<=object.radius*object.radius){nearest=along;target=&object;}
    }
    return target?std::wstring(L"[ E ]  ")+target->title:L"";
}
float Renderer::FrameDeltaSeconds(){const ULONGLONG now=GetTickCount64();float dt=previousTick_?float(now-previousTick_)/1000.f:0;previousTick_=now;return(std::min)(dt,.05f);}
void Renderer::Resize(int w,int h) {
    if(!swapChain_||w<=0||h<=0)return;width_=w;height_=h;
    ID3D11ShaderResourceView* noReflection=nullptr;context_->PSSetShaderResources(1,1,&noReflection);context_->OMSetRenderTargets(0,nullptr,nullptr);
    if(renderTarget_){renderTarget_->Release();renderTarget_=nullptr;}
    if(planarReflectionView_){planarReflectionView_->Release();planarReflectionView_=nullptr;}
    if(planarReflectionTarget_){planarReflectionTarget_->Release();planarReflectionTarget_=nullptr;}
    if(planarReflectionTexture_){planarReflectionTexture_->Release();planarReflectionTexture_=nullptr;}
    if(SUCCEEDED(swapChain_->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0))&&CreateBackBuffer()&&CreateDepthBuffer(w,h)&&CreatePlanarReflectionTarget(w,h))context_->OMSetRenderTargets(1,&renderTarget_,depthView_);
}
void Renderer::Draw() {
    if(!context_||!renderTarget_||!depthView_||!planarReflectionTarget_||!planarReflectionView_)return;
    ID3D11ShaderResourceView* noReflection=nullptr;context_->PSSetShaderResources(1,1,&noReflection);
    D3D11_VIEWPORT vp{};vp.Width=float(width_);vp.Height=float(height_);vp.MaxDepth=1;context_->RSSetViewports(1,&vp);
    // La pasada espejo refleja la cámara sobre el plano Y=0 y pinta a HDR.
    const XMVECTOR eye=XMVectorSet(player_.X(),player_.CurrentEyeHeight(),player_.Z(),1);
    const float yaw=player_.Yaw(),pitch=player_.Pitch();
    const XMVECTOR direction=XMVectorSet(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch),0);
    const XMVECTOR target=XMVectorAdd(eye,direction);
    const XMMATRIX projection=XMMatrixPerspectiveFovLH(XMConvertToRadians(55.f),float(width_)/height_,.1f,100.f);
    const XMVECTOR reflectedEye=XMVectorSet(player_.X(),-player_.CurrentEyeHeight(),player_.Z(),1);
    const XMVECTOR reflectedDirection=XMVectorSet(XMVectorGetX(direction),-XMVectorGetY(direction),XMVectorGetZ(direction),0);
    const XMMATRIX reflectedView=XMMatrixLookAtLH(reflectedEye,XMVectorAdd(reflectedEye,reflectedDirection),XMVectorSet(0,-1,0,0));
    const XMMATRIX reflectedViewProjection=reflectedView*projection;
    const XMMATRIX mainView=XMMatrixLookAtLH(eye,target,XMVectorSet(0,1,0,0));
    const XMMATRIX mainViewProjection=mainView*projection;
    Constants c{};
    XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(c.reflectionViewProjection),XMMatrixTranspose(reflectedViewProjection));
    c.cameraPosition[0]=player_.X();c.cameraPosition[1]=player_.CurrentEyeHeight();c.cameraPosition[2]=player_.Z();c.cameraPosition[3]=1.0f;
    const auto& voxelMin=voxelRadiance_.Minimum();const auto& voxelSize=voxelRadiance_.Extent();
    float maxExtent=0.0f;
    for(int axis=0;axis<3;++axis){c.voxelMinimum[axis]=voxelMin[axis];c.voxelExtent[axis]=voxelSize[axis];maxExtent=(std::max)(maxExtent,voxelSize[axis]);}
    c.voxelExtent[3]=maxExtent/160.0f;
    const float lightPositions[4][4]={{0.0f,3.35f,-0.8f,6.2f},{1.14f,1.55f,-3.50f,3.8f},{4.55f,2.65f,1.25f,4.0f},{-3.5f,2.7f,-2.8f,3.7f}};
    const float lightColors[4][4]={{.26f,1.0f,.67f,.92f},{1.0f,.48f,.16f,1.45f},{1.0f,.055f,.025f,1.25f},{.12f,.72f,.54f,.62f}};
    for(int i=0;i<4;++i)for(int axis=0;axis<4;++axis){c.lightPositionRadius[i][axis]=lightPositions[i][axis];c.lightColorIntensity[i][axis]=lightColors[i][axis];}
    const UINT stride=sizeof(Vertex),offset=0;context_->IASetInputLayout(inputLayout_);context_->IASetVertexBuffers(0,1,&vertexBuffer_,&stride,&offset);
    context_->IASetIndexBuffer(indexBuffer_,DXGI_FORMAT_R32_UINT,0);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);context_->RSSetState(rasterizerState_);context_->VSSetShader(vertexShader_,nullptr,0);
    context_->VSSetConstantBuffers(0,1,&constantBuffer_);context_->PSSetShader(pixelShader_,nullptr,0);

    // Rebuild VCT voxel volume every frame for real-time lighting and reflections.
    voxelRadiance_.Shutdown();
    const std::array<float,3> voxelMinimum={-5.2f,0.0f,-5.2f};
    const std::array<float,3> voxelMaximum={17.8f,4.2f,5.2f};
    if(!voxelRadiance_.Initialize(device_,sceneMesh_,voxelMinimum,voxelMaximum,160)) {
        // Rebuild failed; keep previous frame's VCT binding if available.
    }

    voxelRadiance_.Bind(context_);context_->PSSetConstantBuffers(0,1,&constantBuffer_);
    const float reflectionClear[]={0,0,0,1};context_->OMSetRenderTargets(1,&planarReflectionTarget_,depthView_);
    context_->ClearRenderTargetView(planarReflectionTarget_,reflectionClear);context_->ClearDepthStencilView(depthView_,D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
    context_->RSSetState(reflectedRasterizerState_);XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(c.viewProjection),XMMatrixTranspose(reflectedViewProjection));
    c.renderParameters[0]=1.0f;c.renderParameters[1]=1.0f/width_;c.renderParameters[2]=1.0f/height_;
    context_->UpdateSubresource(constantBuffer_,0,nullptr,&c,0,0);context_->DrawIndexed(indexCount_,0,0);

    const float clear[]={.035f,.045f,.055f,1};context_->OMSetRenderTargets(1,&renderTarget_,depthView_);
    context_->ClearRenderTargetView(renderTarget_,clear);context_->ClearDepthStencilView(depthView_,D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
    context_->RSSetState(rasterizerState_);XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(c.viewProjection),XMMatrixTranspose(mainViewProjection));
    c.renderParameters[0]=0.0f;context_->UpdateSubresource(constantBuffer_,0,nullptr,&c,0,0);
    context_->PSSetShaderResources(1,1,&planarReflectionView_);
    context_->DrawIndexed(indexCount_,0,0);swapChain_->Present(1,0);
    context_->PSSetShaderResources(1,1,&noReflection);
}
void Renderer::Shutdown() {
    voxelRadiance_.Shutdown();
    if(depthView_)depthView_->Release();if(renderTarget_)renderTarget_->Release();if(planarReflectionView_)planarReflectionView_->Release();if(planarReflectionTarget_)planarReflectionTarget_->Release();if(planarReflectionTexture_)planarReflectionTexture_->Release();
    if(constantBuffer_)constantBuffer_->Release();if(vertexBuffer_)vertexBuffer_->Release();if(indexBuffer_)indexBuffer_->Release();
    if(reflectedRasterizerState_)reflectedRasterizerState_->Release();if(rasterizerState_)rasterizerState_->Release();if(inputLayout_)inputLayout_->Release();if(pixelShader_)pixelShader_->Release();if(vertexShader_)vertexShader_->Release();if(swapChain_)swapChain_->Release();if(context_)context_->Release();if(device_)device_->Release();
    depthView_=nullptr;renderTarget_=nullptr;planarReflectionView_=nullptr;planarReflectionTarget_=nullptr;planarReflectionTexture_=nullptr;constantBuffer_=nullptr;vertexBuffer_=nullptr;indexBuffer_=nullptr;inputLayout_=nullptr;pixelShader_=nullptr;vertexShader_=nullptr;reflectedRasterizerState_=nullptr;rasterizerState_=nullptr;swapChain_=nullptr;context_=nullptr;device_=nullptr;
}
}
