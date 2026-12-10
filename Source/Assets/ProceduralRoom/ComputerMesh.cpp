#include "ComputerMesh.h"
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Computer(float x,float baseY,float z,float width,float height,float depth,const float body[4],const float screen[4],float screenDirection) {
    MeshData mesh;
    const float shell[]={body[0]*.74f,body[1]*.78f,body[2]*.76f,body[3]};
    const float bezel[]={body[0]*.35f,body[1]*.38f,body[2]*.37f,body[3]};
    const float radius=(std::min)(.09f,(std::min)(width,height)*.12f);
    // Rounded CRT shell made from a central body and softened corner caps.
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.50f,z,width-radius,height-radius,depth,shell));
    for(float sx:{-1.0f,1.0f})for(float sy:{-1.0f,1.0f})
        MeshBuilder::Append(mesh,MeshBuilder::UvSphere(x+sx*(width*.5f-radius*.55f),baseY+height*.5f+sy*(height*.5f-radius*.55f),z,radius,10,6,shell));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.52f,z+screenDirection*(depth*.5f+.012f),width*.79f,height*.59f,.035f,bezel));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.52f,z+screenDirection*(depth*.5f+.033f),width*.70f,height*.50f,.012f,screen));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.10f,z,.34f,.12f,depth*.62f,shell));
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,baseY+height*.035f,z,.52f,.055f,depth*.82f,body));
    const float indicator[]={.12f,.72f,.38f,1};
    MeshBuilder::Append(mesh,MeshBuilder::UvSphere(x+width*.34f,baseY+height*.16f,z+screenDirection*(depth*.5f+.01f),.025f,8,5,indicator));
    return mesh;
}
}
