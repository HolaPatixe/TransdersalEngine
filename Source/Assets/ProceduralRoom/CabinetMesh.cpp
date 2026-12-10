#include "CabinetMesh.h"
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Cabinet(float x,float y,float z,float width,float height,float depth,const float color[4]) {
    MeshData mesh;
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,y,z,width,height,depth,color));
    const float drawer[]={color[0]*.68f,color[1]*.68f,color[2]*.68f,color[3]};
    const unsigned int count=height>1.25f?4u:3u;
    for(unsigned int i=0;i<count;++i) {
        const float drawerY=y-height*.5f+(static_cast<float>(i)+.5f)*(height/static_cast<float>(count));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,drawerY,z-depth*.5f-.012f,width*.86f,height/static_cast<float>(count)*.78f,.024f,drawer));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,drawerY,z-depth*.5f-.029f,width*.20f,.025f,.018f,color));
        const float handleColor[]={.38f,.42f,.38f,.30f};
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,drawerY,z-depth*.5f-.052f,width*.17f,.035f,.025f,handleColor));
        for(float side:{-.085f,.085f})MeshBuilder::Append(mesh,MeshBuilder::UvSphere(x+side*width,drawerY,z-depth*.5f-.052f,.018f,7,4,handleColor));
    }
    const float foot[]={color[0]*.48f,color[1]*.48f,color[2]*.48f,color[3]};
    for(float sx:{-1.0f,1.0f})for(float sz:{-1.0f,1.0f})MeshBuilder::Append(mesh,MeshBuilder::Box(x+sx*width*.42f,y-height*.5f-.035f,z+sz*depth*.40f,width*.12f,.07f,depth*.12f,foot));
    return mesh;
}
}
