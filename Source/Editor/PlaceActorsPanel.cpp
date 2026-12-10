#include "EditorPanels.h"
#include "ImGuiTheme.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>

namespace Transdersal::EditorUI::Panels {
namespace {
struct ActorEntry {
    const char* name;
    const char* kind;
    const char* description;
    const char* mark;
    ImVec4 color;
};

std::string LowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool MatchesSearch(const ActorEntry& entry, const char* query) {
    if (!query || !*query) return true;
    const std::string needle = LowerAscii(query);
    return LowerAscii(entry.name).find(needle) != std::string::npos ||
        LowerAscii(entry.description).find(needle) != std::string::npos;
}

bool DrawActorCard(const ActorEntry& entry, float scale) {
    ImGui::PushID(entry.kind);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 size(width, 48.0f * scale);
    const bool clicked = ImGui::InvisibleButton("##ActorCard", size);
    const bool hovered = ImGui::IsItemHovered();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(start.x + size.x, start.y + size.y);
    const ImVec4 bg = hovered ? ImVec4(0.15f, 0.21f, 0.23f, 1.0f) : ImVec4(0.105f, 0.13f, 0.145f, 1.0f);
    draw->AddRectFilled(start, end, ImGui::ColorConvertFloat4ToU32(bg), 4.0f * scale);
    draw->AddRect(start, end, ImGui::ColorConvertFloat4ToU32(hovered ? TransdersalColors::kAccent : TransdersalColors::kBorder), 4.0f * scale);

    const float iconSize = 29.0f * scale;
    const ImVec2 iconMin(start.x + 8.0f * scale, start.y + 9.0f * scale);
    const ImVec2 iconMax(iconMin.x + iconSize, iconMin.y + iconSize);
    draw->AddRectFilled(iconMin, iconMax, ImGui::ColorConvertFloat4ToU32(entry.color), 4.0f * scale);
    const ImVec2 markSize = ImGui::CalcTextSize(entry.mark);
    draw->AddText(ImVec2(iconMin.x + (iconSize - markSize.x) * 0.5f, iconMin.y + (iconSize - markSize.y) * 0.5f),
        IM_COL32(12, 20, 20, 255), entry.mark);

    const float textX = iconMax.x + 10.0f * scale;
    draw->AddText(ImVec2(textX, start.y + 7.0f * scale), ImGui::ColorConvertFloat4ToU32(TransdersalColors::kText), entry.name);
    draw->AddText(ImVec2(textX, start.y + 26.0f * scale), ImGui::ColorConvertFloat4ToU32(TransdersalColors::kTextSub), entry.description);
    ImGui::Dummy(ImVec2(0.0f, 5.0f * scale));
    ImGui::PopID();
    return clicked;
}

void DrawActorList(EditorState& state, const ActorEntry* entries, std::size_t count, float scale) {
    bool found = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (!MatchesSearch(entries[i], state.placeActorSearchBuf.data())) continue;
        found = true;
        if (DrawActorCard(entries[i], scale) && state.actions.createEntity) {
            state.actions.createEntity(entries[i].kind);
        }
    }
    if (!found) ImGui::TextDisabled("No actors match this search.");
}
}

void DrawPlaceActorsPanel(EditorState& state) {
    const float scale = state.host.Fonts().scale;
    ImGui::TextColored(TransdersalColors::kAccent, "ADD TO SCENE");
    ImGui::TextDisabled("Choose an object to create.");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##PlaceActorSearch", "Search actors...", state.placeActorSearchBuf.data(), state.placeActorSearchBuf.size());

    static const ActorEntry basic[] = {
        {"Empty Actor", "Empty", "Scene object", "A", ImVec4(0.36f, 0.73f, 0.77f, 1.0f)},
        {"Camera", "Camera", "View component", "C", ImVec4(0.41f, 0.66f, 0.91f, 1.0f)},
    };
    static const ActorEntry lights[] = {
        {"Directional Light", "DirectionalLight", "Global illumination", "D", ImVec4(0.96f, 0.72f, 0.34f, 1.0f)},
        {"Point Light", "PointLight", "Local light source", "P", ImVec4(0.96f, 0.72f, 0.34f, 1.0f)},
        {"Spot Light", "SpotLight", "Cone light source", "S", ImVec4(0.96f, 0.72f, 0.34f, 1.0f)},
        {"Rect Light", "RectLight", "Area light source", "R", ImVec4(0.96f, 0.72f, 0.34f, 1.0f)},
    };
    static const ActorEntry shapes[] = {
        {"Cube", "Cube", "Static mesh primitive", "C", ImVec4(0.34f, 0.76f, 0.65f, 1.0f)},
        {"Sphere", "Sphere", "Static mesh primitive", "S", ImVec4(0.34f, 0.76f, 0.65f, 1.0f)},
        {"Plane", "Plane", "Static mesh primitive", "P", ImVec4(0.34f, 0.76f, 0.65f, 1.0f)},
    };

    ImGui::Spacing();
    ImGui::BeginDisabled(state.playing);
    if (ImGui::BeginTabBar("##PlaceActorCategories", ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem("Basic")) {
            ImGui::Spacing();
            DrawActorList(state, basic, std::size(basic), scale);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Lights")) {
            ImGui::Spacing();
            DrawActorList(state, lights, std::size(lights), scale);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Shapes")) {
            ImGui::Spacing();
            DrawActorList(state, shapes, std::size(shapes), scale);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndDisabled();
    if (state.playing) {
        ImGui::Spacing();
        ImGui::TextDisabled("Stop Play mode to edit the scene.");
    }
}

} // namespace Transdersal::EditorUI::Panels
