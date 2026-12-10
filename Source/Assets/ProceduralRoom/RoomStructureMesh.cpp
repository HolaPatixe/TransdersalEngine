#include "RoomStructureMesh.h"
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Crate(float x,float baseY,float z,float width,float height,float depth,const float color[4]) {
    MeshData mesh;
    const float face[]={color[0]*.78f,color[1]*.72f,color[2]*.66f,color[3]};
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.5f,z,width,height,depth,color));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.5f,z-depth*.5f-.012f,width*.76f,height*.72f,.022f,face));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.5f,z-depth*.5f-.027f,.035f,height*.58f,.018f,color));
    return mesh;
}
MeshData Sconce(float x,float y,float z,const float metal[4],const float emitter[4]) {
    MeshData mesh;
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,y,z,.22f,.48f,.32f,metal));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x-.14f,y,z,.035f,.29f,.16f,emitter));
    for(float offset:{-.17f,.17f})MeshBuilder::Append(mesh,MeshBuilder::Box(x-.17f,y+offset,z,.04f,.035f,.24f,metal));
    return mesh;
}
}
