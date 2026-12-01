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
constexpr std::array kinds{"Hit", "Hurt", "Push", "Throw"};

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

Animation read_animation(const Json& data, bool expanded) {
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
            if (found == kinds.end() || (!expanded && kind == "Throw")) {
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

template<class Enum, std::size_t N>
Enum read_choice(const Json& object, const char* field, const std::array<std::string_view, N>& names) {
    const auto value = object.value(field, std::string(names.front()));
    const auto found = std::find(names.begin(), names.end(), value);
    if (found == names.end()) {
        throw std::runtime_error(std::string("Unknown combat setting: ") + field);
    }
    return static_cast<Enum>(found - names.begin());
}

int setting(const Json& object, const char* field, int fallback, int minimum, int maximum) {
    return integer(object.value(field, Json(fallback)), minimum, maximum);
}

ScriptDefinition read_script(const Json& data) {
    integer(data.at("apiVersion"), script_api_version, script_api_version);
    auto source = data.at("source").get<std::string>();
    if (source.size() > max_script_source || source.find('\0') != std::string::npos) {
        throw std::runtime_error("Character scripts must be source text up to 16 KiB.");
    }
    return {data.value("enabled", false), data.value("attacks", false), data.value("cinematics", false), std::move(source)};
}

void read_commands(Character& character, const Json& combat) {
    character.button_fallback = combat.value("buttonFallback", true);
    const auto scaling = combat.value("comboScaling", Json::object());
    character.combo_decay = setting(scaling, "decay", 0, 0, 100);
    character.combo_minimum = setting(scaling, "minimum", 20, 1, 100);
    const auto rows = combat.value("commands", Json::array());
    check_array(rows, max_commands);
    std::set<std::string> ids;
    for (const auto& row : rows) {
        Command command;
        command.id = checked_id(row, ids);
        command.name = string_field(row.at("name"), 100, true);
        command.button = read_choice<std::uint8_t>(row, "button", action_names);
        command.target = read_choice<std::uint8_t>(row, "target", action_names);
        command.priority = setting(row, "priority", 0, -1000, 1000);
        command.motion_ticks = setting(row, "motionTicks", 18, 1, 60);
        command.end_grace = setting(row, "endGrace", 3, 0, 12);
        command.charge_direction = static_cast<std::uint8_t>(setting(row, "chargeDirection", 0, 0, 9));
        command.charge_ticks = setting(row, "chargeTicks", 45, 1, 180);
        if (command.charge_direction == 5) {
            throw std::runtime_error("A charge must hold a non-neutral direction.");
        }
        const auto motion = row.value("motion", Json::array());
        check_array(motion, max_motion_steps);
        for (const auto& step : motion) {
            command.motion.push_back(static_cast<std::uint8_t>(integer(step, 1, 9)));
        }
        character.commands.push_back(std::move(command));
    }
}

void read_routes(Attack& attack, const Json& value) {
    const auto rows = value.value("cancelRoutes", Json::array());
    check_array(rows, max_cancel_routes);
    std::set<std::string> ids;
    for (const auto& row : rows) {
        attack.cancels.push_back({checked_id(row, ids),
            read_choice<std::uint8_t>(row, "target", action_names),
            setting(row, "first", 0, 0, 1799), setting(row, "ticks", 8, 1, 1800),
            read_choice<CancelCondition>(row, "condition", cancel_condition_names)});
    }
}

Json update_commands(const std::vector<Command>& commands, const Json& old_rows) {
    const auto index = index_objects(old_rows);
    auto rows = Json::array();
    for (const auto& command : commands) {
        auto row = previous_object(index, command.id);
        row.update(Json{{"id", command.id}, {"name", command.name}, {"button", action_names.at(command.button)},
            {"target", action_names.at(command.target)}, {"priority", command.priority}, {"motion", command.motion},
            {"motionTicks", command.motion_ticks}, {"endGrace", command.end_grace},
            {"chargeDirection", command.charge_direction}, {"chargeTicks", command.charge_ticks}});
        rows.push_back(std::move(row));
    }
    return rows;
}

Json update_routes(const std::vector<CancelRoute>& routes, const Json& old_rows) {
    const auto index = index_objects(old_rows);
    auto rows = Json::array();
    for (const auto& route : routes) {
        auto row = previous_object(index, route.id);
        row.update(Json{{"id", route.id}, {"target", action_names.at(route.target)}, {"first", route.first},
            {"ticks", route.ticks}, {"condition", cancel_condition_names.at(static_cast<std::size_t>(route.condition))}});
        rows.push_back(std::move(row));
    }
    return rows;
}

AdvancedAttack read_advanced(const Json& data) {
    AdvancedAttack move;
    move.kind = read_choice<AttackKind>(data, "kind", attack_kind_names);
    move.guard = read_choice<GuardLevel>(data, "guard", guard_level_names);
    move.launch = setting(data, "launch", 0, 0, 64);
    move.knockdown = setting(data, "knockdown", 0, 0, 600);
    move.counter_damage = setting(data, "counterDamage", 0, 0, 10000);
    move.counter_stun = setting(data, "counterStun", 0, 0, 600);
    move.invulnerable = {setting(data, "invulnerableStart", 0, 0, 1800),
        setting(data, "invulnerableTicks", 0, 0, 1800)};
    move.armor = {setting(data, "armorStart", 0, 0, 1800), setting(data, "armorTicks", 0, 0, 1800)};
    move.armor_hits = setting(data, "armorHits", 0, 0, 64);
    move.projectile_speed = setting(data, "projectileSpeed", 12, 1, 128);
    move.projectile_lifetime = setting(data, "projectileLifetime", 60, 1, 1800);
    move.meter_cost = setting(data, "meterCost", 0, 0, 10000);
    move.meter_gain = setting(data, "meterGain", 0, 0, 10000);
    move.super_freeze = setting(data, "superFreeze", 0, 0, 600);
    const auto cue = data.value("cue", Json::object());
    move.cue.trigger = read_choice<CueTrigger>(cue, "trigger", cue_trigger_names);
    move.cue.delay = setting(cue, "delay", 0, 0, 1800);
    move.cue.name = string_field(cue.value("name", Json("")), 100, move.cue.trigger != CueTrigger::Off);
    return move;
}

Json update_advanced(const AdvancedAttack& move, Json data) {
    data.update(Json{{"kind", attack_kind_names.at(static_cast<std::size_t>(move.kind))},
        {"guard", guard_level_names.at(static_cast<std::size_t>(move.guard))},
        {"launch", move.launch}, {"knockdown", move.knockdown},
        {"counterDamage", move.counter_damage}, {"counterStun", move.counter_stun},
        {"invulnerableStart", move.invulnerable.start}, {"invulnerableTicks", move.invulnerable.ticks},
        {"armorStart", move.armor.start}, {"armorTicks", move.armor.ticks}, {"armorHits", move.armor_hits},
        {"projectileSpeed", move.projectile_speed}, {"projectileLifetime", move.projectile_lifetime},
        {"meterCost", move.meter_cost}, {"meterGain", move.meter_gain}, {"superFreeze", move.super_freeze}});
    auto cue = data.value("cue", Json::object());
    cue.update(Json{{"trigger", cue_trigger_names.at(static_cast<std::size_t>(move.cue.trigger))},
        {"delay", move.cue.delay}, {"name", move.cue.name}});
    data["cue"] = std::move(cue);
    return data;
}

Attack read_attack(const Json& value, bool expanded) {
    Attack attack;
    attack.enabled = value.at("enabled").get<bool>();
    attack.name = string_field(value.at("name"), 100, true);
    const auto clip = value.at("clip").get<std::string>();
    const auto end = expanded ? motion_names.end() : motion_names.begin() + legacy_motion_count;
    const auto found = std::find(motion_names.begin(), end, clip);
    if (found == end) {
        throw std::runtime_error("Unknown attack animation.");
    }
    attack.clip = static_cast<Motion>(found - motion_names.begin());
    attack.startup = integer(value.at("startup"), 0, 600);
    attack.active = integer(value.at("active"), 1, 600);
    attack.recovery = integer(value.at("recovery"), 0, 600);
    attack.damage = integer(value.at("damage"), 0, 10000);
    attack.hitstun = integer(value.at("hitstun"), 0, 600);
    attack.blockstun = integer(value.at("blockstun"), 0, 600);
    attack.hitstop = integer(value.at("hitstop"), 0, 600);
    attack.knockback = integer(value.at("knockback"), 0, 64);
    attack.frame_hitboxes = value.at("frameHitboxes").get<bool>();
    attack.hitbox = read_rect(value.at("hitbox"), false);
    if (expanded) {
        attack.advanced = read_advanced(value.value("advanced", Json::object()));
    }
    return attack;
}

void read_combat(Character& character, const Json& combat, int schema) {
    character.max_health = integer(combat.at("maxHealth"), 1, 10000);
    if (schema >= 4) {
        const auto data = combat.value("advanced", Json::object());
        character.meter_max = setting(data, "meterMax", 0, 0, 10000);
        character.meter_start = setting(data, "meterStart", 0, 0, character.meter_max);
        character.wake_up = setting(data, "wakeUp", 0, 0, 600);
    }
    const auto& priority = combat.at("priority");
    check_array(priority, 4);
    if (priority.size() != 4) {
        throw std::runtime_error("Attack priority must contain L, M, H, S once each.");
    }
    std::set<int> used;
    for (std::size_t i = 0; i < action_names.size(); ++i) {
        const auto key = priority[i].get<std::string>();
        const auto found = std::find(action_names.begin(), action_names.end(), key);
        const auto slot = static_cast<int>(found - action_names.begin());
        if (found == action_names.end() || !used.insert(slot).second) {
            throw std::runtime_error("Attack priority must contain L, M, H, S once each.");
        }
        character.attack_priority[i] = slot;
        const auto& attack = combat.at("attacks").at(std::string(action_names[i]));
        character.attacks[i] = read_attack(attack, schema >= 4);
        if (schema >= 5) {
            read_routes(character.attacks[i], attack);
        }
    }
    if (schema >= 5) {
        read_commands(character, combat);
    }
}

Json update_combat(const Character& character, Json data) {
    data["maxHealth"] = character.max_health;
    if (!character.commands.empty() || data.contains("commands")) {
        data["commands"] = update_commands(character.commands, data.value("commands", Json::array()));
    }
    if (!character.button_fallback || data.contains("buttonFallback")) {
        data["buttonFallback"] = character.button_fallback;
    }
    if (character.combo_decay != 0 || character.combo_minimum != 20 || data.contains("comboScaling")) {
        auto scaling = data.value("comboScaling", Json::object());
        scaling.update(Json{{"decay", character.combo_decay}, {"minimum", character.combo_minimum}});
        data["comboScaling"] = std::move(scaling);
    }
    if (character.meter_max || character.meter_start || character.wake_up || data.contains("advanced")) {
        auto advanced = data.value("advanced", Json::object());
        advanced.update(Json{{"meterMax", character.meter_max}, {"meterStart", character.meter_start},
            {"wakeUp", character.wake_up}});
        data["advanced"] = std::move(advanced);
    }
    auto priority = Json::array();
    auto& attacks = data["attacks"];
    if (attacks.is_null()) {
        attacks = Json::object();
    }
    for (std::size_t i = 0; i < action_names.size(); ++i) {
        priority.push_back(action_names.at(character.attack_priority[i]));
        const auto key = std::string(action_names[i]);
        const auto& a = character.attacks[i];
        auto value = attacks.value(key, Json::object());
        value.update(Json{{"enabled", a.enabled}, {"name", a.name},
            {"clip", motion_names.at(static_cast<std::size_t>(a.clip))},
            {"startup", a.startup}, {"active", a.active}, {"recovery", a.recovery}, {"damage", a.damage},
            {"hitstun", a.hitstun}, {"blockstun", a.blockstun}, {"hitstop", a.hitstop},
            {"knockback", a.knockback}, {"frameHitboxes", a.frame_hitboxes}, {"hitbox", rect_json(a.hitbox)}});
        if (a.advanced != AdvancedAttack{} || value.contains("advanced")) {
            value["advanced"] = update_advanced(a.advanced, value.value("advanced", Json::object()));
        }
        if (!a.cancels.empty() || value.contains("cancelRoutes")) {
            value["cancelRoutes"] = update_routes(a.cancels, value.value("cancelRoutes", Json::array()));
        }
        attacks[key] = std::move(value);
    }
    data["priority"] = std::move(priority);
    return data;
}
}

bool valid_object_id(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

std::vector<Character> read_characters(const Json& definitions, int schema) {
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
        const auto clip_count = schema >= 4 ? motion_names.size() : (schema == 3 ? legacy_motion_count : std::size_t{7});
        for (std::size_t i = 0; i < clip_count; ++i) {
            const std::string key(motion_names[i]);
            if (animations.contains(key)) {
                character.animations[i] = read_animation(animations.at(key), schema >= 4);
            }
        }
        if (schema >= 3) {
            read_combat(character, data.at("combat"), schema);
            const auto appearance = data.value("spriteAppearance", Json::object());
            character.sprite_appearance.scale_percent = integer(appearance.value("scalePercent", Json(100)),
                SpriteAppearance::min_scale, SpriteAppearance::max_scale);
            character.sprite_appearance.flip_horizontal = appearance.value("flipHorizontal", false);
        }
        if (schema >= 6 && data.contains("script")) {
            character.script = read_script(data.at("script"));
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
        updated["combat"] = update_combat(character, updated.value("combat", Json::object()));
        if (character.script != ScriptDefinition{} || updated.contains("script")) {
            const auto& script = character.script;
            auto settings = updated.value("script", Json::object());
            settings.update(Json{{"apiVersion", script_api_version}, {"enabled", script.enabled},
                {"attacks", script.attacks}, {"cinematics", script.cinematics}, {"source", script.source}});
            updated["script"] = std::move(settings);
        }
        const auto& appearance = character.sprite_appearance;
        if (appearance != SpriteAppearance{} || updated.contains("spriteAppearance")) {
            auto settings = updated.value("spriteAppearance", Json::object());
            settings["scalePercent"] = appearance.scale_percent;
            settings["flipHorizontal"] = appearance.flip_horizontal;
            updated["spriteAppearance"] = std::move(settings);
        }
        result.push_back(std::move(updated));
    }
    return result;
}

std::vector<Stage> read_stages(const Json& definitions) {
    check_array(definitions, 128);
    std::vector<Stage> stages;
    std::set<std::string> ids;
    for (const auto& data : definitions) {
        Stage stage;
        stage.id = checked_id(data, ids);
        stage.name = string_field(data.at("name"), 100, true);
        stage.background = string_field(data.at("background"), 8192, false);
        stage.left = integer(data.at("left"), -4096, 4096);
        stage.right = integer(data.at("right"), -4096, 4096);
        stage.ground = integer(data.at("ground"), -1024, 1024);
        if (stage.right - stage.left < 256) {
            throw std::runtime_error("Stage boundaries must be at least 256 pixels apart.");
        }
        stage.camera_left = integer(data.at("cameraLeft"), stage.left, stage.right);
        stage.camera_right = integer(data.at("cameraRight"), stage.camera_left, stage.right);
        stage.round_seconds = integer(data.at("roundSeconds"), 0, 999);
        const auto& spawn = data.at("spawn");
        check_array(spawn, 2);
        if (spawn.size() != 2) {
            throw std::runtime_error("Stage spawn must contain two positions.");
        }
        for (std::size_t i = 0; i < stage.spawn.size(); ++i) {
            stage.spawn[i] = integer(spawn[i], stage.left + 12, stage.right - 12);
        }
        stages.push_back(std::move(stage));
    }
    return stages;
}

Json write_stages(const std::vector<Stage>& stages, const Json& previous) {
    const auto index = index_objects(previous);
    auto result = Json::array();
    for (const auto& stage : stages) {
        auto data = previous_object(index, stage.id);
        data.update(Json{{"id", stage.id}, {"name", stage.name}, {"background", stage.background},
            {"left", stage.left}, {"right", stage.right}, {"ground", stage.ground}, {"spawn", stage.spawn},
            {"cameraLeft", stage.camera_left}, {"cameraRight", stage.camera_right}, {"roundSeconds", stage.round_seconds}});
        result.push_back(std::move(data));
    }
    return result;
}
}
