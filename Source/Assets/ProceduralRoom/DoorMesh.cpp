#include "DoorMesh.h"
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Door(float x,float y,float z,float width,float height,bool onXWall,const float frame[4],const float panel[4],const float indicator[4]) {
    MeshData mesh;
    const float depth=.055f,doorWidth=width-.24f,side=onXWall?1.0f:0.0f;
    const float frameWidth=.12f;
    if(onXWall) {
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,y,z,depth,height-.08f,doorWidth,panel));
        for(float offset:{-1.0f,1.0f})MeshBuilder::Append(mesh,MeshBuilder::Box(x+side*.03f,y,z+offset*width*.5f,depth*1.8f,height,frameWidth,frame));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x+side*.03f,y+height*.5f-.05f,z,depth*1.8f,.10f,width,frame));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x+side*.06f,y,z+doorWidth*.30f,depth*2.1f,.055f,.035f,indicator));
    } else {
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,y,z,width-.24f,height,depth,panel));
        for(float offset:{-1.0f,1.0f})MeshBuilder::Append(mesh,MeshBuilder::Box(x+offset*width*.5f,y,z,frameWidth,height,depth*1.8f,frame));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x,y+height*.5f-.05f,z,width,.10f,depth*1.8f,frame));
        MeshBuilder::Append(mesh,MeshBuilder::Box(x+doorWidth*.30f,y,z+depth*.6f,.055f,.035f,depth*2.1f,indicator));
    }
    return mesh;
}
}
