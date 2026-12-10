#include "PrototypeFloor.h"
#include "../Assets/ProceduralRoom/RoomMeshTypes.h"
namespace Lost {
MeshData Floor::BuildMesh() const {
    constexpr float halfExtent=20.0f;
    constexpr float color[4]={0.34f,0.36f,0.37f,0.20f};
    return MeshBuilder::Plane(halfExtent,color);
}
}
