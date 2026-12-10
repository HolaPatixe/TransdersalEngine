#pragma once
#include "RoomMeshTypes.h"
namespace Lost::Meshes {
MeshData Crate(float x,float baseY,float z,float width,float height,float depth,const float color[4]);
MeshData Sconce(float wallX,float y,float z,const float metal[4],const float emitter[4]);
}
