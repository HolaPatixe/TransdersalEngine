#pragma once

#include "../Core/ModuleApi.h"
#include <windows.h>

extern "C" TD_EDITOR_API int RunTransdersalEditor(HINSTANCE instance, int showCommand, const wchar_t* cmdLineProject = nullptr);
