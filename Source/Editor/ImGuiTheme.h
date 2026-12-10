#pragma once

#include "../Project/Project.h"
#include <imgui.h>

namespace Transdersal::EditorUI {

namespace TransdersalColors {
inline constexpr ImVec4 kCanvasBg      = ImVec4(0.047f, 0.063f, 0.071f, 1.0f); // #0C1012
inline constexpr ImVec4 kPanelBg       = ImVec4(0.075f, 0.094f, 0.105f, 1.0f); // #13181B
inline constexpr ImVec4 kChildBg       = ImVec4(0.060f, 0.078f, 0.086f, 1.0f); // #0F1416
inline constexpr ImVec4 kHeaderBg      = ImVec4(0.110f, 0.140f, 0.153f, 1.0f); // #1C2427
inline constexpr ImVec4 kHeaderHover   = ImVec4(0.145f, 0.184f, 0.192f, 1.0f); // #25302F
inline constexpr ImVec4 kInputBg       = ImVec4(0.040f, 0.055f, 0.062f, 1.0f); // #0A0E10
inline constexpr ImVec4 kBorder        = ImVec4(0.165f, 0.208f, 0.220f, 1.0f); // #2A3538
inline constexpr ImVec4 kAccent        = ImVec4(0.239f, 0.839f, 0.643f, 1.0f); // #3DD6A4
inline constexpr ImVec4 kAccentHover   = ImVec4(0.333f, 0.914f, 0.733f, 1.0f); // #55E9BB
inline constexpr ImVec4 kAccentActive  = ImVec4(0.157f, 0.635f, 0.486f, 1.0f); // #28A27C
inline constexpr ImVec4 kPlayGreen     = ImVec4(0.220f, 0.765f, 0.463f, 1.0f);
inline constexpr ImVec4 kStopRed       = ImVec4(0.839f, 0.306f, 0.282f, 1.0f);
inline constexpr ImVec4 kWarning       = ImVec4(0.871f, 0.698f, 0.337f, 1.0f);
inline constexpr ImVec4 kError         = ImVec4(0.878f, 0.408f, 0.376f, 1.0f);
inline constexpr ImVec4 kText          = ImVec4(0.902f, 0.941f, 0.933f, 1.0f);
inline constexpr ImVec4 kTextSub       = ImVec4(0.580f, 0.651f, 0.659f, 1.0f);
inline constexpr ImVec4 kTextMuted     = ImVec4(0.384f, 0.447f, 0.459f, 1.0f);

inline constexpr ImVec4 kAxisX         = ImVec4(0.851f, 0.220f, 0.220f, 1.0f); // #D93838
inline constexpr ImVec4 kAxisY         = ImVec4(0.275f, 0.722f, 0.275f, 1.0f); // #46B846
inline constexpr ImVec4 kAxisZ         = ImVec4(0.220f, 0.471f, 0.878f, 1.0f); // #3878E0
}

void ApplyTransdersalTheme(ImGuiStyle& style, float dpiScale);
bool BeginEditorCategory(const char* label, bool defaultOpen = true);
bool DragFloat3Editor(const char* id, float v[3], float speed = 0.05f, float resetValue = 0.0f, float dpiScale = 1.0f);
bool AccentButton(const char* label, const ImVec2& size = ImVec2(0, 0));
ImVec4 AssetCategoryColor(AssetType cat);
const char* AssetCategoryTag(AssetType cat);

} // namespace Transdersal::EditorUI
