#pragma once
#include "simulation/character.hpp"
#include "core/tick_clock.hpp"
#include "simulation/input.hpp"
#include "simulation/stage.hpp"
#include "simulation/tag_team.hpp"

#include <array>
#include <optional>
#include <span>

namespace firstframe {

using PlayerInputs = std::array<InputFrame, 2>;
enum class RoundResult : std::uint8_t { Fighting, Player1, Player2, Draw };
inline constexpr std::size_t max_projectiles = 8;
inline constexpr std::size_t max_cinematic_cues = 16;

struct FighterState {
    std::uint32_t id = 0;
    Fixed x, y, vertical_speed;
    Motion motion = Motion::Idle;
    bool face_right = true;
    std::uint64_t motion_tick = 0;
    InputState input;
    CommandInput commands;
    int health = 1000, stun = 0;
    MoveIndex attack_slot = no_attack;
    bool attack_connected = false;
    Fixed knockback;
    int meter = 0, armor = 0, down = 0, wake = 0;
    bool attack_fresh = false;
    std::uint64_t attack_generation = 0;
    Confirm confirm = Confirm::None;
    int combo_hits = 0, combo_damage = 0, combo_scale = 100;
    ScriptState script;
    std::optional<ScriptAttack> scripted_attack;
    GameplayState gameplay;
    void clear_attack() {
        attack_slot = no_attack;
        attack_connected = attack_fresh = false;
        armor = 0;
        confirm = Confirm::None;
        scripted_attack.reset();
    }
    bool operator==(const FighterState&) const = default;
};

struct ProjectileState {
    std::uint64_t id = 0;
    Fixed x, y;
    std::uint8_t owner = 0;
    MoveIndex attack_slot = 0;
    int remaining = 0;
    bool face_right = false;
    std::uint64_t attack_generation = 0;
    std::optional<ScriptAttack> scripted_attack;
    bool operator==(const ProjectileState&) const = default;
};

struct ScheduledCue {
    std::uint64_t id = 0;
    std::uint64_t due = 0;
    std::uint8_t owner = 0;
    MoveIndex attack_slot = 0;
    ScriptName script_name{};
    bool operator==(const ScheduledCue&) const = default;
};

struct ReserveFighter {
    int health = 0;
    ScriptState script;
    GameplayState gameplay;
    bool operator==(const ReserveFighter&) const = default;
};

struct TeamState {
    std::array<ReserveFighter, max_team_members> bench;
    std::uint64_t arrival_tick = 0;
    std::uint16_t cooldown = 0;
    std::uint8_t active = 0;
    bool tag_held = false;
    bool operator==(const TeamState&) const = default;
};

using ReserveLineups = std::array<std::vector<Character>, 2>;

struct MatchState {
    std::uint64_t tick = 0;
    std::uint32_t rng = 1;
    std::array<FighterState, 2> fighters;
    std::uint32_t round_ticks = 0;
    int hitstop = 0;
    RoundResult result = RoundResult::Fighting;
    int super_freeze = 0;
    std::uint64_t next_projectile_id = 1, next_cue_id = 1;
    std::array<ProjectileState, max_projectiles> projectiles{};
    std::array<ScheduledCue, max_cinematic_cues> cues{};
    std::array<TeamState, 2> teams{};
    bool operator==(const MatchState&) const = default;
};

enum class EventKind {
    MotionChanged, AnimationMarker, Hit, Blocked, RoundEnded,
    Throw, ThrowClash, CounterHit, Armored, ProjectileSpawned, SuperStarted, CinematicCue,
    CommandMatched, AttackCanceled, ScriptFault, Tagged
};
struct MatchEvent {
    std::uint64_t tick;
    std::uint32_t actor;
    EventKind kind;
    Motion motion;
    std::size_t frame;
    std::string marker;
    int value = 0;
    std::uint32_t target = 0;
    std::uint64_t sequence = 0;
    bool operator==(const MatchEvent&) const = default;
};

struct TickEvents {
    std::array<MatchEvent, max_cinematic_cues + 22> items{};
    std::size_t count = 0;
    std::span<const MatchEvent> entries() const { return {items.data(), count}; }
};

struct CommandFeedback {
    std::size_t command;
    std::string_view status;
};

class Match {
public:
    static constexpr int stage_left = -480;
    static constexpr int stage_right = 480;

    explicit Match(std::array<Character, 2> characters, InputRules rules = {}, std::uint32_t seed = 1,
        Stage stage = {}, InputLayout layout = {}, unsigned tick_rate = simulation_hz,
        TagRules tag = {}, ReserveLineups reserves = {});
    const MatchState& state() const { return state_; }
    const Character& character(std::size_t player) const { return team_character(player, state_.teams.at(player).active); }
    const Character& team_character(std::size_t player, std::size_t member) const;
    std::size_t team_size() const { return tag_.enabled ? static_cast<std::size_t>(tag_.size) : 1; }
    const TagRules& tag_rules() const { return tag_; }
    int member_health(std::size_t player, std::size_t member) const;
    int meter_max(std::size_t player) const { return meter_max_.at(player); }
    bool tag_ready(std::size_t player) const;
    const Stage& stage() const { return stage_; }
    const InputLayout& layout() const { return layout_; }
    unsigned tick_rate() const { return tick_rate_; }
    std::span<const CommandFeedback> command_feedback(std::size_t player) const { return feedback_.at(player); }
    const AnimationFrame* frame(std::size_t player) const;
    const Attack* active_attack(std::size_t player) const;
    std::vector<WorldRect> collision_boxes(std::size_t player, BoxKind kind) const;
    WorldRect projectile_box(const ProjectileState& projectile) const;

    TickEvents step(const PlayerInputs& inputs);
    std::uint32_t next_random();

    std::vector<std::uint8_t> snapshot() const;
    bool restore(std::span<const std::uint8_t> bytes);
    std::uint64_t checksum() const;

private:
    void schedule_cue(std::size_t player, MoveIndex slot, CueTrigger trigger);
    void queue_cue(std::size_t player, MoveIndex slot, int delay, ScriptName name = {});
    void emit_cues(TickEvents& events);
    void resolve_contacts(TickEvents& events);
    bool tag_in(std::size_t player, bool knockout, TickEvents& events);
    RoundResult tag_round_result() const;
    ScriptResult run_character_script(std::size_t player, ScriptEvent event, TickEvents& events, std::string_view cue = {});
    std::array<Character, 2> characters_;
    ReserveLineups reserves_;
    TagRules tag_;
    std::optional<Control> tag_control_;
    std::array<int, 2> meter_max_{};
    InputRules rules_;
    Stage stage_;
    InputLayout layout_;
    std::array<std::vector<CommandFeedback>, 2> feedback_;
    bool extended_ = false;
    unsigned tick_rate_;
    MatchState state_;
};
}
