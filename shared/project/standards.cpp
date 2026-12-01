#include "project/standards.hpp"

namespace firstframe {
unsigned linked_standards(const StandardLinks& links, std::string_view id) {
    const auto found = links.find(id);
    return found == links.end() ? 0 : found->second;
}

void set_standard_links(StandardLinks& links, const std::string& id, unsigned mask) {
    if (mask) links[id] = mask;
    else links.erase(id);
}

void apply_standards(Character& definition, const CharacterStandards& defaults, unsigned mask) {
    if (mask & standard_bit(CharacterStandard::Health)) definition.max_health = defaults.health;
    if (mask & standard_bit(CharacterStandard::Meter)) {
        definition.meter_max = defaults.meter_max;
        definition.meter_start = defaults.meter_start;
    }
    if (mask & standard_bit(CharacterStandard::WakeUp)) definition.wake_up = defaults.wake_up;
    if (mask & standard_bit(CharacterStandard::Forward)) definition.movement.forward = defaults.movement.forward;
    if (mask & standard_bit(CharacterStandard::Backward)) definition.movement.backward = defaults.movement.backward;
    if (mask & standard_bit(CharacterStandard::Jump)) definition.movement.jump = defaults.movement.jump;
    if (mask & standard_bit(CharacterStandard::Gravity)) definition.movement.gravity = defaults.movement.gravity;
}

void apply_standards(Stage& definition, const Stage& defaults, unsigned mask) {
    if (mask & standard_bit(StageStandard::Geometry)) {
        definition.left = defaults.left;
        definition.right = defaults.right;
        definition.ground = defaults.ground;
        definition.camera_left = defaults.camera_left;
        definition.camera_right = defaults.camera_right;
        definition.spawn = defaults.spawn;
    }
    if (mask & standard_bit(StageStandard::RoundTime)) definition.round_seconds = defaults.round_seconds;
    if (mask & standard_bit(StageStandard::Zoom)) definition.camera_zoom = defaults.camera_zoom;
    if (mask & standard_bit(StageStandard::CameraOffset)) definition.camera_offset = defaults.camera_offset;
    if (mask & standard_bit(StageStandard::Parallax)) definition.parallax = defaults.parallax;
}

Character ProjectStandards::resolve(const Character& definition) const {
    auto effective = definition;
    apply_standards(effective, character, linked_standards(character_links, definition.id));
    return effective;
}

Stage ProjectStandards::resolve(const Stage& definition) const {
    auto effective = definition;
    apply_standards(effective, stage, linked_standards(stage_links, definition.id));
    return effective;
}
}
