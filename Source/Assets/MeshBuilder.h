#pragma once

#include "Mesh.h"
#include "../Core/ModuleApi.h"
#include <vector>

namespace Transdersal {
class TD_ASSETS_API MeshBuilder {
public:
    // Plano en XZ con cara superior visible desde +Y.
    static MeshData Plane(float halfExtent,const float color[4]);
    // Caja cerrada con normales planas por cara.
    static MeshData Box(float centerX,float centerY,float centerZ,
        float sizeX,float sizeY,float sizeZ,const float color[4]);
    // Esfera UV configurable; más segmentos producen una superficie más suave.
    static MeshData UvSphere(float centerX,float centerY,float centerZ,float radius,
        unsigned int slices,unsigned int stacks,const float color[4]);
    // Cilindro cerrado con tapa y base.
    static MeshData Cylinder(float centerX,float centerY,float centerZ,float radius,
        float height,unsigned int slices,const float color[4]);
    // Tubo hueco que sigue una lista de puntos 3D.
    static MeshData Pipe(const std::vector<MeshPoint>& centerline,float outerRadius,float wallThickness,
        unsigned int radialSegments,const float color[4]);
    static MeshData Pipe(const std::vector<MeshPoint>& centerline,float outerRadius,float wallThickness,
        unsigned int radialSegments,const float color[4],bool capEnds);
    // Roca desplazada con ruido continuo, subdivisiones y semilla reproducible.
    static MeshData Rock(float centerX,float centerY,float centerZ,float radius,
        unsigned int slices,unsigned int stacks,float roughness,unsigned int seed,const float color[4]);
    // Pared frontal con una grieta principal y ramificaciones.
    static MeshData CrackedWall(float width,float height,unsigned int crackSegments,
        unsigned int branches,float jaggedness,const float wallColor[4],const float crackColor[4],unsigned int seed);
    static MeshData ReliefWall(float width,float height,unsigned int segmentsX,unsigned int segmentsY,float relief,const float color[4],unsigned int seed);
    static void Append(MeshData& destination,const MeshData& source);
};
}
