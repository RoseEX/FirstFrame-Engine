#pragma once
#include "simulation/character.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstring>
#include <optional>

namespace firstframe {
template<class DrawThumbnail>
std::optional<std::size_t> frame_timeline(Animation& animation, std::size_t selected,
    bool playing, DrawThumbnail thumbnail) {
    std::optional<std::size_t> selection;
    std::optional<std::array<std::size_t, 2>> reorder;
    if (ImGui::BeginChild("Frame timeline", {0, 98}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        std::size_t tick = 0;
        for (std::size_t index = 0; index < animation.frames.size(); ++index) {
            const auto& frame = animation.frames[index];
            ImGui::PushID(static_cast<int>(index));
            if (index != 0) ImGui::SameLine();
            const float width = 64.0f + std::min(frame.ticks, 48);
            if (ImGui::Selectable("##Frame", index == selected, 0, {width, 60})) selection = index;
            if (!playing && ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("FF_FRAME", &index, sizeof(index));
                ImGui::Text("Move frame %zu", index + 1);
                ImGui::EndDragDropSource();
            }
            if (!playing && ImGui::BeginDragDropTarget()) {
                if (const auto* payload = ImGui::AcceptDragDropPayload("FF_FRAME")) {
                    std::size_t from = 0;
                    std::memcpy(&from, payload->Data, sizeof(from));
                    if (from != index && from < animation.frames.size()) reorder = {from, index};
                }
                ImGui::EndDragDropTarget();
            }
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
    if (reorder) {
        const auto [from, to] = *reorder;
        auto first = animation.frames.begin() + std::min(from, to);
        const auto last = animation.frames.begin() + std::max(from, to) + 1;
        std::rotate(first, from < to ? first + 1 : last - 1, last);
        selection = to;
    }
    return selection;
}
}
