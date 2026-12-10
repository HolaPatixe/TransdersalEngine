#include "PrototypeContainmentRoom.h"
#include "../Assets/ProceduralRoom/RoomMeshTypes.h"
#include "../Assets/ProceduralRoom/DeskMesh.h"
#include "../Assets/ProceduralRoom/CabinetMesh.h"
#include "../Assets/ProceduralRoom/ComputerMesh.h"
#include "../Assets/ProceduralRoom/RoomStructureMesh.h"
#include "../Assets/ProceduralRoom/DoorMesh.h"
#include "../Assets/ProceduralRoom/ForestMesh.h"
#include <array>
#include <cmath>

namespace Lost {
const std::vector<RoomInteractable>& ContainmentRoom::Interactables() const {
    static const std::vector<RoomInteractable> objects={
        {L"corkboard",L"BURNT SURVEILLANCE PHOTO",L"Most of the print is gone. In the surviving corner someone circled a single character in red marker — the first character of her file. Don't lose this one.",-3.35f,2.1f,-4.94f,1.0f,0,L'0'},
        {L"drawer",L"SHREDDED ACCESS CARD",L"Underneath a stack of denied transfer requests: a torn access card. Only one digit survived the shredder.",2.6f,.7f,-2.2f,.65f,1,L'3'},
        {L"radio",L"RADIO STATIC",L"The dial catches a broadcast buried in interference. A voice repeats one number over and over before the signal folds back into static.",3.6f,1.55f,-4.5f,.55f,2,L'4'},
        {L"floor",L"LOCK OF HAIR",L"Still faintly warm, wrapped around a claim ticket. Someone wrote a single number on it in shaky handwriting.",-1.6f,.08f,-1.4f,.65f,3,L'1'},
        {L"monitor",L"OBSERVATION TERMINAL",L"The screen is dead. Something else in this room powers it.",0.0f,1.27f,-3.5f,.7f,-1,0},
        {L"bay_terminal",L"OBSERVATION CONSOLE",L"A secondary monitoring station, dust-free — someone used this recently. Its cached log is ready to sync with the registry.",10.72f,1.26f,.435f,.75f,-2,0},
        {L"bay_photo",L"PINNED PHOTOGRAPH",L"Four handlers pose outside Containment Room 7. A fifth space beside K. Summers has been scratched out with a coin edge.",11.4f,2.0f,3.44f,.85f,-3,0},
        {L"bay_case",L"SPECIMEN CASE",L"Sealed, labeled SX-0341 / HAIR+FIBER, dated weeks after her file was marked closed. Its tag syncs to the registry.",11.10f,1.14f,.72f,.72f,-4,0}
    };
    return objects;
}

void ContainmentRoom::AddBox(MeshData& destination,float x,float y,float z,float width,float height,float depth,const float color[4]) {
    MeshBuilder::Append(destination,MeshBuilder::Box(x,y,z,width,height,depth,color));
}

MeshData ContainmentRoom::BuildMesh() const {
    MeshData scene;
    // El canal alpha transporta un ID de material al shader; la escena sigue opaca.
    constexpr float floor[]={0.13f,0.17f,0.15f,0.20f};
    constexpr float wall[]={0.20f,0.25f,0.22f,0.10f};
    constexpr float trim[]={0.10f,0.14f,0.12f,0.30f};
    constexpr float ceiling[]={0.07f,0.09f,0.08f,0.10f};
    constexpr float desk[]={0.24f,0.17f,0.11f,0.40f};
    constexpr float metal[]={0.17f,0.22f,0.20f,0.30f};
    constexpr float screen[]={0.12f,0.72f,0.38f,1.0f};
    constexpr float paper[]={0.48f,0.39f,0.24f,0.60f};
    constexpr float clue[]={0.75f,0.57f,0.28f,0.60f};
    constexpr float glass[]={0.10f,0.23f,0.25f,0.50f};
    constexpr float pipe[]={0.075f,0.095f,0.085f,0.30f};
    constexpr float emitterGreen[]={0.42f,1.0f,0.69f,1.0f};
    constexpr float emitterAmber[]={1.0f,0.39f,0.10f,1.0f};
    constexpr float emitterRed[]={1.0f,0.045f,0.018f,1.0f};
    constexpr float crack[]={0.035f,0.045f,0.038f,0.10f};

    // Containment Room 7, with the breached east wall visible from the start.
    MeshBuilder::Append(scene,MeshBuilder::Plane(5.0f,floor));
    AddBox(scene,0,4.05f,0,10,.12f,10,ceiling);
    AddBox(scene,0,2,-5,10,4,.16f,wall);
    AddBox(scene,0,2,5,10,4,.16f,wall);
    AddBox(scene,-5,2,0,.16f,4,10,wall);
    AddBox(scene,5,2,-2.9f,.16f,4,4.2f,wall);
    AddBox(scene,5,2,2.9f,.16f,4,4.2f,wall);
    AddBox(scene,5,3.15f,0,.16f,1.7f,1.6f,wall);

    // Raised concrete panels, structural piers, seams and anchors break up the flat room shell.
    constexpr float pier[]={.13f,.17f,.15f,.10f},panel[]={.17f,.21f,.19f,.10f},anchor[]={.32f,.34f,.29f,.30f};
    for(float x:{-4.35f,-2.25f,0.0f,2.25f,4.35f}) {
        AddBox(scene,x,2,-4.88f,.16f,3.82f,.12f,pier);
        AddBox(scene,x,2,4.88f,.16f,3.82f,.12f,pier);
        AddBox(scene,x,2,-4.79f,1.86f,2.88f,.045f,panel);
        AddBox(scene,x,2,4.79f,1.86f,2.88f,.045f,panel);
        for(float y:{.62f,3.34f}){
            MeshBuilder::Append(scene,MeshBuilder::UvSphere(x-.68f,y,-4.745f,.035f,8,5,anchor));
            MeshBuilder::Append(scene,MeshBuilder::UvSphere(x+.68f,y,-4.745f,.035f,8,5,anchor));
        }
    }
    MeshData wornConcrete=MeshBuilder::ReliefWall(10.0f,4.0f,96,42,.032f,wall,319);
    for(auto& vertex:wornConcrete.vertices)vertex.position[2]=-4.915f+vertex.position[2];
    MeshBuilder::Append(scene,wornConcrete);
    for(float z:{-4.2f,-2.1f,0.0f,2.1f,4.2f}) {
        AddBox(scene,-4.88f,2,z,.12f,3.82f,.16f,pier);
        AddBox(scene,-4.79f,2,z,.045f,2.88f,1.86f,panel);
        for(float y:{.62f,3.34f}){
            MeshBuilder::Append(scene,MeshBuilder::UvSphere(-4.745f,y,z-.68f,.035f,8,5,anchor));
            MeshBuilder::Append(scene,MeshBuilder::UvSphere(-4.745f,y,z+.68f,.035f,8,5,anchor));
        }
        if(std::abs(z)>1.0f){
            AddBox(scene,4.88f,2,z,.12f,3.82f,.16f,pier);
            AddBox(scene,4.79f,2,z,.045f,2.88f,1.86f,panel);
        }
    }

    // Ceiling conduits, concrete fracture and a cold fluorescent diffuser.
    for(float z:{-4.35f,-3.82f,4.28f}){
        std::vector<MeshPoint> run={{-4.65f,3.82f,z},{-3.7f,3.79f,z},{-2.8f,3.84f,z},{-1.9f,3.79f,z},{-.9f,3.83f,z},{0.0f,3.78f,z}};
        MeshBuilder::Append(scene,MeshBuilder::Pipe(run,.075f,.022f,10,pipe));
        AddBox(scene,-3.8f,3.77f,z,.045f,.20f,.18f,metal);
        AddBox(scene,-1.8f,3.77f,z,.045f,.20f,.18f,metal);
    }
    // Heavy concrete ceiling joists add depth between the service conduits.
    for(float x:{-4.5f,-2.7f,-.9f,.9f,2.7f,4.5f})AddBox(scene,x,3.94f,0,.12f,.20f,9.6f,pier);
    MeshData fracture=MeshBuilder::CrackedWall(2.25f,3.0f,22,5,.09f,wall,crack,741);
    for(auto& vertex:fracture.vertices){vertex.position[0]-=2.45f;vertex.position[1]+=.38f;vertex.position[2]=4.905f;}
    MeshBuilder::Append(scene,fracture);
    AddBox(scene,0.0f,3.91f,-.78f,2.55f,.035f,.27f,emitterGreen);
    AddBox(scene,-.62f,3.94f,-.78f,.025f,.02f,.31f,metal);
    AddBox(scene,.62f,3.94f,-.78f,.025f,.02f,.31f,metal);

    // Service corridor and observation bay, matching the HTML level dimensions.
    MeshData corridorFloor=MeshBuilder::Plane(1.0f,floor);
    for(auto& vertex:corridorFloor.vertices){vertex.position[0]=7.25f+vertex.position[0]*2.25f;vertex.position[2]=vertex.position[2]*1.6f;}
    MeshBuilder::Append(scene,corridorFloor);
    AddBox(scene,7.25f,4,0,4.5f,.12f,3.2f,ceiling);
    AddBox(scene,7.25f,2,-1.6f,4.5f,4,.16f,wall);
    AddBox(scene,7.25f,2,1.6f,4.5f,4,.16f,wall);

    MeshData bayFloor=MeshBuilder::Plane(1.0f,floor);
    for(auto& vertex:bayFloor.vertices){vertex.position[0]=10.91f+vertex.position[0]*1.41f;vertex.position[2]=vertex.position[2]*3.52f;}
    MeshBuilder::Append(scene,bayFloor);
    AddBox(scene,11,4,0,2.9f,.12f,7.2f,ceiling);
    AddBox(scene,11,2,-3.6f,2.9f,4,.16f,wall);
    AddBox(scene,11,2,3.6f,2.9f,4,.16f,wall);
    AddBox(scene,9.5f,2,-2.6f,.16f,4,2.0f,wall);
    AddBox(scene,9.5f,2,2.6f,.16f,4,2.0f,wall);
    // Wall sections leave three real apertures; the outside forest is visible through them.
    AddBox(scene,12.4f,.56f,0,.16f,1.12f,7.2f,wall);
    AddBox(scene,12.4f,3.34f,0,.16f,1.32f,7.2f,wall);
    for(float z:{-3.3125f,-1.125f,1.125f,3.3125f})AddBox(scene,12.4f,2,z,.16f,4.0f,(std::abs(z)>3.0f?.575f:.70f),wall);
    for(float z:{-2.25f,0.0f,2.25f}){
        for(float side:{-1.0f,1.0f})AddBox(scene,12.22f,1.9f,z+side*.79f,.10f,1.72f,.10f,trim);
        AddBox(scene,12.22f,1.08f,z,.10f,.12f,1.70f,trim);
        AddBox(scene,12.22f,2.72f,z,.10f,.12f,1.70f,trim);
        AddBox(scene,12.22f,1.9f,z,.10f,1.58f,.045f,trim);
    }
    MeshBuilder::Append(scene,Meshes::Forest());

    // Cierres de mantenimiento repartidos por los muros laterales.
    constexpr float doorFrame[]={.20f,.24f,.21f,.30f},doorPanel[]={.075f,.095f,.085f,.30f},doorLamp[]={.18f,.82f,.48f,1};
    for(float z:{-2.65f,2.65f})MeshBuilder::Append(scene,Meshes::Door(-4.88f,1.65f,z,1.45f,3.25f,true,doorFrame,doorPanel,doorLamp));
    for(float x:{6.55f,8.45f}) {
        MeshBuilder::Append(scene,Meshes::Door(x,1.50f,-1.57f,1.25f,2.95f,false,doorFrame,doorPanel,doorLamp));
        MeshBuilder::Append(scene,Meshes::Door(x,1.50f,1.57f,1.25f,2.95f,false,doorFrame,doorPanel,doorLamp));
    }
    for(float x:{10.15f,11.85f}) {
        MeshBuilder::Append(scene,Meshes::Door(x,1.55f,-3.57f,1.25f,3.05f,false,doorFrame,doorPanel,doorLamp));
        MeshBuilder::Append(scene,Meshes::Door(x,1.55f,3.57f,1.25f,3.05f,false,doorFrame,doorPanel,doorLamp));
    }

    // Central workstation, chairs and CRT monitor.
    MeshBuilder::Append(scene,Meshes::Desk(0,.98f,-3.6f,2.6f,1.0f,.14f,.91f,desk));
    AddBox(scene,-.72f,.60f,-3.27f,.38f,.42f,.58f,desk);
    AddBox(scene,.72f,.60f,-3.27f,.38f,.42f,.58f,desk);
    MeshBuilder::Append(scene,Meshes::Computer(0,.98f,-3.78f,.9f,.66f,.58f,metal,screen));
    AddBox(scene,0,.48f,-2.65f,.55f,.08f,.52f,desk);
    AddBox(scene,0,.78f,-2.42f,.5f,.5f,.06f,desk);
    MeshBuilder::Append(scene,Meshes::Desk(2.15f,.93f,-3.55f,1.25f,.92f,.14f,.86f,desk));
    MeshBuilder::Append(scene,Meshes::Computer(2.15f,.93f,-3.78f,.52f,.58f,.34f,metal,screen));

    // The burnt-photo corkboard and radio clue from the source scene.
    AddBox(scene,-3.35f,2.1f,-4.91f,1.6f,1.1f,.08f,paper);
    AddBox(scene,-3.65f,2.2f,-4.85f,.42f,.33f,.025f,metal);
    AddBox(scene,-3.15f,2.25f,-4.85f,.46f,.34f,.025f,metal);
    AddBox(scene,-3.4f,1.88f,-4.85f,.50f,.29f,.025f,metal);
    MeshBuilder::Append(scene,Meshes::Crate(2.6f,.45f,-2.2f,.7f,.5f,.5f,metal));
    MeshBuilder::Append(scene,Meshes::Desk(3.6f,1.39f,-4.5f,1.0f,.4f,.08f,1.31f,desk));
    AddBox(scene,3.6f,1.55f,-4.5f,.4f,.3f,.3f,clue);
    AddBox(scene,1.14f,1.03f,-3.50f,.075f,.28f,.075f,metal);
    AddBox(scene,1.14f,1.19f,-3.50f,.36f,.06f,.25f,metal);
    AddBox(scene,1.14f,1.155f,-3.50f,.30f,.018f,.20f,emitterAmber);
    MeshBuilder::Append(scene,Meshes::Sconce(4.79f,2.72f,1.22f,metal,emitterRed));
    AddBox(scene,-1.6f,.02f,-1.4f,.7f,.035f,.5f,clue);

    // Storage and service trim give the room its industrial silhouettes.
    AddBox(scene,-3.95f,.72f,-.9f,.72f,1.42f,.5f,metal);
    AddBox(scene,-3.95f,.72f,.55f,.72f,1.42f,.5f,metal);
    AddBox(scene,2.6f,.95f,-2.2f,.7f,.035f,.5f,trim);
    AddBox(scene,-4.82f,2.8f,-2.8f,.08f,2.4f,.08f,trim);
    AddBox(scene,-4.82f,2.0f,1.0f,.08f,3.5f,.08f,trim);

    // Observation desk, archive cabinets and indicator panels.
    MeshBuilder::Append(scene,Meshes::Desk(10.72f,.96f,.55f,1.65f,.72f,.14f,.89f,desk));
    MeshBuilder::Append(scene,Meshes::Computer(10.72f,.96f,.25f,.55f,.48f,.35f,metal,screen,-1.0f));
    MeshBuilder::Append(scene,Meshes::Cabinet(11.15f,.71f,2.9f,.72f,1.42f,.5f,metal));
    MeshBuilder::Append(scene,Meshes::Cabinet(11.95f,.71f,2.9f,.72f,1.42f,.5f,metal));
    AddBox(scene,11.4f,2.0f,3.47f,1.0f,1.1f,.08f,paper);
    AddBox(scene,11.14f,2.1f,3.405f,.33f,.48f,.025f,metal);
    AddBox(scene,11.56f,2.1f,3.405f,.34f,.48f,.025f,metal);
    AddBox(scene,11.35f,1.68f,3.405f,.34f,.28f,.025f,metal);
    AddBox(scene,11.10f,1.14f,.72f,.60f,.44f,.52f,clue);
    return scene;
}

bool ContainmentRoom::IsBlocked(float x,float z,float radius) const {
    const bool inRoom=x>-4.92f+radius&&x<4.92f-radius&&z>-4.92f+radius&&z<4.92f-radius;
    const bool roomDoor=x>4.92f-radius&&x<5.08f+radius&&std::abs(z)<.80f-radius;
    const bool corridor=x>5.08f-radius&&x<9.42f+radius&&z>-1.52f+radius&&z<1.52f-radius;
    const bool bayDoor=x>9.42f-radius&&x<9.58f+radius&&z>-1.52f+radius&&z<1.52f-radius;
    const bool inBay=x>9.58f-radius&&x<12.32f-radius&&z>-3.52f+radius&&z<3.52f-radius;
    if(!inRoom&&!roomDoor&&!corridor&&!bayDoor&&!inBay)return true;
    constexpr std::array<WorldCollider,10> colliders={{
        {-1.3f,1.3f,-4.1f,-3.1f},{1.5f,2.8f,-4.0f,-3.1f},{-0.28f,.28f,-2.94f,-2.36f},
        {1.37f,1.93f,-3.06f,-2.50f},{2.25f,2.95f,-2.45f,-1.95f},{3.05f,4.15f,-4.8f,-4.2f},
        {-4.35f,-3.55f,-1.2f,-.6f},{-4.35f,-3.55f,.25f,.85f},{9.85f,11.6f,.16f,.94f},{10.72f,12.32f,2.60f,3.20f}
    }};
    for(const auto& box:colliders)if(x+radius>box.minX&&x-radius<box.maxX&&z+radius>box.minZ&&z-radius<box.maxZ)return true;
    return false;
}
}
