#pragma once

#include "../EditorState.h"
#include "../../Project/Settings/ProjectSettingsCore.h"

namespace Transdersal::EditorUI::ProjectSettings {

// Draws the Project Settings panel as a single-instance document tab
// inside the workspace area (like the LEVEL and Material Editor tabs).
void DrawProjectSettingsPanel(EditorState& state);

} // namespace Transdersal::EditorUI::ProjectSettings
