#pragma once

#include "../Mesh.h"
#include "../MeshBuilder.h"

// Compatibility aliases for the preserved room mesh generators. They now use
// the engine's single shared mesh data and builder implementation.
namespace Lost {
using Transdersal::MeshData;
using Transdersal::MeshBuilder;
using Transdersal::MeshPoint;
using Transdersal::Vertex;
}
