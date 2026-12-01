#pragma once
#include "simulation/character.hpp"
#include <imgui.h>
#include <algorithm>
#include <optional>

namespace firstframe {
template<class DrawThumbnail>
std::optional<std::size_t> frame_timeline(const Animation& animation, std::size_t selected,
    bool playing, DrawThumbnail thumbnail) {
    std::optional<std::size_t> selection;
    if (ImGui::BeginChild("Frame timeline", {0, 98}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        std::size_t tick = 0;
        for (std::size_t index = 0; index < animation.frames.size(); ++index) {
            const auto& frame = animation.frames[index];
            ImGui::PushID(static_cast<int>(index));
            if (index != 0) ImGui::SameLine();
            const float width = 64.0f + std::min(frame.ticks, 48);
            if (ImGui::Selectable("##Frame", index == selected, 0, {width, 60})) selection = index;
            if (ImGui::IsItemVisible()) {
                const auto min = ImGui::GetItemRectMin();
                const auto max = ImGui::GetItemRectMax();
                thumbnail(frame, ImVec2{(min.x + max.x) / 2, min.y + 21});
                auto* draw = ImGui::GetWindowDrawList();
                const auto label = std::to_string(index + 1) + " / " + std::to_string(frame.ticks) + "t";
                draw->AddText({min.x + 7, min.y + 43}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
                if (index == selected) {
                    draw->AddLine(min, {max.x, min.y}, ImGui::GetColorU32(ImGuiCol_SliderGrabActive), 3);
                }
            }
            if (playing && index == selected && !ImGui::IsItemVisible() && !ImGui::IsWindowHovered()) {
                ImGui::SetScrollHereX(0.5f);
            }
            ImGui::SetItemTooltip("Frame %zu · starts at tick %zu · %d ticks", index + 1, tick, frame.ticks);
            tick += frame.ticks;
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    return selection;
}
}
