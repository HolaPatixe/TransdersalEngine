#pragma once

#include "../Assets/ProceduralRoom/RoomMeshTypes.h"
#include <vector>

namespace Lost {
struct WorldCollider {
    float minX,maxX,minZ,maxZ;
};
struct RoomInteractable {
    const wchar_t* id;
    const wchar_t* title;
    const wchar_t* body;
    float x,y,z,radius;
    int clueIndex;
    wchar_t digit;
};

class ContainmentRoom {
public:
    MeshData BuildMesh() const;
    bool IsBlocked(float x,float z,float radius) const;
    const std::vector<RoomInteractable>& Interactables() const;
private:
    static void AddBox(MeshData& destination,float x,float y,float z,
        float width,float height,float depth,const float color[4]);
};
}
