#pragma once
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Computer(float x,float baseY,float z,float width,float height,float depth,const float body[4],const float screen[4],float screenDirection=1.0f);
}
