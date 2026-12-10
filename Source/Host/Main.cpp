#include <windows.h>
#include <string>
#include "../Editor/EditorApi.h"
#include "../Core/CoreApi.h"

namespace {
void EnableDpiAwareness() {
    using SetDpiContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto fn = reinterpret_cast<SetDpiContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return;
    }
    SetProcessDPIAware();
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmdLine, int showCommand) {
    EnableDpiAwareness();
    const char* version = TransdersalCoreVersion();
    (void)version;

    // If a .tprojects path was passed on the command line (e.g. launched from
    // Transdersal Hub), open it directly in the Editor instead of the Hub view.
    const wchar_t* cmdLineProject = nullptr;
    if (cmdLine && *cmdLine) {
        std::wstring arg(cmdLine);
        // Trim surrounding quotes if present.
        if (arg.size() >= 2 && arg.front() == L'"' && arg.back() == L'"') {
            arg = arg.substr(1, arg.size() - 2);
        }
        if (!arg.empty() && arg.find(L".tprojects") != std::wstring::npos) {
            cmdLineProject = arg.c_str();
        }
    }

    return RunTransdersalEditor(instance, showCommand, cmdLineProject);
}
