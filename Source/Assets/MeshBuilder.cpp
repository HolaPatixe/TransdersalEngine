#include "MeshBuilder.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Transdersal {
namespace {
Vertex MakeVertex(float x,float y,float z,float nx,float ny,float nz,const float color[4],float u=0.0f,float v=0.0f) {
    return {{x,y,z},{nx,ny,nz},{color[0],color[1],color[2],color[3]},{u,v}};
}
void AddFace(MeshData& mesh,const Vertex& a,const Vertex& b,const Vertex& c,const Vertex& d) {
    const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(),{a,b,c,d});
    mesh.indices.insert(mesh.indices.end(),{base,base+1,base+2,base,base+2,base+3});
}
std::uint32_t RandomStep(std::uint32_t& state) {
    state=state*1664525u+1013904223u;
    return state;
}
}

MeshData MeshBuilder::Plane(float halfExtent,const float color[4]) {
    MeshData mesh;
    mesh.vertices={
        MakeVertex(-halfExtent,0,-halfExtent,0,1,0,color,0.0f,0.0f),
        MakeVertex( halfExtent,0,-halfExtent,0,1,0,color,1.0f,0.0f),
        MakeVertex( halfExtent,0, halfExtent,0,1,0,color,1.0f,1.0f),
        MakeVertex(-halfExtent,0, halfExtent,0,1,0,color,0.0f,1.0f)
    };
    // El orden deja la cara visible desde arriba.
    mesh.indices={0,3,2,0,2,1};
    return mesh;
}

MeshData MeshBuilder::Box(float cx,float cy,float cz,float sx,float sy,float sz,const float color[4]) {
    MeshData mesh;
    const float x0=cx-sx*.5f,x1=cx+sx*.5f,y0=cy-sy*.5f,y1=cy+sy*.5f,z0=cz-sz*.5f,z1=cz+sz*.5f;
    // Cada cara usa vértices propios para mantener normales planas en los bordes.
    AddFace(mesh,MakeVertex(x0,y0,z0,0,0,-1,color,0,1),MakeVertex(x0,y1,z0,0,0,-1,color,0,0),MakeVertex(x1,y1,z0,0,0,-1,color,1,0),MakeVertex(x1,y0,z0,0,0,-1,color,1,1));
    AddFace(mesh,MakeVertex(x1,y0,z0,1,0,0,color,0,1),MakeVertex(x1,y1,z0,1,0,0,color,0,0),MakeVertex(x1,y1,z1,1,0,0,color,1,0),MakeVertex(x1,y0,z1,1,0,0,color,1,1));
    AddFace(mesh,MakeVertex(x1,y0,z1,0,0,1,color,0,1),MakeVertex(x1,y1,z1,0,0,1,color,0,0),MakeVertex(x0,y1,z1,0,0,1,color,1,0),MakeVertex(x0,y0,z1,0,0,1,color,1,1));
    AddFace(mesh,MakeVertex(x0,y0,z1,-1,0,0,color,0,1),MakeVertex(x0,y1,z1,-1,0,0,color,0,0),MakeVertex(x0,y1,z0,-1,0,0,color,1,0),MakeVertex(x0,y0,z0,-1,0,0,color,1,1));
    AddFace(mesh,MakeVertex(x0,y1,z0,0,1,0,color,0,0),MakeVertex(x0,y1,z1,0,1,0,color,0,1),MakeVertex(x1,y1,z1,0,1,0,color,1,1),MakeVertex(x1,y1,z0,0,1,0,color,1,0));
    AddFace(mesh,MakeVertex(x0,y0,z0,0,-1,0,color,0,1),MakeVertex(x1,y0,z0,0,-1,0,color,1,1),MakeVertex(x1,y0,z1,0,-1,0,color,1,0),MakeVertex(x0,y0,z1,0,-1,0,color,0,0));
    return mesh;
}

MeshData MeshBuilder::UvSphere(float cx,float cy,float cz,float radius,unsigned int slices,unsigned int stacks,const float color[4]) {
    MeshData mesh;
    slices=(std::max)(3u,slices);stacks=(std::max)(2u,stacks);
    constexpr float pi=3.14159265358979323846f;
    for(unsigned int stack=0;stack<=stacks;++stack) {
        const float v=static_cast<float>(stack)/stacks,latitude=v*pi;
        const float ring=std::sin(latitude),ny=std::cos(latitude);
        for(unsigned int slice=0;slice<=slices;++slice) {
            const float u=static_cast<float>(slice)/slices,longitude=u*2*pi;
            const float nx=ring*std::cos(longitude),nz=ring*std::sin(longitude);
            mesh.vertices.push_back(MakeVertex(cx+radius*nx,cy+radius*ny,cz+radius*nz,nx,ny,nz,color,u,v));
        }
    }
    for(unsigned int stack=0;stack<stacks;++stack) {
        for(unsigned int slice=0;slice<slices;++slice) {
            const std::uint32_t a=stack*(slices+1)+slice,b=a+slices+1;
            // Orden antihorario visto desde fuera (normales orientadas hacia el exterior).
            mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
        }
    }
    return mesh;
}

MeshData MeshBuilder::Cylinder(float cx,float cy,float cz,float radius,float height,unsigned int slices,const float color[4]) {
    MeshData mesh;
    slices=(std::max)(3u,slices);
    constexpr float pi=3.14159265358979323846f;
    const float halfHeight=height*.5f;
    for(unsigned int slice=0;slice<=slices;++slice) {
        const float u=static_cast<float>(slice)/slices,angle=u*2*pi;
        const float nx=std::cos(angle),nz=std::sin(angle);
        mesh.vertices.push_back(MakeVertex(cx+radius*nx,cy-halfHeight,cz+radius*nz,nx,0,nz,color,u,1.0f));
        mesh.vertices.push_back(MakeVertex(cx+radius*nx,cy+halfHeight,cz+radius*nz,nx,0,nz,color,u,0.0f));
    }
    for(unsigned int slice=0;slice<slices;++slice) {
        const std::uint32_t a=slice*2;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,a+2,a+1,a+3,a+2});
    }
    const auto addCap=[&](float y,float ny,bool flip) {
        const std::uint32_t center=static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(MakeVertex(cx,y,cz,0,ny,0,color,0.5f,0.5f));
        for(unsigned int slice=0;slice<=slices;++slice) {
            const float u=static_cast<float>(slice)/slices,angle=u*2*pi;
            const float nx=std::cos(angle),nz=std::sin(angle);
            mesh.vertices.push_back(MakeVertex(cx+radius*nx,y,cz+radius*nz,0,ny,0,color,
                0.5f+0.5f*nx,0.5f+0.5f*nz));
        }
        for(unsigned int slice=0;slice<slices;++slice) {
            const std::uint32_t a=center+1+slice,b=center+2+slice;
            if(flip) mesh.indices.insert(mesh.indices.end(),{center,b,a});
            else mesh.indices.insert(mesh.indices.end(),{center,a,b});
        }
    };
    addCap(cy+halfHeight,1.0f,false);
    addCap(cy-halfHeight,-1.0f,true);
    return mesh;
}

MeshData MeshBuilder::Pipe(const std::vector<MeshPoint>& points,float outerRadius,float wallThickness,unsigned int radialSegments,const float color[4]) {
    return Pipe(points,outerRadius,wallThickness,radialSegments,color,false);
}

MeshData MeshBuilder::Pipe(const std::vector<MeshPoint>& points,float outerRadius,float wallThickness,unsigned int radialSegments,const float color[4],bool capEnds) {
    MeshData mesh;
    if(points.size()<2||outerRadius<=0.0f||wallThickness<=0.0f||wallThickness>=outerRadius)return mesh;
    radialSegments=(std::max)(3u,radialSegments);
    std::vector<MeshPoint> cleanPoints;
    cleanPoints.reserve(points.size());
    for(const auto& pt:points){
        if(cleanPoints.empty()){cleanPoints.push_back(pt);continue;}
        const float dx=pt.x-cleanPoints.back().x,dy=pt.y-cleanPoints.back().y,dz=pt.z-cleanPoints.back().z;
        if(dx*dx+dy*dy+dz*dz>1e-8f)cleanPoints.push_back(pt);
    }
    if(cleanPoints.size()<2)return mesh;

    const std::size_t pointCount=cleanPoints.size();
    constexpr float pi=3.14159265358979323846f;
    const float innerRadius=outerRadius-wallThickness;

    std::vector<float> accumDist(pointCount,0.0f);
    for(std::size_t i=1;i<pointCount;++i){
        const float dx=cleanPoints[i].x-cleanPoints[i-1].x;
        const float dy=cleanPoints[i].y-cleanPoints[i-1].y;
        const float dz=cleanPoints[i].z-cleanPoints[i-1].z;
        accumDist[i]=accumDist[i-1]+std::sqrt(dx*dx+dy*dy+dz*dz);
    }
    const float totalLen=(std::max)(1e-5f,accumDist.back());

    struct Frame{float tx,ty,tz,ux,uy,uz,vx,vy,vz;};
    std::vector<Frame> frames(pointCount);
    for(std::size_t i=0;i<pointCount;++i) {
        const std::size_t previous=i==0?i:i-1,next=i+1==pointCount?i:i+1;
        float tx=cleanPoints[next].x-cleanPoints[previous].x;
        float ty=cleanPoints[next].y-cleanPoints[previous].y;
        float tz=cleanPoints[next].z-cleanPoints[previous].z;
        const float tLen=std::sqrt(tx*tx+ty*ty+tz*tz);
        if(tLen<1e-6f)return MeshData{};
        tx/=tLen;ty/=tLen;tz/=tLen;
        float ax=0.0f,ay=1.0f,az=0.0f;
        if(std::abs(ty)>0.95f){ax=1.0f;ay=0.0f;}
        float ux=ay*tz-az*ty,uy=az*tx-ax*tz,uz=ax*ty-ay*tx;
        const float uLen=std::sqrt(ux*ux+uy*uy+uz*uz);
        ux/=uLen;uy/=uLen;uz/=uLen;
        const float vx=ty*uz-tz*uy,vy=tz*ux-tx*uz,vz=tx*uy-ty*ux;
        frames[i]={tx,ty,tz,ux,uy,uz,vx,vy,vz};
    }

    for(std::size_t i=0;i<pointCount;++i) {
        const auto& f=frames[i];
        const float vCoord=accumDist[i]/totalLen;
        for(unsigned int side=0;side<=radialSegments;++side) {
            const float uCoord=static_cast<float>(side)/radialSegments;
            const float angle=2.0f*pi*uCoord,cs=std::cos(angle),sn=std::sin(angle);
            const float nx=f.ux*cs+f.vx*sn,ny=f.uy*cs+f.vy*sn,nz=f.uz*cs+f.vz*sn;
            mesh.vertices.push_back(MakeVertex(
                cleanPoints[i].x+outerRadius*nx,
                cleanPoints[i].y+outerRadius*ny,
                cleanPoints[i].z+outerRadius*nz,nx,ny,nz,color,uCoord,vCoord));
        }
    }
    const auto ring=radialSegments+1;
    const std::uint32_t innerBase=static_cast<std::uint32_t>(mesh.vertices.size());
    const float innerColor[]={color[0]*0.62f,color[1]*0.62f,color[2]*0.62f,color[3]};
    for(std::size_t i=0;i<pointCount;++i) {
        const auto& f=frames[i];
        const float vCoord=accumDist[i]/totalLen;
        for(unsigned int side=0;side<=radialSegments;++side) {
            const float uCoord=static_cast<float>(side)/radialSegments;
            const float angle=2.0f*pi*uCoord,cs=std::cos(angle),sn=std::sin(angle);
            const float nx=f.ux*cs+f.vx*sn,ny=f.uy*cs+f.vy*sn,nz=f.uz*cs+f.vz*sn;
            mesh.vertices.push_back(MakeVertex(
                cleanPoints[i].x+innerRadius*nx,
                cleanPoints[i].y+innerRadius*ny,
                cleanPoints[i].z+innerRadius*nz,-nx,-ny,-nz,innerColor,uCoord,vCoord));
        }
    }
    for(std::size_t i=0;i+1<pointCount;++i)for(unsigned int side=0;side<radialSegments;++side) {
        const std::uint32_t a=static_cast<std::uint32_t>(i*ring+side),b=a+ring;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
        const std::uint32_t ia=innerBase+static_cast<std::uint32_t>(i*ring+side),ib=ia+ring;
        mesh.indices.insert(mesh.indices.end(),{ia,ib,ia+1,ia+1,ib,ib+1});
    }

    if(capEnds) {
        auto addCap=[&](std::size_t idx,float sign) {
            const auto& f=frames[idx];
            const float nx=f.tx*sign,ny=f.ty*sign,nz=f.tz*sign;
            const std::uint32_t capBase=static_cast<std::uint32_t>(mesh.vertices.size());
            for(unsigned int side=0;side<=radialSegments;++side) {
                const float uCoord=static_cast<float>(side)/radialSegments;
                const float angle=2.0f*pi*uCoord,cs=std::cos(angle),sn=std::sin(angle);
                const float rx=f.ux*cs+f.vx*sn,ry=f.uy*cs+f.vy*sn,rz=f.uz*cs+f.vz*sn;
                mesh.vertices.push_back(MakeVertex(cleanPoints[idx].x+outerRadius*rx,cleanPoints[idx].y+outerRadius*ry,cleanPoints[idx].z+outerRadius*rz,nx,ny,nz,color,uCoord,1.0f));
                mesh.vertices.push_back(MakeVertex(cleanPoints[idx].x+innerRadius*rx,cleanPoints[idx].y+innerRadius*ry,cleanPoints[idx].z+innerRadius*rz,nx,ny,nz,color,uCoord,0.0f));
            }
            for(unsigned int side=0;side<radialSegments;++side) {
                const std::uint32_t o0=capBase+side*2,i0=o0+1,o1=o0+2,i1=o0+3;
                if(sign<0.0f) mesh.indices.insert(mesh.indices.end(),{o0,i0,o1,o1,i0,i1});
                else mesh.indices.insert(mesh.indices.end(),{o0,o1,i0,o1,i1,i0});
            }
        };
        addCap(0,-1.0f);
        addCap(pointCount-1,1.0f);
    }
    return mesh;
}

MeshData MeshBuilder::Rock(float cx,float cy,float cz,float radius,unsigned int slices,unsigned int stacks,float roughness,unsigned int seed,const float color[4]) {
    slices=(std::max)(3u,slices);stacks=(std::max)(2u,stacks);
    roughness=(std::max)(0.0f,(std::min)(0.9f,roughness));
    constexpr float pi=3.14159265358979323846f;
    MeshData mesh;
    const float seedOffset=static_cast<float>(seed%10000u)*0.0017f;
    for(unsigned int stack=0;stack<=stacks;++stack) {
        const float v=static_cast<float>(stack)/stacks,latitude=pi*v,ring=std::sin(latitude),ny=std::cos(latitude);
        for(unsigned int slice=0;slice<=slices;++slice) {
            const float u=static_cast<float>(slice)/slices,longitude=2*pi*u;
            const float nx=ring*std::cos(longitude),nz=ring*std::sin(longitude);
            const float broad=std::sin(nx*5.2f+seedOffset)*std::sin(ny*4.7f-seedOffset*1.3f)*std::sin(nz*5.8f+seedOffset*.7f);
            const float detail=std::sin(nx*13.1f-seedOffset)*std::sin(ny*11.7f+seedOffset*.4f)*std::sin(nz*14.3f-seedOffset*.8f);
            const float fine=std::sin(nx*25.0f+seedOffset*.3f)*std::sin(ny*21.0f-seedOffset*.5f)*std::sin(nz*23.0f+seedOffset);
            const float noise=broad*.58f+detail*.29f+fine*.13f;
            const float shape=1.0f+roughness*noise;
            mesh.vertices.push_back(MakeVertex(cx+radius*shape*nx,cy+radius*shape*ny,cz+radius*shape*nz,nx,ny,nz,color,u,v));
        }
    }
    for(unsigned int stack=0;stack<stacks;++stack)for(unsigned int slice=0;slice<slices;++slice) {
        const std::uint32_t a=stack*(slices+1)+slice,b=a+slices+1;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
    }
    std::vector<float> normalSums(mesh.vertices.size()*3,0.0f);
    for(std::size_t i=0;i<mesh.indices.size();i+=3) {
        const auto ia=mesh.indices[i],ib=mesh.indices[i+1],ic=mesh.indices[i+2];
        const auto& a=mesh.vertices[ia].position;const auto& b=mesh.vertices[ib].position;const auto& c=mesh.vertices[ic].position;
        const float ux=b[0]-a[0],uy=b[1]-a[1],uz=b[2]-a[2],vx=c[0]-a[0],vy=c[1]-a[1],vz=c[2]-a[2];
        const float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
        for(const auto index:{ia,ib,ic}){normalSums[index*3]+=nx;normalSums[index*3+1]+=ny;normalSums[index*3+2]+=nz;}
    }
    for(std::size_t i=0;i<mesh.vertices.size();++i){const float x=normalSums[i*3],y=normalSums[i*3+1],z=normalSums[i*3+2],length=std::sqrt(x*x+y*y+z*z);if(length>1e-6f){mesh.vertices[i].normal[0]=x/length;mesh.vertices[i].normal[1]=y/length;mesh.vertices[i].normal[2]=z/length;}}
    return mesh;
}

MeshData MeshBuilder::CrackedWall(float width,float height,unsigned int segments,unsigned int branches,float jaggedness,const float wallColor[4],const float crackColor[4],unsigned int seed) {
    segments=(std::max)(2u,segments);jaggedness=(std::max)(0.0f,(std::min)(0.45f,jaggedness));
    MeshData mesh;const float half=width*.5f;
    AddFace(mesh,MakeVertex(-half,0,0,0,0,-1,wallColor,0,1),MakeVertex(-half,height,0,0,0,-1,wallColor,0,0),
        MakeVertex(half,height,0,0,0,-1,wallColor,1,0),MakeVertex(half,0,0,0,0,-1,wallColor,1,1));
    std::uint32_t state=seed?seed:1u;const std::uint32_t base=static_cast<std::uint32_t>(mesh.vertices.size());
    for(unsigned int i=0;i<=segments;++i) {
        const float t=static_cast<float>(i)/segments;
        const float noise=(static_cast<float>(RandomStep(state)&0xffffu)/32767.5f)-1.0f;
        const float x=noise*jaggedness*width;
        const float taper=(i==0||i==segments)?0.002f:0.012f*width;
        const float y=t*height,z=-0.015f;
        mesh.vertices.push_back(MakeVertex(x-taper,y,z,0,0,-1,crackColor,0.0f,t));
        mesh.vertices.push_back(MakeVertex(x+taper,y,z,0,0,-1,crackColor,1.0f,t));
    }
    for(unsigned int i=0;i<segments;++i) {
        const std::uint32_t a=base+i*2,b=a+1,c=a+3,d=a+2;
        mesh.indices.insert(mesh.indices.end(),{a,d,c,a,c,b});
    }
    for(unsigned int branch=0;branch<branches;++branch) {
        const unsigned int start=1+RandomStep(state)%(segments-1);
        const unsigned int length=(std::max)(2u,segments/4);
        const float startT=static_cast<float>(start)/segments;
        const float startX=(mesh.vertices[base+start*2].position[0]+mesh.vertices[base+start*2+1].position[0])*.5f;
        const float direction=(RandomStep(state)&1u)?1.0f:-1.0f;
        const std::uint32_t branchBase=static_cast<std::uint32_t>(mesh.vertices.size());
        for(unsigned int step=0;step<=length;++step) {
            const float t=static_cast<float>(step)/length;
            const float jitter=(static_cast<float>(RandomStep(state)&0xffffu)/32767.5f)-1.0f;
            const float x=startX+direction*jaggedness*width*t+jitter*jaggedness*width*.2f;
            const float y=std::min(height-0.01f,startT*height+t*height*.22f);
            const float halfWidth=.006f*width*(1.0f-t)+.001f;
            mesh.vertices.push_back(MakeVertex(x-halfWidth,y,-0.016f,0,0,-1,crackColor,0.0f,t));
            mesh.vertices.push_back(MakeVertex(x+halfWidth,y,-0.016f,0,0,-1,crackColor,1.0f,t));
        }
        for(unsigned int step=0;step<length;++step){const std::uint32_t a=branchBase+step*2,b=a+1,c=a+3,d=a+2;mesh.indices.insert(mesh.indices.end(),{a,d,c,a,c,b});}
    }
    return mesh;
}

MeshData MeshBuilder::ReliefWall(float width,float height,unsigned int sx,unsigned int sy,float relief,const float color[4],unsigned int seed) {
    MeshData mesh;sx=(std::max)(2u,sx);sy=(std::max)(2u,sy);
    const float phase=static_cast<float>(seed%997u)*.071f;
    for(unsigned int y=0;y<=sy;++y)for(unsigned int x=0;x<=sx;++x){
        const float u=static_cast<float>(x)/sx,v=static_cast<float>(y)/sy;
        const float px=(u-.5f)*width,py=v*height;
        const float broad=std::sin(px*2.3f+phase)*std::sin(py*1.8f-phase*.7f);
        const float medium=std::sin(px*7.1f-py*3.4f+phase*1.3f)*std::sin(py*5.6f+phase);
        const float fine=std::sin(px*17.0f+py*11.0f+phase*.4f);
        const float h=relief*(broad*.48f+medium*.27f+fine*.08f);
        const float dhx=relief*(1.1f*std::cos(px*2.3f+phase)*std::sin(py*1.8f-phase*.7f)+1.92f*std::cos(px*7.1f-py*3.4f+phase*1.3f)*std::sin(py*5.6f+phase)+1.36f*std::cos(px*17.0f+py*11.0f+phase*.4f));
        const float dhy=relief*(.864f*std::sin(px*2.3f+phase)*std::cos(py*1.8f-phase*.7f)-.918f*std::cos(px*7.1f-py*3.4f+phase*1.3f)*std::sin(py*5.6f+phase)+1.1f*std::sin(px*7.1f-py*3.4f+phase*1.3f)*std::cos(py*5.6f+phase)+.88f*std::cos(px*17.0f+py*11.0f+phase*.4f));
        float nx=-dhx,ny=-dhy,nz=1;const float n=std::sqrt(nx*nx+ny*ny+nz*nz);nx/=n;ny/=n;nz/=n;
        mesh.vertices.push_back(MakeVertex(px,py,h,nx,ny,nz,color,u,1.0f-v));
    }
    for(unsigned int y=0;y<sy;++y)for(unsigned int x=0;x<sx;++x){const std::uint32_t a=y*(sx+1)+x,b=a+1,c=a+sx+2,d=a+sx+1;mesh.indices.insert(mesh.indices.end(),{a,b,c,a,c,d});}
    return mesh;
}

void MeshBuilder::Append(MeshData& destination,const MeshData& source) {
    const auto offset=static_cast<std::uint32_t>(destination.vertices.size());
    destination.vertices.insert(destination.vertices.end(),source.vertices.begin(),source.vertices.end());
    destination.indices.reserve(destination.indices.size()+source.indices.size());
    for(const auto index:source.indices)destination.indices.push_back(offset+index);
}
}
