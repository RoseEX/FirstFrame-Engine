#pragma once
#include "simulation/character.hpp"
#include "application/studio_ui.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstring>
#include <optional>
#include <set>

namespace firstframe {
template<class DrawThumbnail>
std::optional<std::size_t> frame_timeline(Animation& animation, std::size_t selected,
    bool playing, float zoom, const std::set<std::string>& group, DrawThumbnail thumbnail) {
    std::optional<std::size_t> selection;
    std::optional<std::array<std::size_t, 2>> reorder;
    const float height = 68 * zoom;
    if (ImGui::BeginChild("Frame timeline", {0, height + 42}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        std::size_t tick = 0;
        for (std::size_t index = 0; index < animation.frames.size(); ++index) {
            const auto& frame = animation.frames[index];
            ImGui::PushID(frame.id.c_str());
            if (index != 0) ImGui::SameLine();
            const float width = (76.0f + std::min(frame.ticks, 48)) * zoom;
            if (ImGui::Selectable("##Frame", index == selected || group.contains(frame.id), 0, {width, height})) selection = index;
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
                thumbnail(frame, ImVec2{(min.x + max.x) / 2, min.y + height * .38f});
                auto* draw = ImGui::GetWindowDrawList();
                const auto label = std::to_string(index + 1) + " / " + std::to_string(frame.ticks) + "t";
                draw->AddText({min.x + 7, max.y - ImGui::GetTextLineHeight() - 3}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
                if (!frame.marker.empty()) {
                    const ImVec2 marker{max.x - 11, min.y + 12};
                    draw->AddQuadFilled({marker.x, marker.y - 4}, {marker.x + 4, marker.y},
                        {marker.x, marker.y + 4}, {marker.x - 4, marker.y}, ImGui::GetColorU32(ImGuiCol_CheckMark));
                }
                if (index == selected) {
                    draw->AddLine(min, {max.x, min.y}, ImGui::GetColorU32(ImGuiCol_SliderGrabActive), 3);
                }
            }
            if (playing && !studio_ui::reduced_motion() && index == selected && !ImGui::IsItemVisible() &&
                !ImGui::IsWindowHovered()) {
                ImGui::SetScrollHereX(0.5f);
            }
            studio_ui::tooltip("Frame %zu | starts at tick %zu | %d ticks%s%s", index + 1, tick, frame.ticks,
                frame.marker.empty() ? "" : "\nMarker: ", frame.marker.c_str());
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
