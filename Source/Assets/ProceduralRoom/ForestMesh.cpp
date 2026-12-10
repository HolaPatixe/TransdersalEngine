#include "ForestMesh.h"
#include "RoomMeshTypes.h"
#include <cmath>
#include <cstdint>

namespace Lost::Meshes {
namespace {
void AppendCone(MeshData& mesh,float x,float baseY,float z,float radius,float height,const float color[4],unsigned int sides=9) {
    constexpr float tau=6.28318530718f;
    const std::uint32_t start=static_cast<std::uint32_t>(mesh.vertices.size());
    for(unsigned int i=0;i<sides;++i) {
        const float a=tau*static_cast<float>(i)/sides,b=tau*static_cast<float>(i+1)/sides;
        const float ax=x+std::cos(a)*radius,az=z+std::sin(a)*radius;
        const float bx=x+std::cos(b)*radius,bz=z+std::sin(b)*radius;
        float ux=-std::cos(a)-std::cos(b),uy=radius/height,uz=-std::sin(a)-std::sin(b);
        const float length=std::sqrt(ux*ux+uy*uy+uz*uz);ux/=length;uy/=length;uz/=length;
        mesh.vertices.push_back({{ax,baseY,az},{ux,uy,uz},{color[0],color[1],color[2],color[3]}});
        mesh.vertices.push_back({{x,baseY+height,z},{ux,uy,uz},{color[0],color[1],color[2],color[3]}});
        mesh.vertices.push_back({{bx,baseY,bz},{ux,uy,uz},{color[0]*.82f,color[1]*.82f,color[2]*.82f,color[3]}});
        mesh.indices.insert(mesh.indices.end(),{start+i*3,start+i*3+1,start+i*3+2});
    }
}
void AddTree(MeshData& mesh,float x,float z,float height,unsigned int variant) {
    constexpr float barkA[]={.13f,.105f,.075f,1},barkB[]={.19f,.15f,.105f,1};
    const float* bark=(variant%2)?barkA:barkB;
    const float trunkHeight=height*.66f;
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,trunkHeight*.5f,z,.13f+height*.012f,trunkHeight,.13f+height*.012f,bark));
    const float greens[5][4]={{.018f,.061f,.047f,1},{.027f,.088f,.061f,1},{.036f,.112f,.072f,1},{.05f,.14f,.083f,1},{.068f,.17f,.095f,1}};
    const float scale=.86f+static_cast<float>((variant*37u)%17u)*.018f;
    // Overlapping boughs form a full, uneven conifer silhouette instead of a bare cone.
    for(unsigned int tier=0;tier<4;++tier) {
        const float base=trunkHeight*.28f+tier*height*.145f;
        const float radius=(.62f-tier*.095f)*scale*height/3.5f;
        AppendCone(mesh,x,base,z,radius,height*.48f,greens[(tier+variant)%5],12);
        const float phase=static_cast<float>((variant*13u+tier*7u)%31u)*.11f;
        for(unsigned int branch=0;branch<6;++branch) {
            const float a=phase+branch*1.04719755f;
            const float bx=x+std::cos(a)*radius*.48f,bz=z+std::sin(a)*radius*.48f;
            MeshBuilder::Append(mesh,MeshBuilder::Pipe({{x,base+height*.10f,z},{bx,base+height*.20f,bz},{bx+std::cos(a)*radius*.20f,base+height*.28f,bz+std::sin(a)*radius*.20f}},.035f,.018f,7,greens[(tier+variant)%5]));
        }
    }
    const float moss[]={.11f,.19f,.12f,1};
    MeshBuilder::Append(mesh,MeshBuilder::UvSphere(x,trunkHeight*.72f,z,.15f,9,6,moss));
}
}

MeshData Forest() {
    MeshData mesh;
    constexpr float distantSky[]={.055f,.105f,.105f,1};
    constexpr float nearSky[]={.035f,.075f,.065f,1};
    constexpr float treePositions[][3]={{13.15f,-4.7f,3.7f},{13.0f,-2.8f,3.1f},{13.25f,-.7f,4.0f},{13.1f,1.4f,3.4f},{13.3f,3.4f,3.8f},{13.2f,4.8f,3.0f},
        {14.45f,-4.2f,3.3f},{14.7f,-2.2f,4.0f},{14.4f,.1f,3.5f},{14.8f,2.2f,4.1f},{14.5f,4.3f,3.4f},
        {16.0f,-4.7f,4.0f},{16.3f,-3.0f,3.3f},{16.0f,-1.2f,3.7f},{16.4f,.8f,3.2f},{16.1f,2.7f,4.1f},{16.4f,4.5f,3.6f}};
    MeshBuilder::Append(mesh,MeshBuilder::Box(17.35f,2.0f,0,.12f,4.0f,10.2f,distantSky));
    MeshBuilder::Append(mesh,MeshBuilder::Box(12.88f,2.0f,0,.12f,4.0f,10.2f,nearSky));
    for(float z:{-4.8f,-2.4f,0.0f,2.4f,4.8f}) {
        constexpr float undergrowth[]={.025f,.065f,.044f,1};
        MeshBuilder::Append(mesh,MeshBuilder::UvSphere(15.4f,.55f,z,.8f,12,7,undergrowth));
    }
    unsigned int id=0;
    for(const auto& tree:treePositions)AddTree(mesh,tree[0],tree[1],tree[2],id++);
    return mesh;
}
}
