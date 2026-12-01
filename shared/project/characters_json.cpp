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

ResourceGate read_gate(const Json& data) {
    return {string_field(data.value("resource", Json("")), 32, false), setting(data, "cost", 0, 0, 10000)};
}

GameplayDefinition read_gameplay(const Json& data) {
    GameplayDefinition gameplay;
    gameplay.walk = data.value("walk", true);
    gameplay.jump = data.value("jump", true);
    gameplay.crouch = data.value("crouch", true);
    gameplay.initial_state = data.value("initialState", std::string{});
    gameplay.intro_cue = string_field(data.value("introCue", Json("")), max_script_name, false);
    gameplay.outro_cue = string_field(data.value("outroCue", Json("")), max_script_name, false);
    for (const auto& cue : {gameplay.intro_cue, gameplay.outro_cue})
        if (!cue.empty() && !valid_script_name(cue)) throw std::runtime_error("Invalid character cue name.");
    const auto resources = data.value("resources", Json::array());
    const auto abilities = data.value("abilities", Json::array());
    const auto states = data.value("states", Json::array());
    const auto movesets = data.value("movesets", Json::array());
    const auto transitions = data.value("transitions", Json::array());
    check_array(resources, 32);
    check_array(abilities, 128);
    check_array(states, 128);
    check_array(movesets, 128);
    check_array(transitions, 256);
    std::set<std::string> ids;
    for (const auto& row : resources) {
        const auto maximum = setting(row, "maximum", 100, 1, 10000);
        gameplay.resources.push_back({checked_id(row, ids), string_field(row.at("name"), 100, true),
            maximum, setting(row, "initial", 0, 0, maximum), setting(row, "onHit", 0, 0, maximum),
            row.value("gauge", true)});
    }
    ids.clear();
    for (const auto& row : movesets)
        gameplay.movesets.push_back({checked_id(row, ids), string_field(row.at("name"), 100, true)});
    ids.clear();
    for (const auto& row : states) {
        gameplay.states.push_back({checked_id(row, ids), string_field(row.at("name"), 100, true),
            string_field(row.value("moveset", Json("")), 32, false)});
        if (!gameplay.states.back().moveset.empty() &&
            gameplay_index(gameplay.movesets, gameplay.states.back().moveset) == no_attack)
            throw std::runtime_error("A character state references a missing moveset.");
    }
    if (!gameplay.initial_state.empty() && gameplay_index(gameplay.states, gameplay.initial_state) == no_attack)
        throw std::runtime_error("Initial character state is missing.");
    ids.clear();
    for (const auto& row : abilities) {
        MovementAbility ability;
        ability.id = checked_id(row, ids);
        ability.name = string_field(row.at("name"), 100, true);
        ability.kind = read_choice<AbilityKind>(row, "kind", ability_kind_names);
        ability.context = read_choice<AttackContext>(row, "context", attack_context_names);
        ability.enabled = row.value("enabled", true);
        ability.allow_attacks = row.value("allowAttacks", false);
        ability.preserve_momentum = row.value("preserveMomentum", false);
        ability.speed = setting(row, "speed", 8, 0, 64);
        ability.vertical = setting(row, "vertical", 0, -64, 64);
        ability.acceleration = setting(row, "acceleration", 64, 0, 64);
        ability.deceleration = setting(row, "deceleration", 64, 0, 64);
        ability.distance = setting(row, "distance", 0, 0, 4096);
        ability.startup = setting(row, "startup", 0, 0, 600);
        ability.duration = setting(row, "duration", 10, 1, 600);
        ability.recovery = setting(row, "recovery", 0, 0, 600);
        ability.attack_start = setting(row, "attackStart", 0, 0, 1799);
        ability.attack_ticks = setting(row, "attackTicks", 1800, 1, 1800);
        ability.cooldown = setting(row, "cooldown", 0, 0, 1800);
        ability.uses = setting(row, "uses", 0, 0, 600);
        ability.gravity = setting(row, "gravity", 100, 0, 400);
        ability.invulnerable_start = setting(row, "invulnerableStart", 0, 0, 1800);
        ability.invulnerable_ticks = setting(row, "invulnerableTicks", 0, 0, 1800);
        ability.clip = read_choice<std::uint8_t>(row, "clip", motion_names);
        ability.animation = string_field(row.value("animation", Json("")), 32, false);
        ability.required_state = string_field(row.value("state", Json("")), 32, false);
        ability.resource = read_gate(row);
        ability.lua_condition = string_field(row.value("luaCondition", Json("")), max_script_name, false);
        gameplay.abilities.push_back(std::move(ability));
    }
    ids.clear();
    for (const auto& row : transitions) {
        auto& rule = gameplay.transitions.emplace_back();
        rule.id = checked_id(row, ids);
        rule.from = string_field(row.value("from", Json("")), 32, false);
        rule.to = string_field(row.at("to"), 32, true);
        rule.action = string_field(row.value("action", Json("")), 32, false);
        rule.context = read_choice<AttackContext>(row, "context", attack_context_names);
        rule.maximum_health = setting(row, "maximumHealth", 10000, 0, 10000);
        rule.minimum_age = setting(row, "minimumAge", 0, 0, 60000);
        rule.priority = setting(row, "priority", 0, -1000, 1000);
        rule.resource = read_gate(row);
        rule.lua_condition = string_field(row.value("luaCondition", Json("")), max_script_name, false);
        if (gameplay_index(gameplay.states, rule.to) == no_attack ||
            (!rule.from.empty() && gameplay_index(gameplay.states, rule.from) == no_attack))
            throw std::runtime_error("A transition references a missing character state.");
    }
    return gameplay;
}

template<class Collection, class Update>
Json update_gameplay_rows(Json old, const Collection& items, Update update) {
    const auto index = index_objects(old);
    auto rows = Json::array();
    for (const auto& item : items) {
        auto row = previous_object(index, item.id);
        row["id"] = item.id;
        row.update(update(item));
        rows.push_back(std::move(row));
    }
    return rows;
}

Json update_gameplay(const GameplayDefinition& value, Json data) {
    data.update(Json{{"walk", value.walk}, {"jump", value.jump}, {"crouch", value.crouch},
        {"initialState", value.initial_state}, {"introCue", value.intro_cue}, {"outroCue", value.outro_cue}});
    data["resources"] = update_gameplay_rows(data.value("resources", Json::array()), value.resources, [](const auto& item) {
        return Json{{"name", item.name}, {"maximum", item.maximum}, {"initial", item.initial}, {"onHit", item.on_hit},
            {"gauge", item.gauge}};
    });
    data["states"] = update_gameplay_rows(data.value("states", Json::array()), value.states, [](const auto& item) {
        return Json{{"name", item.name}, {"moveset", item.moveset}};
    });
    data["movesets"] = update_gameplay_rows(data.value("movesets", Json::array()), value.movesets, [](const auto& item) {
        return Json{{"name", item.name}};
    });
    data["abilities"] = update_gameplay_rows(data.value("abilities", Json::array()), value.abilities, [](const auto& item) {
        return Json{{"name", item.name}, {"kind", ability_kind_names.at(static_cast<std::size_t>(item.kind))},
            {"context", attack_context_names.at(static_cast<std::size_t>(item.context))}, {"enabled", item.enabled},
            {"allowAttacks", item.allow_attacks}, {"preserveMomentum", item.preserve_momentum},
            {"speed", item.speed}, {"vertical", item.vertical}, {"acceleration", item.acceleration},
            {"deceleration", item.deceleration}, {"distance", item.distance}, {"startup", item.startup},
            {"duration", item.duration}, {"recovery", item.recovery}, {"cooldown", item.cooldown},
            {"attackStart", item.attack_start}, {"attackTicks", item.attack_ticks},
            {"uses", item.uses}, {"gravity", item.gravity}, {"invulnerableStart", item.invulnerable_start},
            {"invulnerableTicks", item.invulnerable_ticks}, {"clip", motion_names.at(item.clip)}, {"animation", item.animation},
            {"state", item.required_state}, {"resource", item.resource.id}, {"cost", item.resource.cost},
            {"luaCondition", item.lua_condition}};
    });
    data["transitions"] = update_gameplay_rows(data.value("transitions", Json::array()), value.transitions, [](const auto& item) {
        return Json{{"from", item.from}, {"to", item.to}, {"action", item.action},
            {"context", attack_context_names.at(static_cast<std::size_t>(item.context))},
            {"maximumHealth", item.maximum_health}, {"minimumAge", item.minimum_age},
            {"priority", item.priority}, {"resource", item.resource.id}, {"cost", item.resource.cost},
            {"luaCondition", item.lua_condition}};
    });
    return data;
}

ScriptDefinition read_script(const Json& data) {
    integer(data.at("apiVersion"), script_api_version, script_api_version);
    auto source = data.at("source").get<std::string>();
    if (source.size() > max_script_source || source.find('\0') != std::string::npos) {
        throw std::runtime_error("Character scripts must be source text up to 16 KiB.");
    }
    return {data.value("enabled", false), data.value("attacks", false), data.value("cinematics", false), std::move(source)};
}

void read_commands(Character& character, const Json& combat, int schema) {
    character.button_fallback = combat.value("buttonFallback", true);
    const auto scaling = combat.value("comboScaling", Json::object());
    character.combo_decay = setting(scaling, "decay", 0, 0, 100);
    character.combo_minimum = setting(scaling, "minimum", 20, 1, 100);
    const auto rows = combat.value("commands", Json::array());
    check_array(rows, schema >= 7 ? max_project_commands : max_commands);
    std::set<std::string> ids;
    for (const auto& row : rows) {
        Command command;
        command.id = checked_id(row, ids);
        command.name = string_field(row.at("name"), 100, true);
        command.button = read_choice<std::uint8_t>(row, "button", action_names);
        command.target = schema >= 9 && row.at("target") == "None" ?
            no_command_target : read_choice<std::uint8_t>(row, "target", action_names);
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
        if (schema >= 7 && row.contains("input")) {
            const auto& input = row.at("input");
            command.permissive = input.value("permissive", false);
            command.destination = string_field(input.value("attack", Json("")), 32, false);
            command.ability = string_field(input.value("ability", Json("")), 32, false);
            command.context = read_choice<AttackContext>(input, "context", attack_context_names);
            command.required_state = string_field(input.value("state", Json("")), max_script_name, false);
            command.required_ability = string_field(input.value("requiredAbility", Json("")), 32, false);
            command.buffer_ticks = setting(input, "bufferTicks", 6, 1, 120);
            command.chord_ticks = setting(input, "chordTicks", 0, 0, InputState::history_size - 2);
            command.sequence_ticks = setting(input, "sequenceTicks", 10, 1, InputState::history_size - 2);
            command.lua_condition = string_field(input.value("luaCondition", Json("")), max_script_name, false);
            const auto actions = input.value("actions", Json::array());
            check_array(actions, action_capacity);
            std::set<std::string> seen;
            for (const auto& action : actions) {
                auto id = string_field(action, 32, true);
                if (!seen.insert(id).second) throw std::runtime_error("A command chord repeats an input action.");
                command.actions.push_back(std::move(id));
            }
            const auto sequence = input.value("sequence", Json::array());
            check_array(sequence, max_motion_steps);
            for (const auto& action : sequence) command.sequence.push_back(string_field(action, 32, true));
        }
        character.commands.push_back(std::move(command));
    }
}

void read_routes(Attack& attack, const Json& value, int schema) {
    const auto rows = value.value("cancelRoutes", Json::array());
    check_array(rows, max_cancel_routes);
    std::set<std::string> ids;
    for (const auto& row : rows) {
        attack.cancels.push_back({checked_id(row, ids),
            read_choice<std::uint8_t>(row, "target", action_names),
            setting(row, "first", 0, 0, 1799), setting(row, "ticks", 8, 1, 1800),
            read_choice<CancelCondition>(row, "condition", cancel_condition_names)});
        if (schema >= 7) {
            attack.cancels.back().destination = string_field(row.value("attack", Json("")), 32, false);
            attack.cancels.back().ability = string_field(row.value("ability", Json("")), 32, false);
            attack.cancels.back().lua_condition = string_field(row.value("luaCondition", Json("")), max_script_name, false);
        }
    }
}

Json update_commands(const std::vector<Command>& commands, const Json& old_rows) {
    const auto index = index_objects(old_rows);
    auto rows = Json::array();
    for (const auto& command : commands) {
        auto row = previous_object(index, command.id);
        row.update(Json{{"id", command.id}, {"name", command.name}, {"button", action_names.at(command.button)},
            {"target", command.target == no_command_target ? "None" : action_names.at(command.target)},
            {"priority", command.priority}, {"motion", command.motion},
            {"motionTicks", command.motion_ticks}, {"endGrace", command.end_grace},
            {"chargeDirection", command.charge_direction}, {"chargeTicks", command.charge_ticks}});
        if (command.extended() || command.permissive || row.contains("input")) {
            auto input = row.value("input", Json::object());
            input.update(Json{{"actions", command.actions}, {"attack", command.destination}, {"ability", command.ability},
                {"context", attack_context_names.at(static_cast<std::size_t>(command.context))},
                {"state", command.required_state}, {"requiredAbility", command.required_ability},
                {"bufferTicks", command.buffer_ticks},
                {"chordTicks", command.chord_ticks}, {"permissive", command.permissive},
                {"sequence", command.sequence}, {"sequenceTicks", command.sequence_ticks},
                {"luaCondition", command.lua_condition}});
            row["input"] = std::move(input);
        }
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
        if (!route.destination.empty() || row.contains("attack")) row["attack"] = route.destination;
        if (!route.ability.empty() || row.contains("ability")) row["ability"] = route.ability;
        if (!route.lua_condition.empty() || row.contains("luaCondition")) row["luaCondition"] = route.lua_condition;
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

void read_attack_gameplay(Attack& attack, const Json& value) {
    const auto rules = value.value("gameplay", Json::object());
    attack.moveset = string_field(rules.value("moveset", Json("")), 32, false);
    attack.animation = string_field(rules.value("animation", Json("")), 32, false);
    attack.resource = read_gate(rules);
    attack.airborne_script = rules.value("airborneScript", false);
    attack.minimum_combo = setting(rules, "minimumCombo", 0, 0, 65535);
    attack.maximum_combo = setting(rules, "maximumCombo", 0, 0, 65535);
    attack.required_state = string_field(rules.value("state", Json("")), 32, false);
    if (rules.contains("context")) attack.required_context = read_choice<AttackContext>(rules, "context", attack_context_names);
    if (attack.maximum_combo && attack.maximum_combo < attack.minimum_combo)
        throw std::runtime_error("Maximum combo hits is below the minimum.");
    attack.lua_condition = string_field(rules.value("luaCondition", Json("")), max_script_name, false);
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
        if (schema >= 7) read_attack_gameplay(character.attacks[i], attack);
        if (schema >= 5) {
            read_routes(character.attacks[i], attack, schema);
        }
    }
    if (schema >= 5) {
        if (schema >= 7) {
            const auto extra = combat.value("extraAttacks", Json::array());
            if (!extra.is_array()) throw std::runtime_error("Extra attacks must be a list.");
            std::set<std::string> ids;
            for (const auto& row : extra) {
                auto attack = read_attack(row, true);
                attack.id = checked_id(row, ids);
                read_attack_gameplay(attack, row);
                read_routes(attack, row, schema);
                character.attacks.push_back(std::move(attack));
            }
        }
        read_commands(character, combat, schema);
        for (const auto& command : character.commands) {
            if (!command.destination.empty() && attack_index(character, command.destination) == no_attack)
                throw std::runtime_error("A command references a missing attack.");
        }
        for (const auto& attack : character.attacks) {
            for (const auto& route : attack.cancels) {
                if (!route.destination.empty() && attack_index(character, route.destination) == no_attack)
                    throw std::runtime_error("A cancel route references a missing attack.");
            }
        }
    }
}

Json update_attack(const Attack& attack, Json value) {
    value.update(Json{{"enabled", attack.enabled}, {"name", attack.name},
        {"clip", motion_names.at(static_cast<std::size_t>(attack.clip))}, {"startup", attack.startup},
        {"active", attack.active}, {"recovery", attack.recovery}, {"damage", attack.damage},
        {"hitstun", attack.hitstun}, {"blockstun", attack.blockstun}, {"hitstop", attack.hitstop},
        {"knockback", attack.knockback}, {"frameHitboxes", attack.frame_hitboxes}, {"hitbox", rect_json(attack.hitbox)}});
    if (attack.advanced != AdvancedAttack{} || value.contains("advanced"))
        value["advanced"] = update_advanced(attack.advanced, value.value("advanced", Json::object()));
    if (!attack.cancels.empty() || value.contains("cancelRoutes"))
        value["cancelRoutes"] = update_routes(attack.cancels, value.value("cancelRoutes", Json::array()));
    if (!attack.moveset.empty() || !attack.animation.empty() || attack.resource != ResourceGate{} || attack.airborne_script ||
        attack.minimum_combo || attack.maximum_combo || !attack.required_state.empty() ||
        attack.required_context != AttackContext::Any ||
        !attack.lua_condition.empty() || value.contains("gameplay")) {
        auto rules = value.value("gameplay", Json::object());
        rules.update(Json{{"moveset", attack.moveset}, {"animation", attack.animation},
            {"resource", attack.resource.id}, {"cost", attack.resource.cost},
            {"airborneScript", attack.airborne_script}, {"luaCondition", attack.lua_condition},
            {"minimumCombo", attack.minimum_combo}, {"maximumCombo", attack.maximum_combo},
            {"state", attack.required_state}, {"context", attack_context_names.at(static_cast<std::size_t>(attack.required_context))}});
        value["gameplay"] = std::move(rules);
    }
    return value;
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
        attacks[key] = update_attack(character.attacks.at(i), attacks.value(key, Json::object()));
    }
    if (character.attacks.size() > action_names.size() || data.contains("extraAttacks")) {
        const auto old = data.value("extraAttacks", Json::array());
        const auto previous = index_objects(old);
        auto extra = Json::array();
        for (const auto& attack : std::span(character.attacks).subspan(action_names.size())) {
            auto row = update_attack(attack, previous_object(previous, attack.id));
            row["id"] = attack.id;
            extra.push_back(std::move(row));
        }
        data["extraAttacks"] = std::move(extra);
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
        if (schema >= 11) character.portrait = string_field(data.value("portrait", Json("")), 8192, false);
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
            if (schema >= 7) character.script.gameplay = data.at("script").value("gameplay", false);
        }
        if (schema >= 7) {
            const auto custom = data.value("customAnimations", Json::array());
            check_array(custom, 256);
            std::set<std::string> animation_ids;
            for (const auto& clip : custom)
                character.custom_animations.push_back({checked_id(clip, animation_ids),
                    string_field(clip.at("name"), 100, true), read_animation(clip, true)});
            character.gameplay = read_gameplay(data.value("gameplay", Json::object()));
            const auto validate_gate = [&](const ResourceGate& gate) {
                if (gate.id.empty()) {
                    if (gate.cost != 0) throw std::runtime_error("Choose a resource for the cost.");
                    return;
                }
                const auto index = gameplay_index(character.gameplay.resources, gate.id);
                if (index == no_attack || gate.cost > character.gameplay.resources[index].maximum)
                    throw std::runtime_error("Invalid resource or activation cost.");
            };
            const auto validate_ability = [&](const std::string& id) {
                if (!id.empty() && gameplay_index(character.gameplay.abilities, id) == no_attack)
                    throw std::runtime_error("A command or cancel references a missing movement ability.");
            };
            for (const auto& command : character.commands) {
                validate_ability(command.ability);
                validate_ability(command.required_ability);
            }
            const auto validate_animation = [&](const std::string& id) {
                if (!id.empty() && gameplay_index(character.custom_animations, id) == no_attack)
                    throw std::runtime_error("A move references a missing custom animation.");
            };
            for (const auto& ability : character.gameplay.abilities) {
                validate_gate(ability.resource);
                validate_animation(ability.animation);
            }
            for (const auto& transition : character.gameplay.transitions) validate_gate(transition.resource);
            for (const auto& attack : character.attacks) {
                validate_gate(attack.resource);
                validate_animation(attack.animation);
                if (!attack.moveset.empty() && gameplay_index(character.gameplay.movesets, attack.moveset) == no_attack)
                    throw std::runtime_error("An attack references a missing moveset.");
                for (const auto& route : attack.cancels) validate_ability(route.ability);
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
        if (!character.portrait.empty() || updated.contains("portrait")) updated["portrait"] = character.portrait;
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
        if (!character.custom_animations.empty() || updated.contains("customAnimations")) {
            const auto previous = updated.value("customAnimations", Json::array());
            const auto index = index_objects(previous);
            auto clips = Json::array();
            for (const auto& clip : character.custom_animations) {
                auto row = update_animation(clip.clip, previous_object(index, clip.id));
                row["id"] = clip.id;
                row["name"] = clip.name;
                clips.push_back(std::move(row));
            }
            updated["customAnimations"] = std::move(clips);
        }
        if (character.gameplay != GameplayDefinition{} || updated.contains("gameplay"))
            updated["gameplay"] = update_gameplay(character.gameplay, updated.value("gameplay", Json::object()));
        if (character.script != ScriptDefinition{} || updated.contains("script")) {
            const auto& script = character.script;
            auto settings = updated.value("script", Json::object());
            settings.update(Json{{"apiVersion", script_api_version}, {"enabled", script.enabled},
                {"attacks", script.attacks}, {"cinematics", script.cinematics}, {"source", script.source}});
            if (script.gameplay || settings.contains("gameplay")) settings["gameplay"] = script.gameplay;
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

std::vector<Stage> read_stages(const Json& definitions, bool extended) {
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
        if (extended) {
            const auto view = data.value("presentation", Json::object());
            stage.camera_zoom = setting(view, "zoom", 100, 25, 300);
            stage.camera_offset = setting(view, "offset", 0, -240, 240);
            stage.parallax = setting(view, "parallax", 100, 0, 200);
            stage.foreground = string_field(view.value("foreground", Json("")), 8192, false);
            stage.music = string_field(view.value("music", Json("")), 8192, false);
            const auto clear = view.value("clearColor", Json::array({22, 32, 50}));
            if (!clear.is_array() || clear.size() != 3) throw std::runtime_error("Stage clear color needs three components.");
            const auto channel = [&](std::size_t i) { return static_cast<std::uint8_t>(integer(clear[i], 0, 255)); };
            stage.clear_color = {channel(0), channel(1), channel(2)};
        }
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
        const Stage defaults;
        if (stage.camera_zoom != defaults.camera_zoom || stage.camera_offset || stage.parallax != defaults.parallax ||
            stage.clear_color != defaults.clear_color || !stage.foreground.empty() || !stage.music.empty() ||
            data.contains("presentation")) {
            auto view = data.value("presentation", Json::object());
            view.update(Json{{"zoom", stage.camera_zoom}, {"offset", stage.camera_offset}, {"parallax", stage.parallax},
                {"foreground", stage.foreground}, {"music", stage.music}, {"clearColor", stage.clear_color}});
            data["presentation"] = std::move(view);
        }
        result.push_back(std::move(data));
    }
    return result;
}
}
