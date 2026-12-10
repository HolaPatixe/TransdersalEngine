#include "DeskMesh.h"
#include "RoomMeshTypes.h"
#include <algorithm>
namespace Lost::Meshes {
MeshData Desk(float x,float topY,float z,float width,float depth,float topThickness,float legHeight,const float color[4]) {
    MeshData mesh;
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,topY-topThickness*.5f,z,width,topThickness,depth,color));
    const float legColor[]={color[0]*.82f,color[1]*.82f,color[2]*.82f,color[3]};
    const float inset=(std::min)(.12f,width*.12f);
    for(float px:{x-width*.5f+inset,x+width*.5f-inset})
        for(float pz:{z-depth*.5f+inset,z+depth*.5f-inset})
            MeshBuilder::Append(mesh,MeshBuilder::Box(px,legHeight*.5f,pz,(std::max)(.07f,width*.045f),legHeight,(std::max)(.07f,depth*.055f),legColor));
    // Apron rails, recessed drawer fronts, pulls and rounded feet give the desk depth.
    const float front=z-depth*.5f;
    MeshBuilder::Append(mesh,MeshBuilder::Box(x,topY-.18f,front+.12f,width*.78f,.20f,.10f,legColor));
    const float drawerColor[]={color[0]*.72f,color[1]*.68f,color[2]*.62f,color[3]};
    for(float dx:{-width*.24f,width*.24f}) {
        MeshBuilder::Append(mesh,MeshBuilder::Box(x+dx,topY-.18f,front+.055f,width*.34f,.13f,.025f,drawerColor));
        MeshBuilder::Append(mesh,MeshBuilder::UvSphere(x+dx,topY-.18f,front+.027f,.025f,8,5,legColor));
    }
    for(float px:{x-width*.5f+inset,x+width*.5f-inset})for(float pz:{z-depth*.5f+inset,z+depth*.5f-inset})
        MeshBuilder::Append(mesh,MeshBuilder::UvSphere(px,legHeight*.035f,pz,.07f,8,5,legColor));
    return mesh;
}
}
