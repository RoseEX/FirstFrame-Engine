#include "project/characters_json.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {
using Json = nlohmann::json;
constexpr std::array kinds{"Hit", "Hurt", "Push"};

int integer(const Json& value, int lower, int upper) {
    if (!value.is_number_integer() ||
        (value.is_number_unsigned() && value.get<std::uint64_t>() > static_cast<unsigned>(upper))) {
        throw std::runtime_error("Expected an integer within the supported character data range.");
    }
    const auto number = value.get<std::int64_t>();
    if (number < lower || number > upper) {
        throw std::runtime_error("Character data value is outside the supported range.");
    }
    return static_cast<int>(number);
}

void check_array(const Json& array, std::size_t maximum) {
    if (!array.is_array() || array.size() > maximum) {
        throw std::runtime_error("Invalid character data list.");
    }
}

std::string checked_id(const Json& value, std::set<std::string>& ids) {
    const auto id = value.at("id").get<std::string>();
    if (!valid_object_id(id) || !ids.insert(id).second) {
        throw std::runtime_error("Character object IDs must be valid and unique within their list.");
    }
    return id;
}

std::string string_field(const Json& field, std::size_t maximum, bool required) {
    const auto value = field.get<std::string>();
    if (value.size() > maximum || value.find_first_of("\r\n\t") != std::string::npos ||
        value.find('\0') != std::string::npos || (required && value.find_first_not_of(' ') == std::string::npos)) {
        throw std::runtime_error("Invalid character text field.");
    }
    return value;
}

Rect read_rect(const Json& data, bool source, bool push = false) {
    check_array(data, 4);
    if (data.size() != 4) {
        throw std::runtime_error("Expected four rectangle coordinates.");
    }
    const int limit = source ? 16384 : (push ? 128 : 4096);
    Rect rect{integer(data[0], source ? 0 : -limit, limit),
        integer(data[1], source ? 0 : -limit, limit),
        integer(data[2], source ? 0 : 1, limit), integer(data[3], source ? 0 : 1, limit)};
    if (source && ((rect.width == 0) != (rect.height == 0))) {
        throw std::runtime_error("A sprite region needs both dimensions, or two zeros for the full image.");
    }
    return rect;
}

Json rect_json(Rect rect) {
    return Json::array({rect.x, rect.y, rect.width, rect.height});
}

Animation read_animation(const Json& data) {
    Animation animation;
    animation.loop = data.at("loop").get<bool>();
    const auto& frames = data.at("frames");
    check_array(frames, 256);
    std::set<std::string> frame_ids;
    for (const auto& value : frames) {
        AnimationFrame frame;
        frame.id = checked_id(value, frame_ids);
        frame.sprite = string_field(value.at("sprite"), 8192, false);
        frame.source = read_rect(value.at("source"), true);
        frame.origin_x = integer(value.at("originX"), -16384, 16384);
        frame.origin_y = integer(value.at("originY"), -16384, 16384);
        frame.ticks = integer(value.at("ticks"), 1, 600);
        frame.marker = string_field(value.at("marker"), 100, false);
        const auto& boxes = value.at("boxes");
        check_array(boxes, 64);
        std::set<std::string> box_ids;
        for (const auto& box : boxes) {
            const auto kind = box.at("kind").get<std::string>();
            const auto found = std::find(kinds.begin(), kinds.end(), kind);
            if (found == kinds.end()) {
                throw std::runtime_error("Unknown collision box category.");
            }
            const auto category = static_cast<BoxKind>(found - kinds.begin());
            frame.boxes.push_back({checked_id(box, box_ids), category,
                read_rect(box.at("rect"), false, category == BoxKind::Push)});
        }
        animation.frames.push_back(std::move(frame));
    }
    return animation;
}

using ObjectIndex = std::map<std::string, const Json*>;

ObjectIndex index_objects(const Json& rows) {
    ObjectIndex result;
    for (const auto& row : rows) {
        result.emplace(row.at("id").get<std::string>(), &row);
    }
    return result;
}

Json previous_object(const ObjectIndex& index, const std::string& id) {
    const auto found = index.find(id);
    return found == index.end() ? Json::object() : *found->second;
}

Json update_animation(const Animation& animation, Json data) {
    const auto old_frames = data.value("frames", Json::array());
    const auto frame_index = index_objects(old_frames);
    auto frames = Json::array();
    for (const auto& frame : animation.frames) {
        auto updated = previous_object(frame_index, frame.id);
        const auto old_boxes = updated.value("boxes", Json::array());
        const auto box_index = index_objects(old_boxes);
        auto boxes = Json::array();
        for (const auto& box : frame.boxes) {
            auto box_data = previous_object(box_index, box.id);
            box_data.update(Json{{"id", box.id}, {"kind", kinds.at(static_cast<std::size_t>(box.kind))},
                {"rect", rect_json(box.rect)}});
            boxes.push_back(std::move(box_data));
        }
        updated.update(Json{{"id", frame.id}, {"sprite", frame.sprite}, {"source", rect_json(frame.source)},
            {"originX", frame.origin_x}, {"originY", frame.origin_y}, {"ticks", frame.ticks},
            {"marker", frame.marker}, {"boxes", std::move(boxes)}});
        frames.push_back(std::move(updated));
    }
    data["loop"] = animation.loop;
    data["frames"] = std::move(frames);
    return data;
}
}

bool valid_object_id(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

std::vector<Character> read_characters(const Json& definitions) {
    check_array(definitions, 128);
    std::vector<Character> characters;
    std::set<std::string> ids;
    for (const auto& data : definitions) {
        Character character;
        character.id = checked_id(data, ids);
        character.name = string_field(data.at("name"), 100, true);
        const auto& movement = data.at("movement");
        const int unit = static_cast<int>(Fixed::scale);
        character.movement = {
            Fixed::raw(integer(movement.at("forward"), 0, 64 * unit)),
            Fixed::raw(integer(movement.at("backward"), 0, 64 * unit)),
            Fixed::raw(integer(movement.at("jump"), 0, 64 * unit)),
            Fixed::raw(integer(movement.at("gravity"), 1, 32 * unit))
        };
        const auto& animations = data.at("animations");
        if (!animations.is_object()) {
            throw std::runtime_error("Character animations must be an object.");
        }
        for (std::size_t i = 0; i < motion_names.size(); ++i) {
            const std::string key(motion_names[i]);
            if (animations.contains(key)) {
                character.animations[i] = read_animation(animations.at(key));
            }
        }
        characters.push_back(std::move(character));
    }
    return characters;
}

Json write_characters(const std::vector<Character>& characters, const Json& previous) {
    const auto index = index_objects(previous);
    auto result = Json::array();
    for (const auto& character : characters) {
        auto updated = previous_object(index, character.id);
        updated["id"] = character.id;
        updated["name"] = character.name;
        auto& move = updated["movement"];
        if (move.is_null()) {
            move = Json::object();
        }
        move.update(Json{{"forward", character.movement.forward.bits()}, {"backward", character.movement.backward.bits()},
            {"jump", character.movement.jump.bits()}, {"gravity", character.movement.gravity.bits()}});

        auto& animations = updated["animations"];
        if (animations.is_null()) {
            animations = Json::object();
        }
        for (std::size_t i = 0; i < motion_names.size(); ++i) {
            const std::string key(motion_names[i]);
            animations[key] = update_animation(character.animations[i], animations.value(key, Json::object()));
        }
        result.push_back(std::move(updated));
    }
    return result;
}
}
