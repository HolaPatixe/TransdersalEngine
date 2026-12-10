#include "ImGuiTheme.h"
#include <algorithm>
#include <cmath>

namespace Transdersal::EditorUI {

void ApplyTransdersalTheme(ImGuiStyle& style, float dpiScale) {
    ImGui::StyleColorsDark(&style);
    style = ImGuiStyle{};
    ImGui::StyleColorsDark(&style);

    style.WindowPadding     = ImVec2(8.0f, 8.0f);
    style.FramePadding      = ImVec2(7.0f, 4.0f);
    style.CellPadding       = ImVec2(6.0f, 4.0f);
    style.ItemSpacing       = ImVec2(7.0f, 5.0f);
    style.ItemInnerSpacing  = ImVec2(5.0f, 4.0f);
    style.IndentSpacing     = 16.0f;
    style.ScrollbarSize     = 11.0f;
    style.GrabMinSize       = 9.0f;

    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.PopupBorderSize   = 1.0f;
    style.FrameBorderSize   = 1.0f;
    style.TabBorderSize     = 0.0f;

    style.WindowRounding    = 0.0f;
    style.ChildRounding     = 3.0f;
    style.FrameRounding     = 3.0f;
    style.PopupRounding     = 4.0f;
    style.ScrollbarRounding = 5.0f;
    style.GrabRounding      = 3.0f;
    style.TabRounding       = 3.0f;
    style.SeparatorTextBorderSize = 1.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                 = TransdersalColors::kText;
    c[ImGuiCol_TextDisabled]         = TransdersalColors::kTextMuted;
    c[ImGuiCol_WindowBg]             = TransdersalColors::kPanelBg;
    c[ImGuiCol_ChildBg]              = TransdersalColors::kChildBg;
    c[ImGuiCol_PopupBg]              = ImVec4(0.125f, 0.125f, 0.133f, 0.98f);
    c[ImGuiCol_Border]               = TransdersalColors::kBorder;
    c[ImGuiCol_BorderShadow]         = ImVec4(0.0f, 0.0f, 0.0f, 0.35f);
    c[ImGuiCol_FrameBg]              = TransdersalColors::kInputBg;
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.110f, 0.110f, 0.120f, 1.0f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.145f, 0.145f, 0.160f, 1.0f);
    c[ImGuiCol_TitleBg]              = TransdersalColors::kCanvasBg;
    c[ImGuiCol_TitleBgActive]        = TransdersalColors::kHeaderBg;
    c[ImGuiCol_TitleBgCollapsed]     = TransdersalColors::kCanvasBg;
    c[ImGuiCol_MenuBarBg]            = TransdersalColors::kCanvasBg;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.075f, 0.075f, 0.080f, 1.0f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.240f, 0.240f, 0.255f, 1.0f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.320f, 0.320f, 0.340f, 1.0f);
    c[ImGuiCol_ScrollbarGrabActive]  = TransdersalColors::kAccent;
    c[ImGuiCol_CheckMark]            = TransdersalColors::kAccentHover;
    c[ImGuiCol_SliderGrab]           = TransdersalColors::kAccent;
    c[ImGuiCol_SliderGrabActive]     = TransdersalColors::kAccentHover;
    c[ImGuiCol_Button]               = ImVec4(0.180f, 0.180f, 0.192f, 1.0f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.245f, 0.245f, 0.262f, 1.0f);
    c[ImGuiCol_ButtonActive]         = TransdersalColors::kAccent;
    c[ImGuiCol_Header]               = TransdersalColors::kHeaderBg;
    c[ImGuiCol_HeaderHovered]        = TransdersalColors::kHeaderHover;
    c[ImGuiCol_HeaderActive]         = TransdersalColors::kAccentActive;
    c[ImGuiCol_Separator]            = TransdersalColors::kBorder;
    c[ImGuiCol_SeparatorHovered]     = TransdersalColors::kAccent;
    c[ImGuiCol_SeparatorActive]      = TransdersalColors::kAccentHover;
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.25f, 0.25f, 0.27f, 0.45f);
    c[ImGuiCol_ResizeGripHovered]    = TransdersalColors::kAccent;
    c[ImGuiCol_ResizeGripActive]     = TransdersalColors::kAccentHover;
    c[ImGuiCol_Tab]                  = TransdersalColors::kCanvasBg;
    c[ImGuiCol_TabHovered]           = TransdersalColors::kHeaderHover;
    c[ImGuiCol_TabSelected]          = TransdersalColors::kPanelBg;
    c[ImGuiCol_TabSelectedOverline]  = TransdersalColors::kAccent;
    c[ImGuiCol_TableHeaderBg]        = TransdersalColors::kHeaderBg;
    c[ImGuiCol_TableBorderStrong]    = TransdersalColors::kBorder;
    c[ImGuiCol_TableBorderLight]     = ImVec4(0.15f, 0.15f, 0.16f, 1.0f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    c[ImGuiCol_TextSelectedBg]       = ImVec4(0.157f, 0.635f, 0.486f, 0.34f);
    c[ImGuiCol_NavHighlight]         = TransdersalColors::kAccentHover;

    if (dpiScale > 1.01f) {
        style.ScaleAllSizes(dpiScale);
    }
}

bool BeginEditorCategory(const char* label, bool defaultOpen) {
    ImGui::PushStyleColor(ImGuiCol_Header, TransdersalColors::kHeaderBg);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, TransdersalColors::kHeaderHover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, TransdersalColors::kHeaderHover);
    const ImGuiTreeNodeFlags flags = (defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0) | ImGuiTreeNodeFlags_SpanAvailWidth;
    const bool open = ImGui::CollapsingHeader(label, flags);
    ImGui::PopStyleColor(3);
    return open;
}

bool DragFloat3Editor(const char* id, float v[3], float speed, float resetValue, float dpiScale) {
    bool changed = false;
    ImGui::PushID(id);
    const float avail = ImGui::GetContentRegionAvail().x;
    const float resetW = 22.0f * dpiScale;
    const float pillW = 6.0f * dpiScale;
    const float spacing = 4.0f * dpiScale;
    const float itemW = (std::max)(36.0f, (avail - resetW - spacing * 4.0f - pillW * 3.0f) / 3.0f);

    const ImVec4 axisColors[3] = {TransdersalColors::kAxisX, TransdersalColors::kAxisY, TransdersalColors::kAxisZ};
    const char* axisIds[3] = {"##X", "##Y", "##Z"};

    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, spacing);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        dl->AddRectFilled(p, ImVec2(p.x + pillW, p.y + h), ImGui::ColorConvertFloat4ToU32(axisColors[i]), 2.0f);
        ImGui::SetCursorScreenPos(ImVec2(p.x + pillW + 2.0f, p.y));
        ImGui::SetNextItemWidth(itemW);
        if (ImGui::DragFloat(axisIds[i], &v[i], speed, 0.0f, 0.0f, "%.3f")) {
            changed = true;
        }
    }
    ImGui::SameLine(0.0f, spacing);
    if (ImGui::Button("R", ImVec2(resetW, ImGui::GetFrameHeight()))) {
        v[0] = v[1] = v[2] = resetValue;
        changed = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reset to %.1f", resetValue);
    ImGui::PopID();
    return changed;
}

bool AccentButton(const char* label, const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_Button, TransdersalColors::kAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TransdersalColors::kAccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, TransdersalColors::kAccentActive);
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return pressed;
}

ImVec4 AssetCategoryColor(AssetType cat) {
    switch (cat) {
    case AssetType::Mesh:      return ImVec4(0.369f, 0.647f, 0.910f, 1.0f);
    case AssetType::Material:  return ImVec4(0.451f, 0.804f, 0.545f, 1.0f);
    case AssetType::Texture:   return ImVec4(0.878f, 0.596f, 0.337f, 1.0f);
    case AssetType::Scene:     return ImVec4(0.925f, 0.745f, 0.310f, 1.0f);
    case AssetType::Shader:    return ImVec4(0.737f, 0.502f, 0.878f, 1.0f);
    case AssetType::Blueprint: return ImVec4(0.240f, 0.840f, 0.640f, 1.0f);
    default:                   return TransdersalColors::kTextSub;
    }
}

const char* AssetCategoryTag(AssetType cat) {
    switch (cat) {
    case AssetType::Mesh:      return "MESH";
    case AssetType::Material:  return "MAT";
    case AssetType::Texture:   return "TEX";
    case AssetType::Scene:     return "SCENE";
    case AssetType::Shader:    return "HLSL";
    case AssetType::Blueprint: return "SCRIPT";
    default:                   return "ASSET";
    }
}

} // namespace Transdersal::EditorUI
