#include "simulation/script.hpp"
#include "simulation/character.hpp"

#include <algorithm>
#include <charconv>
#include <limits>

#ifdef FIRSTFRAME_ENABLE_LUA
#include <cstdlib>
#include <memory>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}
#endif

namespace firstframe {
namespace {
bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
}

std::string_view script_name(const ScriptName& name) {
    return {name.data(), static_cast<std::size_t>(std::ranges::find(name, '\0') - name.begin())};
}

bool valid_script_name(std::string_view name) {
    return !name.empty() && name.size() <= max_script_name && letter(name.front()) &&
        std::ranges::all_of(name, [](char c) { return letter(c) || digit(c) || c == '-'; });
}

std::string_view script_fault_message(ScriptFault fault) {
    switch (fault) {
    case ScriptFault::None: return {};
    case ScriptFault::InvalidSource: return "Invalid Lua source. Open the Scripts tab and select Validate source.";
    case ScriptFault::Runtime: return "Lua runtime error or denied API call.";
    case ScriptFault::Instructions: return "Lua instruction budget exceeded.";
    case ScriptFault::Memory: return "Lua memory budget exceeded.";
    case ScriptFault::Unavailable: return "Lua scripting is disabled in this build.";
    }
    return {};
}

std::uint32_t advance_rng(std::uint32_t value) {
    value ^= value << 13;
    value ^= value >> 17;
    return value ^ (value << 5);
}

#ifdef FIRSTFRAME_ENABLE_LUA
namespace {
constexpr std::size_t memory_limit = 256 * 1024;
constexpr int instruction_limit = 8192;
static_assert(sizeof(lua_Integer) == sizeof(std::int64_t));

// Skip Lua long strings and comments, including delimiters with equals signs.
bool skip_long(std::string_view source, std::size_t& offset) {
    if (offset >= source.size() || source[offset] != '[') {
        return false;
    }
    std::size_t opening = offset + 1;
    while (opening < source.size() && source[opening] == '=') {
        ++opening;
    }
    if (opening == source.size() || source[opening] != '[') {
        return false;
    }
    const auto equals = opening - offset - 1;
    for (offset = opening + 1; offset < source.size(); ++offset) {
        if (source[offset] != ']') {
            continue;
        }
        std::size_t closing = offset + 1;
        while (closing < source.size() && source[closing] == '=') {
            ++closing;
        }
        if (closing < source.size() && source[closing] == ']' && closing - offset - 1 == equals) {
            offset = closing + 1;
            return true;
        }
        offset = closing - 1;
    }
    return true; // Lua's parser reports the unfinished string or comment.
}

std::string_view source_error(std::string_view source) {
    if (source.size() > max_script_source || source.find('\0') != source.npos ||
        source.starts_with("\x1b")) {
        return "Use Lua source text up to 16 KiB.";
    }
    for (std::size_t offset = 0; offset < source.size();) {
        const char c = source[offset];
        const auto rest = source.substr(offset);
        if (rest.starts_with("--")) {
            offset += 2;
            if (!skip_long(source, offset)) {
                const auto newline = source.find_first_of("\r\n", offset);
                offset = newline == source.npos ? source.size() : newline + 1;
            }
        } else if (skip_long(source, offset)) {
            continue;
        } else if (c == '\'' || c == '"') {
            ++offset;
            while (offset < source.size()) {
                const auto next = source[offset++];
                if (next == c) {
                    break;
                }
                if (next == '\\' && offset < source.size()) {
                    ++offset;
                }
            }
        } else if (letter(c)) {
            do {
                ++offset;
            } while (offset < source.size() && (letter(source[offset]) || digit(source[offset])));
        } else if (digit(c)) {
            const auto start = offset;
            do {
                ++offset;
            } while (offset < source.size() && (letter(source[offset]) || digit(source[offset]) || source[offset] == '.'));
            auto token = source.substr(start, offset - start);
            const bool hex = token.starts_with("0x") || token.starts_with("0X");
            if (hex) {
                token.remove_prefix(2);
            }
            std::uint64_t number = 0;
            const auto parsed = std::from_chars(token.data(), token.data() + token.size(), number, hex ? 16 : 10);
            if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() ||
                (!hex && number > std::uint64_t(std::numeric_limits<std::int64_t>::max()))) {
                return "Gameplay scripts require integer literals within the Lua 64-bit range.";
            }
        } else if (rest.starts_with("//") || rest.starts_with("..")) {
            offset += 2;
        } else if (c == '/' || c == '^' || (c == '.' && rest.size() > 1 && digit(rest[1]))) {
            return "Use integer operations in gameplay scripts. Use // for integer division.";
        } else if (c == '{' || c == '}') {
            return "Gameplay scripts use scalar locals and functions. Use ff.get and ff.set for persistent resources.";
        } else {
            ++offset;
        }
    }
    return {};
}

struct Budget {
    std::size_t used = 0;
    bool instruction_fault = false;
};

void* allocate(void* opaque, void* pointer, std::size_t old, std::size_t size) {
    auto& budget = *static_cast<Budget*>(opaque);
    if (!pointer) {
        old = 0;
    }
    if (size == 0) {
        std::free(pointer);
        budget.used -= old;
        return nullptr;
    }
    if (size > memory_limit - (budget.used - old)) {
        return nullptr;
    }
    if (auto* next = std::realloc(pointer, size)) {
        budget.used = budget.used - old + size;
        return next;
    }
    return nullptr;
}

using Vm = std::unique_ptr<lua_State, decltype(&lua_close)>;
Vm fresh_vm(Budget& budget) { return Vm(lua_newstate(allocate, &budget), lua_close); }

void instruction_hook(lua_State* vm, lua_Debug*) {
    void* opaque = nullptr;
    lua_getallocf(vm, &opaque);
    static_cast<Budget*>(opaque)->instruction_fault = true;
    luaL_error(vm, "Instruction budget exceeded.");
}

struct Invocation {
    const ScriptDefinition& definition;
    const ScriptContext& context;
    ScriptResult& result;
    bool transitioned = false;
};

Invocation& invocation(lua_State* vm) { return **static_cast<Invocation**>(lua_getextraspace(vm)); }

std::string_view string_arg(lua_State* vm, int index) {
    luaL_checktype(vm, index, LUA_TSTRING);
    std::size_t length = 0;
    const auto* value = lua_tolstring(vm, index, &length);
    return {value, length};
}

lua_Integer integer_arg(lua_State* vm, int index, lua_Integer low, lua_Integer high) {
    if (!lua_isinteger(vm, index)) {
        luaL_argerror(vm, index, "expected an integer");
    }
    const auto value = lua_tointeger(vm, index);
    if (value < low || value > high) {
        luaL_argerror(vm, index, "integer is outside the supported range");
    }
    return value;
}

ScriptName name_arg(lua_State* vm, int index, bool allow_empty = false) {
    const auto name = string_arg(vm, index);
    if (!valid_script_name(name) && !(allow_empty && name.empty())) {
        luaL_argerror(vm, index, "expected a name of up to 32 ASCII characters");
    }
    ScriptName result{};
    std::ranges::copy(name, result.begin());
    return result;
}

int push(lua_State* vm, std::string_view value) {
    lua_pushlstring(vm, value.empty() ? "" : value.data(), value.size());
    return 1;
}

int push(lua_State* vm, lua_Integer value) {
    lua_pushinteger(vm, value);
    return 1;
}

int read_only(lua_State* vm) { return luaL_error(vm, "Use locals and the FirstFrame API."); }

void require_effects(lua_State* vm) {
    if (invocation(vm).context.event == ScriptEvent::CinematicCondition ||
        invocation(vm).context.event == ScriptEvent::GameplayCondition) {
        luaL_error(vm, "Conditions can only read gameplay state.");
    }
}

int get_resource(lua_State* vm) {
    const auto name = name_arg(vm, 1);
    const auto& resources = invocation(vm).result.state.resources;
    const auto found = std::ranges::find(resources, name, &ScriptResource::name);
    return push(vm, found == resources.end() ? 0 : found->value);
}

int set_resource(lua_State* vm) {
    require_effects(vm);
    const auto name = name_arg(vm, 1);
    const auto value = static_cast<std::int32_t>(integer_arg(vm, 2,
        std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
    auto& resources = invocation(vm).result.state.resources;
    auto found = std::ranges::find(resources, name, &ScriptResource::name);
    if (found == resources.end() && value != 0) {
        found = std::ranges::find(resources, ScriptName{}, &ScriptResource::name);
        if (found == resources.end()) {
            return luaL_error(vm, "Maximum of eight nonzero gameplay resources.");
        }
    }
    if (found != resources.end()) {
        *found = value == 0 ? ScriptResource{} : ScriptResource{name, value};
        std::ranges::sort(resources, {}, &ScriptResource::name);
    }
    return 0;
}

int transition(lua_State* vm) {
    require_effects(vm);
    const auto name = name_arg(vm, 1, true);
    auto& call = invocation(vm);
    auto& state = call.result.state;
    if (state.state != name) {
        state.state = name;
        state.age = 0;
        call.transitioned = true;
    }
    return 0;
}

int random(lua_State* vm) {
    require_effects(vm);
    const auto maximum = integer_arg(vm, 1, 1, std::numeric_limits<std::int32_t>::max());
    auto& rng = invocation(vm).result.rng;
    rng = advance_rng(rng);
    return push(vm, 1 + rng % maximum);
}

Control control_arg(lua_State* vm) {
    static constexpr std::array<std::string_view, 4> keys{"Left", "Right", "Down", "Up"};
    const auto key = string_arg(vm, 1);
    const auto found = std::ranges::find(keys, key);
    if (found != keys.end()) return static_cast<Control>(found - keys.begin());
    const auto* layout = invocation(vm).context.layout;
    static const InputLayout defaults;
    const auto action = find_action(layout ? *layout : defaults, key);
    if (!action) luaL_argerror(vm, 1, "unknown logical input");
    return *action;
}

int held(lua_State* vm) {
    lua_pushboolean(vm, invocation(vm).context.held.has(control_arg(vm)));
    return 1;
}

int pressed(lua_State* vm) {
    lua_pushboolean(vm, invocation(vm).context.pressed.has(control_arg(vm)));
    return 1;
}

int attack(lua_State* vm) {
    auto& call = invocation(vm);
    if (!call.definition.attacks || call.context.event != ScriptEvent::Tick) {
        return luaL_error(vm, "Attack requests require the attack capability and the tick event.");
    }
    if (call.result.attack_slot != no_script_attack) {
        return luaL_error(vm, "Only one attack may be requested per tick.");
    }
    const auto id = string_arg(vm, 1);
    const auto move = call.context.character ? attack_index(*call.context.character, id) : no_attack;
    if (move == no_attack) return luaL_argerror(vm, 1, "unknown attack ID");
    call.result.attack = {static_cast<int>(integer_arg(vm, 2, 0, 10000)),
        static_cast<int>(integer_arg(vm, 3, 0, 600)), static_cast<int>(integer_arg(vm, 4, 0, 64))};
    call.result.attack_slot = move;
    return 0;
}

int cue(lua_State* vm) {
    require_effects(vm);
    auto& call = invocation(vm);
    if (!call.definition.cinematics || !script_name(call.result.cue).empty()) {
        return luaL_error(vm, "Request one cue per event with the cinematic capability enabled.");
    }
    call.result.cue = name_arg(vm, 1);
    const int first = call.context.event == ScriptEvent::Cinematic ? 1 : 0;
    call.result.delay = static_cast<int>(integer_arg(vm, 2, first, 1800));
    return 0;
}

int authored_resource(lua_State* vm) {
    const auto& call = invocation(vm);
    if (!call.context.character || !call.context.gameplay) return luaL_error(vm, "No authored gameplay context.");
    const auto index = gameplay_index(call.context.character->gameplay.resources, string_arg(vm, 1));
    if (index == no_attack) return luaL_argerror(vm, 1, "unknown resource ID");
    return push(vm, call.result.resource == index ? call.result.resource_value : call.context.gameplay->resources[index]);
}

int change_resource(lua_State* vm) {
    require_effects(vm);
    auto& call = invocation(vm);
    if (!call.definition.gameplay || !call.context.character || call.result.resource != no_attack)
        return luaL_error(vm, "The gameplay capability allows one resource update per invocation.");
    const auto& definitions = call.context.character->gameplay.resources;
    const auto index = gameplay_index(definitions, string_arg(vm, 1));
    if (index == no_attack) return luaL_argerror(vm, 1, "unknown resource ID");
    call.result.resource = index;
    call.result.resource_value = static_cast<int>(integer_arg(vm, 2, 0, definitions[index].maximum));
    return 0;
}

int request_movement(lua_State* vm) {
    auto& call = invocation(vm);
    if (!call.definition.gameplay || !call.context.character || call.context.event != ScriptEvent::Tick ||
        call.result.movement != no_attack)
        return luaL_error(vm, "The gameplay capability allows one movement request per tick.");
    const auto index = gameplay_index(call.context.character->gameplay.abilities, string_arg(vm, 1));
    if (index == no_attack) return luaL_argerror(vm, 1, "unknown movement ability ID");
    call.result.movement = index;
    return 0;
}

int request_state(lua_State* vm) {
    require_effects(vm);
    auto& call = invocation(vm);
    if (!call.definition.gameplay || !call.context.character)
        return luaL_error(vm, "State changes require the gameplay capability.");
    const auto index = gameplay_index(call.context.character->gameplay.states, string_arg(vm, 1));
    if (index == no_attack) return luaL_argerror(vm, 1, "unknown state ID");
    call.result.state_change = index;
    return 0;
}

int fields(lua_State* vm) {
    const auto& call = invocation(vm);
    const auto key = lua_type(vm, 2) == LUA_TSTRING ? string_arg(vm, 2) : std::string_view{};
    const auto& context = call.context;
    if (key == "version") return push(vm, script_api_version);
    if (key == "event") {
        static constexpr std::array<std::string_view, 5> names{"tick", "cinematic_condition", "cinematic", "condition", "movement"};
        return push(vm, names[static_cast<std::size_t>(context.event)]);
    }
    if (key == "tick") return push(vm, context.gameplay_tick);
    if (key == "actor") return push(vm, context.actor);
    if (key == "target") return push(vm, context.target);
    if (key == "health") return push(vm, context.health);
    if (key == "opponent_health") return push(vm, context.opponent_health);
    if (key == "meter") return push(vm, context.meter);
    if (key == "direction") return push(vm, context.direction);
    if (key == "motion") return push(vm, context.motion);
    if (key == "state") return push(vm, script_name(call.result.state.state));
    if (key == "state_age") return push(vm, call.result.state.age);
    if (key == "cue") return push(vm, context.event == ScriptEvent::GameplayCondition ? std::string_view{} : context.cue);
    if (key == "condition") return push(vm, context.event == ScriptEvent::GameplayCondition ? context.cue : std::string_view{});
    if (key == "ability") {
        const auto index = context.gameplay ? context.gameplay->ability : no_attack;
        return push(vm, index == no_attack ? std::string_view{} :
            std::string_view(context.character->gameplay.abilities[index].id));
    }
    if (key == "character_state") {
        const auto index = context.gameplay ? context.gameplay->state : no_attack;
        return push(vm, index == no_attack ? std::string_view{} :
            std::string_view(context.character->gameplay.states[index].id));
    }
    static constexpr std::array functions{
        luaL_Reg{"get", get_resource}, luaL_Reg{"set", set_resource}, luaL_Reg{"transition", transition},
        luaL_Reg{"random", random}, luaL_Reg{"held", held}, luaL_Reg{"pressed", pressed},
        luaL_Reg{"attack", attack}, luaL_Reg{"trigger", cue}, luaL_Reg{"resource", authored_resource},
        luaL_Reg{"set_resource", change_resource}, luaL_Reg{"move", request_movement}, luaL_Reg{"change_state", request_state}};
    const auto found = std::ranges::find_if(functions, [key](luaL_Reg function) { return key == function.name; });
    if (found == functions.end()) {
        lua_pushnil(vm);
    } else {
        lua_pushcfunction(vm, found->func);
    }
    return 1;
}

int global(lua_State* vm) {
    if (lua_type(vm, 2) == LUA_TSTRING && string_arg(vm, 2) == "ff") {
        lua_pushvalue(vm, lua_upvalueindex(1));
    } else {
        lua_pushnil(vm);
    }
    return 1;
}

void read_only_metatable(lua_State* vm) {
    // The top stack item is the __index function for the table below it.
    lua_createtable(vm, 0, 2);
    lua_insert(vm, -2);
    lua_setfield(vm, -2, "__index");
    lua_pushcfunction(vm, read_only);
    lua_setfield(vm, -2, "__newindex");
    lua_setmetatable(vm, -2);
}

int execute(lua_State* vm) {
    lua_createtable(vm, 0, 0); // environment
    lua_createtable(vm, 0, 0); // ff proxy
    lua_pushcfunction(vm, fields);
    read_only_metatable(vm);
    lua_pushcclosure(vm, global, 1);
    read_only_metatable(vm);
    if (!lua_setupvalue(vm, 1, 1)) {
        lua_pop(vm, 1);
    }
    lua_call(vm, 0, 1);
    if ((invocation(vm).context.event == ScriptEvent::CinematicCondition ||
        invocation(vm).context.event == ScriptEvent::GameplayCondition) &&
        !lua_isnil(vm, -1) && !lua_isboolean(vm, -1)) {
        return luaL_error(vm, "A cinematic condition must return nil or a boolean.");
    }
    return 1;
}
}

bool scripting_available() { return true; }

std::string validate_script(std::string_view source) {
    if (const auto error = source_error(source); !error.empty()) {
        return std::string(error);
    }
    Budget budget;
    const auto vm = fresh_vm(budget);
    if (!vm) {
        return std::string(script_fault_message(ScriptFault::Memory));
    }
    if (luaL_loadbufferx(vm.get(), source.data(), source.size(), "character", "t") == LUA_OK) {
        return {};
    }
    return lua_tostring(vm.get(), -1);
}

ScriptResult run_script(const ScriptDefinition& definition, const ScriptContext& context,
    const ScriptState& initial, std::uint32_t rng) {
    ScriptResult result{initial, rng};
    if (!source_error(definition.source).empty()) {
        result.state.fault = ScriptFault::InvalidSource;
        return result;
    }
    Budget budget;
    const auto vm = fresh_vm(budget);
    if (!vm) {
        result.state.fault = ScriptFault::Memory;
        return result;
    }
    auto status = luaL_loadbufferx(vm.get(), definition.source.data(), definition.source.size(), "character", "t");
    if (status != LUA_OK) {
        result.state.fault = status == LUA_ERRMEM ? ScriptFault::Memory : ScriptFault::InvalidSource;
        return result;
    }
    Invocation call{definition, context, result};
    *static_cast<Invocation**>(lua_getextraspace(vm.get())) = &call;
    lua_pushcfunction(vm.get(), execute);
    lua_insert(vm.get(), -2);
    lua_sethook(vm.get(), instruction_hook, LUA_MASKCOUNT, instruction_limit);
    status = lua_pcall(vm.get(), 1, 1, 0);
    if (status != LUA_OK) {
        ScriptResult failed{initial, rng};
        failed.state.fault = budget.instruction_fault ? ScriptFault::Instructions :
            (status == LUA_ERRMEM ? ScriptFault::Memory : ScriptFault::Runtime);
        return failed;
    }
    if (context.event == ScriptEvent::GameplayCondition) {
        result.condition = lua_isboolean(vm.get(), -1) && lua_toboolean(vm.get(), -1);
    } else if (context.event == ScriptEvent::CinematicCondition) {
        result.condition = lua_isnil(vm.get(), -1) || lua_toboolean(vm.get(), -1);
    } else if (context.event == ScriptEvent::Tick && !call.transitioned &&
        !script_name(result.state.state).empty() && result.state.age < std::numeric_limits<std::uint32_t>::max()) {
        ++result.state.age;
    }
    return result;
}

#else
bool scripting_available() { return false; }

std::string validate_script(std::string_view) {
    return std::string(script_fault_message(ScriptFault::Unavailable));
}

ScriptResult run_script(const ScriptDefinition&, const ScriptContext&, const ScriptState& initial, std::uint32_t rng) {
    ScriptResult result{initial, rng};
    result.state.fault = ScriptFault::Unavailable;
    return result;
}
#endif
}
