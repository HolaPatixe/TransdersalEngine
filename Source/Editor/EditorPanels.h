#pragma once

#include "EditorState.h"

namespace Transdersal::Plugin {
class PluginManager;
}

namespace Transdersal::EditorUI::Panels {

void DrawProjectHub(EditorState& state, float width, float height);
void DrawMainMenuAndToolbar(EditorState& state, float width, float& outTopOffset);
void DrawStatusBarAndToasts(EditorState& state, float width, float height, float& outBottomOffset);
void DrawWorkspace(EditorState& state, int x, int y, int width, int height);
void DrawFloatingPanelContent(FloatingHostWindow& host, EditorState& state, float width, float height);

void DrawPanelContent(PanelId id, EditorState& state);
void DrawViewportPanel(EditorState& state);
void DrawOutlinerPanel(EditorState& state);
void DrawInspectorPanel(EditorState& state);
void DrawContentBrowserPanel(EditorState& state);
void DrawMaterialEditorPanel(EditorState& state);
void DrawGraphicsSettingsPanel(EditorState& state);
void DrawGraphicsDiagnosticsPanel(EditorState& state);
void DrawPlaceActorsPanel(EditorState& state);
void DrawOutputLogPanel(EditorState& state);
void DrawPluginManagerPanel(Plugin::PluginManager& manager, bool* p_open);

} // namespace Transdersal::EditorUI::Panels

namespace Transdersal::EditorUI::ProjectSettings {
void DrawProjectSettingsPanel(EditorState& state);
} // namespace Transdersal::EditorUI::ProjectSettings
