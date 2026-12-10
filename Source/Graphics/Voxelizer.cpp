#include "Voxelizer.h"
#include <algorithm>
#include <cmath>

namespace Lost {
namespace {
float Edge(float ax,float ay,float bx,float by,float px,float py) {
    return (px-ax)*(by-ay)-(py-ay)*(bx-ax);
}
void WriteVoxel(std::vector<float>& accumulation,std::vector<unsigned int>& counts,
    unsigned int resolution,int x,int y,int z,const float color[3]) {
    if(x<0||y<0||z<0||x>=static_cast<int>(resolution)||y>=static_cast<int>(resolution)||z>=static_cast<int>(resolution))return;
    const std::size_t voxel=(static_cast<std::size_t>(z)*resolution+static_cast<unsigned int>(y))*resolution+static_cast<unsigned int>(x);
    const std::size_t offset=voxel*4;
    accumulation[offset]+=color[0];accumulation[offset+1]+=color[1];accumulation[offset+2]+=color[2];accumulation[offset+3]+=1.0f;
    ++counts[voxel];
}
}

VoxelVolumeData Voxelizer::Build(const MeshData& mesh,const std::array<float,3>& minimum,
    const std::array<float,3>& maximum,unsigned int resolution) {
    VoxelVolumeData result;result.minimum=minimum;resolution=(std::max)(8u,resolution);
    for(unsigned int axis=0;axis<3;++axis)result.extent[axis]=maximum[axis]-minimum[axis];
    const std::size_t voxelCount=static_cast<std::size_t>(resolution)*resolution*resolution;
    std::vector<float> accumulation(voxelCount*4,0.0f);
    std::vector<unsigned int> counts(voxelCount,0);

    for(std::size_t triangle=0;triangle+2<mesh.indices.size();triangle+=3) {
        const Vertex& a=mesh.vertices[mesh.indices[triangle]];
        const Vertex& b=mesh.vertices[mesh.indices[triangle+1]];
        const Vertex& c=mesh.vertices[mesh.indices[triangle+2]];
        float p[3][3];const Vertex* vertices[]={&a,&b,&c};
        for(int v=0;v<3;++v)for(int axis=0;axis<3;++axis)
            p[v][axis]=(vertices[v]->position[axis]-minimum[axis])/result.extent[axis]*resolution;
        const float e1x=p[1][0]-p[0][0],e1y=p[1][1]-p[0][1],e1z=p[1][2]-p[0][2];
        const float e2x=p[2][0]-p[0][0],e2y=p[2][1]-p[0][1],e2z=p[2][2]-p[0][2];
        const float nx=e1y*e2z-e1z*e2y,ny=e1z*e2x-e1x*e2z,nz=e1x*e2y-e1y*e2x;
        const float nLen=std::sqrt(nx*nx+ny*ny+nz*nz);if(nLen<1e-6f)continue;
        int depthAxis=0;if(std::abs(ny)>std::abs(nx))depthAxis=1;if(std::abs(nz)>std::abs(depthAxis==0?nx:ny))depthAxis=2;
        const int uAxis=depthAxis==0?1:0,vAxis=depthAxis==2?1:2;
        const float area=Edge(p[0][uAxis],p[0][vAxis],p[1][uAxis],p[1][vAxis],p[2][uAxis],p[2][vAxis]);
        if(std::abs(area)<1e-6f)continue;
        float minU=p[0][uAxis],maxU=minU,minV=p[0][vAxis],maxV=minV;
        for(int v=1;v<3;++v){minU=(std::min)(minU,p[v][uAxis]);maxU=(std::max)(maxU,p[v][uAxis]);minV=(std::min)(minV,p[v][vAxis]);maxV=(std::max)(maxV,p[v][vAxis]);}
        const int u0=(std::max)(0,static_cast<int>(std::floor(minU))),u1=(std::min)(static_cast<int>(resolution)-1,static_cast<int>(std::floor(maxU)));
        const int v0=(std::max)(0,static_cast<int>(std::floor(minV))),v1=(std::min)(static_cast<int>(resolution)-1,static_cast<int>(std::floor(maxV)));
        for(int v=v0;v<=v1;++v)for(int u=u0;u<=u1;++u) {
            const float sampleU=u+0.5f,sampleV=v+0.5f;
            const float w0=Edge(p[1][uAxis],p[1][vAxis],p[2][uAxis],p[2][vAxis],sampleU,sampleV)/area;
            const float w1=Edge(p[2][uAxis],p[2][vAxis],p[0][uAxis],p[0][vAxis],sampleU,sampleV)/area;
            const float w2=1.0f-w0-w1;if(w0< -1e-4f||w1< -1e-4f||w2< -1e-4f)continue;
            const float depth=w0*p[0][depthAxis]+w1*p[1][depthAxis]+w2*p[2][depthAxis];
            const int d=static_cast<int>(std::floor(depth));int coordinate[3]{};coordinate[uAxis]=u;coordinate[vAxis]=v;coordinate[depthAxis]=d;
            float normal[3]{};float albedo[3]{};
            for(int axis=0;axis<3;++axis)normal[axis]=w0*a.normal[axis]+w1*b.normal[axis]+w2*c.normal[axis];
            const float normalLength=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
            if(normalLength>1e-6f)for(float& component:normal)component/=normalLength;
            const float world[3]={w0*a.position[0]+w1*b.position[0]+w2*c.position[0],
                w0*a.position[1]+w1*b.position[1]+w2*c.position[1],w0*a.position[2]+w1*b.position[2]+w2*c.position[2]};
            constexpr float lightDirection[3]={-0.35f,0.8f,0.48f};
            const float sun=0.045f+0.09f*(std::max)(0.0f,normal[0]*lightDirection[0]+normal[1]*lightDirection[1]+normal[2]*lightDirection[2]);
            float direct[3]={sun,sun,sun};
            constexpr float pointPositions[4][4]={{0.0f,3.35f,-0.8f,6.2f},{1.14f,1.55f,-3.50f,3.8f},{4.55f,2.65f,1.25f,4.0f},{-3.5f,2.7f,-2.8f,3.7f}};
            constexpr float pointColors[4][4]={{.26f,1.0f,.67f,.92f},{1.0f,.48f,.16f,1.45f},{1.0f,.055f,.025f,1.25f},{.12f,.72f,.54f,.62f}};
            for(int lightIndex=0;lightIndex<4;++lightIndex){
                float lx=pointPositions[lightIndex][0]-world[0],ly=pointPositions[lightIndex][1]-world[1],lz=pointPositions[lightIndex][2]-world[2];
                const float distance=std::sqrt(lx*lx+ly*ly+lz*lz);if(distance>1e-5f){lx/=distance;ly/=distance;lz/=distance;}
                float attenuation=(std::max)(0.0f,1.0f-distance/pointPositions[lightIndex][3]);attenuation*=attenuation;
                const float amount=pointColors[lightIndex][3]*attenuation*(std::max)(0.0f,normal[0]*lx+normal[1]*ly+normal[2]*lz)*.52f;
                for(int channel=0;channel<3;++channel)direct[channel]+=amount*pointColors[lightIndex][channel];
            }
            for(int channel=0;channel<3;++channel)albedo[channel]=(w0*a.color[channel]+w1*b.color[channel]+w2*c.color[channel])*direct[channel];
            WriteVoxel(accumulation,counts,resolution,coordinate[0],coordinate[1],coordinate[2],albedo);
        }
    }

    VoxelMip base;base.size=resolution;base.rgba.resize(voxelCount*4);
    for(std::size_t voxel=0;voxel<voxelCount;++voxel) {
        const unsigned int count=counts[voxel];if(!count)continue;
        const std::size_t offset=voxel*4;
        for(unsigned int channel=0;channel<3;++channel)base.rgba[offset+channel]=static_cast<std::uint8_t>((std::min)(255.0f,accumulation[offset+channel]/count*255.0f));
        base.rgba[offset+3]=255;
    }
    result.mips.push_back(std::move(base));
    while(result.mips.back().size>1) {
        const VoxelMip& previous=result.mips.back();VoxelMip mip;mip.size=previous.size/2;mip.rgba.resize(static_cast<std::size_t>(mip.size)*mip.size*mip.size*4);
        for(unsigned int z=0;z<mip.size;++z)for(unsigned int y=0;y<mip.size;++y)for(unsigned int x=0;x<mip.size;++x) {
            unsigned int sum[4]{};
            for(unsigned int dz=0;dz<2;++dz)for(unsigned int dy=0;dy<2;++dy)for(unsigned int dx=0;dx<2;++dx) {
                const std::size_t from=((static_cast<std::size_t>(z*2+dz)*previous.size+(y*2+dy))*previous.size+(x*2+dx))*4;
                for(unsigned int channel=0;channel<4;++channel)sum[channel]+=previous.rgba[from+channel];
            }
            const std::size_t to=((static_cast<std::size_t>(z)*mip.size+y)*mip.size+x)*4;
            for(unsigned int channel=0;channel<4;++channel)mip.rgba[to+channel]=static_cast<std::uint8_t>(sum[channel]/8);
        }
        result.mips.push_back(std::move(mip));
    }
    return result;
}
}
