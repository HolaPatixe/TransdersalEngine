#include "EditorPanels.h"
#include "ImGuiTheme.h"
#include "../Core/Log.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <string>

namespace Transdersal::EditorUI::Panels {
namespace {
std::string LowerAscii(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool Matches(const Core::LogEntry& entry, const char* query) {
    if (!query || !*query) return true;
    const std::string needle = LowerAscii(query);
    return LowerAscii(entry.category).find(needle) != std::string::npos ||
        LowerAscii(entry.message).find(needle) != std::string::npos;
}
}

void DrawOutputLogPanel(EditorState& state) {
    const float scale = state.host.Fonts().scale;
    auto logs = Core::Log::Entries();

    ImGui::SetNextItemWidth((std::max)(140.0f * scale, ImGui::GetContentRegionAvail().x * 0.36f));
    ImGui::InputTextWithHint("##OutputLogSearch", "Filter messages...", state.outputLogSearchBuf.data(), state.outputLogSearchBuf.size());
    ImGui::SameLine();
    auto filterButton = [](const char* label, bool& enabled) {
        if (enabled) ImGui::PushStyleColor(ImGuiCol_Button, TransdersalColors::kAccentActive);
        const bool clicked = ImGui::SmallButton(label);
        if (enabled) ImGui::PopStyleColor();
        if (clicked) enabled = !enabled;
    };
    filterButton("INFO", state.outputLogShowInfo);
    ImGui::SameLine();
    filterButton("WARN", state.outputLogShowWarnings);
    ImGui::SameLine();
    filterButton("ERROR", state.outputLogShowErrors);
    ImGui::SameLine();
    ImGui::TextDisabled("%zu entries", logs.size());
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize("Clear").x - 18.0f * scale);
    if (ImGui::SmallButton("Clear")) {
        Core::Log::Clear();
        logs.clear();
    }

    ImGui::Separator();
    if (ImGui::BeginChild("##OutputLogEntries", ImVec2(0.0f, 0.0f), false,
        ImGuiWindowFlags_HorizontalScrollbar)) {
        const bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 8.0f;
        std::size_t visibleCount = 0;
        for (const auto& entry : logs) {
            const bool enabled = entry.level == Core::LogLevel::Error ? state.outputLogShowErrors
                : entry.level == Core::LogLevel::Warning ? state.outputLogShowWarnings : state.outputLogShowInfo;
            if (!enabled || !Matches(entry, state.outputLogSearchBuf.data())) continue;
            ++visibleCount;
            const ImVec4 color = entry.level == Core::LogLevel::Error ? TransdersalColors::kError
                : entry.level == Core::LogLevel::Warning ? TransdersalColors::kWarning : TransdersalColors::kTextSub;
            const char* tag = entry.level == Core::LogLevel::Error ? "ERROR"
                : entry.level == Core::LogLevel::Warning ? "WARN " : "INFO ";
            ImGui::TextColored(color, "[%s]", tag);
            ImGui::SameLine(0.0f, 6.0f * scale);
            ImGui::TextColored(TransdersalColors::kAccent, "[%s]", entry.category.c_str());
            ImGui::SameLine(0.0f, 6.0f * scale);
            ImGui::TextUnformatted(entry.message.c_str());
        }
        if (visibleCount == 0) ImGui::TextDisabled("No log entries match the current filters.");
        if (wasAtBottom) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

} // namespace Transdersal::EditorUI::Panels
