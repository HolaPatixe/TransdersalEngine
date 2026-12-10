#include "../Assets/MeshIO.h"
#include "../Project/Project.h"
#include "../Assets/MeshBuilder.h"

#include <algorithm>
#include <cwctype>
#include <iostream>
#include <string>

namespace {
using namespace Transdersal;

bool ReadAsset(const std::filesystem::path& path, MeshData& mesh, std::string& error) {
    std::wstring extension=path.extension().wstring();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t value){return std::towlower(value);});
    if(extension==L".tmesh")return Assets::MeshIO::ReadTMesh(path,mesh,&error);
    return Assets::MeshIO::ReadModel(path,mesh,&error);
}

bool WriteAsset(const std::filesystem::path& path, const MeshData& mesh, std::string& error) {
    std::wstring extension=path.extension().wstring();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t value){return std::towlower(value);});
    if(extension==L".obj")return Assets::MeshIO::WriteObj(path,mesh,&error);
    if(extension==L".tmesh")return Assets::MeshIO::WriteTMesh(path,mesh,&error);
    error="Choose .obj or .tmesh for the output.";
    return false;
}

void PrintUsage() {
    std::wcerr << L"Transdersal Asset Tool\n"
        << L"  TransdersalAssetTool import <source model> <output.tmesh>\n"
        << L"  TransdersalAssetTool add <project.tprojects> <source model>\n"
        << L"  TransdersalAssetTool export <source.tmesh> <output.obj>\n"
        << L"  TransdersalAssetTool inspect <source model|asset.tmesh>\n"
        << L"  TransdersalAssetTool list <project.tprojects>\n"
        << L"  TransdersalAssetTool new <project-folder>\n"
        << L"  TransdersalAssetTool primitive <box|sphere|rock> <output.obj|output.tmesh>\n";
}

bool IsCommand(const std::wstring& value,const wchar_t* expected) {
    std::wstring normalized=value;
    std::transform(normalized.begin(),normalized.end(),normalized.begin(),[](wchar_t c){return std::towlower(c);});
    return normalized==expected;
}
}

int wmain(int argc,wchar_t** argv) {
    using namespace Transdersal;
    if(argc<3){PrintUsage();return 2;}
    std::string error;
    const std::wstring command=argv[1];
    if(IsCommand(command,L"import")) {
        if(argc!=4){PrintUsage();return 2;}
        MeshData mesh;
        if(!Assets::MeshIO::ReadModel(argv[2],mesh,&error)||!Assets::MeshIO::WriteTMesh(argv[3],mesh,&error)){
            std::cerr<<error<<'\n';return 1;
        }
        std::wcout<<L"Imported "<<mesh.vertices.size()<<L" vertices and "<<mesh.indices.size()/3<<L" triangles.\n";
        return 0;
    }
    if(IsCommand(command,L"export")) {
        if(argc!=4){PrintUsage();return 2;}
        MeshData mesh;
        if(!Assets::MeshIO::ReadTMesh(argv[2],mesh,&error)||!Assets::MeshIO::WriteObj(argv[3],mesh,&error)){
            std::cerr<<error<<'\n';return 1;
        }
        std::wcout<<L"Exported "<<mesh.vertices.size()<<L" vertices and "<<mesh.indices.size()/3<<L" triangles to OBJ.\n";
        return 0;
    }
    if(IsCommand(command,L"add")) {
        if(argc!=4){PrintUsage();return 2;}
        Project project;
        AssetRecord asset;
        if(!ProjectManager::Open(argv[2],project,&error)||
            !ProjectManager::ImportAsset(project,argv[3],asset,&error)){std::cerr<<error<<'\n';return 1;}
        std::wcout<<L"Imported and registered mesh asset: "<<asset.path.wstring()<<L"\n";
        return 0;
    }
    if(IsCommand(command,L"inspect")) {
        if(argc!=3){PrintUsage();return 2;}
        MeshData mesh;
        if(!ReadAsset(argv[2],mesh,error)){std::cerr<<error<<'\n';return 1;}
        std::wcout<<L"Vertices: "<<mesh.vertices.size()<<L"\nTriangles: "<<mesh.indices.size()/3<<L"\n";
        return 0;
    }
    if(IsCommand(command,L"list")) {
        if(argc!=3){PrintUsage();return 2;}
        Project project;
        if(!ProjectManager::Open(argv[2],project,&error)){std::cerr<<error<<'\n';return 1;}
        std::wcout<<project.rootPath.filename().wstring()<<L" / "<<project.assets.size()<<L" assets\n";
        for(const auto& asset:project.assets)std::wcout<<asset.path.wstring()<<L"\n";
        return 0;
    }
    if(IsCommand(command,L"new")) {
        if(argc!=3){PrintUsage();return 2;}
        Project project;
        if(!ProjectManager::Create(argv[2],project,&error)){std::cerr<<error<<'\n';return 1;}
        std::wcout<<L"Created "<<project.filePath.wstring()<<L"\n";
        return 0;
    }
    if(IsCommand(command,L"primitive")) {
        if(argc!=4){PrintUsage();return 2;}
        constexpr float color[4]={0.34f,0.38f,0.34f,0.30f};
        MeshData mesh;
        if(IsCommand(argv[2],L"box"))mesh=MeshBuilder::Box(0,0,0,2,2,2,color);
        else if(IsCommand(argv[2],L"sphere"))mesh=MeshBuilder::UvSphere(0,0,0,1,32,18,color);
        else if(IsCommand(argv[2],L"rock"))mesh=MeshBuilder::Rock(0,0,0,1,32,20,.27f,714,color);
        else {PrintUsage();return 2;}
        if(!WriteAsset(argv[3],mesh,error)){std::cerr<<error<<'\n';return 1;}
        std::wcout<<L"Generated "<<mesh.vertices.size()<<L" vertices and "<<mesh.indices.size()/3<<L" triangles.\n";
        return 0;
    }
    PrintUsage();
    return 2;
}
