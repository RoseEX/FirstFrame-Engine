#include "simulation/match.hpp"

#include <algorithm>
#include <limits>
#include <optional>

namespace firstframe {
namespace {
constexpr Fixed zero{};

bool grounded(const FighterState& fighter, const Stage& stage) {
    return fighter.y == Fixed::pixels(stage.ground) && fighter.vertical_speed == zero;
}

const AdvancedAttack* current_attack(const FighterState& fighter, const Character& character) {
    return fighter.attack_slot == no_attack ? nullptr : &character.attacks[fighter.attack_slot].advanced;
}

bool invulnerable(const FighterState& fighter, const Character& character) {
    const auto* move = current_attack(fighter, character);
    if (fighter.gameplay.ability != no_attack) {
        const auto& ability = character.gameplay.abilities[fighter.gameplay.ability];
        const int frame = std::max(0, static_cast<int>(fighter.gameplay.ability_frame) - 1);
        if (frame >= ability.invulnerable_start && frame - ability.invulnerable_start < ability.invulnerable_ticks)
            return true;
    }
    return fighter.motion == Motion::Knockdown || fighter.motion == Motion::WakeUp ||
        (move && move->invulnerable.contains(fighter.motion_tick));
}

bool guarding(const FighterState& defender, const Stage& stage, InputRules rules,
    GuardLevel level, bool push_right) {
    if (!grounded(defender, stage) || defender.motion == Motion::Attacking || defender.motion == Motion::Hitstun) {
        return false;
    }
    const auto input = defender.input.held();
    const auto horizontal = axis(input, Control::Left, Control::Right, rules.horizontal);
    const auto vertical = axis(input, Control::Down, Control::Up, rules.vertical);
    return horizontal == (push_right ? 1 : -1) &&
        (level == GuardLevel::Mid || (level == GuardLevel::Low && vertical < 0) ||
            (level == GuardLevel::High && vertical >= 0));
}

bool touches(WorldRect source, const std::vector<WorldRect>& hurtboxes) {
    return std::ranges::any_of(hurtboxes, [source](WorldRect target) { return overlaps(source, target); });
}

struct Contact {
    MoveIndex slot;
    bool push_right;
    std::size_t projectile = max_projectiles;
    bool blocked = false, armored = false, counter = false;
    std::optional<ScriptAttack> scripted_attack;
};

}

WorldRect Match::projectile_box(const ProjectileState& projectile) const {
    const auto& attack = characters_[projectile.owner].attacks[projectile.attack_slot];
    return place_box(attack.hitbox, projectile.x, projectile.y, projectile.face_right);
}

void Match::schedule_cue(std::size_t player, MoveIndex slot, CueTrigger trigger) {
    const auto& cue = characters_[player].attacks[slot].advanced.cue;
    if (cue.trigger == trigger) {
        queue_cue(player, slot, cue.delay);
    }
}

void Match::queue_cue(std::size_t player, MoveIndex slot, int delay, ScriptName name) {
    if (state_.next_cue_id == std::numeric_limits<std::uint64_t>::max()) {
        return;
    }
    const auto empty = std::ranges::find(state_.cues, std::uint64_t{0}, &ScheduledCue::id);
    if (empty != state_.cues.end()) {
        *empty = {state_.next_cue_id++, std::uint64_t(state_.round_ticks) + delay,
            static_cast<std::uint8_t>(player), slot, name};
    }
}

void Match::emit_cues(TickEvents& events) {
    while (true) {
        ScheduledCue* next = nullptr;
        for (auto& cue : state_.cues) {
            if (cue.id != 0 && cue.due <= state_.round_ticks && (!next ||
                cue.due < next->due || (cue.due == next->due && cue.id < next->id))) {
                next = &cue;
            }
        }
        if (!next) {
            return;
        }
        const auto scheduled = *next;
        *next = {};
        const auto owner = scheduled.owner;
        const auto& actor = state_.fighters[owner];
        const auto& script = characters_[owner].script;
        const auto can_script = [&] {
            return script.enabled && script.cinematics && actor.script.fault == ScriptFault::None;
        };
        const auto name = scheduled.attack_slot == no_attack ? script_name(scheduled.script_name) :
            std::string_view(characters_[owner].attacks[scheduled.attack_slot].advanced.cue.name);
        if (can_script() && !run_character_script(owner, ScriptEvent::CinematicCondition, events, name).condition) {
            continue;
        }
        events.items[events.count++] = {state_.tick, actor.id, EventKind::CinematicCue, actor.motion,
            0, std::string(name), 0, state_.fighters[1 - owner].id, scheduled.id};
        if (can_script()) {
            run_character_script(owner, ScriptEvent::Cinematic, events, name);
        }
    }
}

void Match::resolve_contacts(TickEvents& events) {
    auto& fighters = state_.fighters;
    auto& projectiles = state_.projectiles;
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        auto& actor = fighters[i];
        const auto* attack = active_attack(i);
        if (!attack || actor.attack_connected || attack->advanced.kind != AttackKind::Projectile) {
            continue;
        }
        actor.attack_connected = true;
        const auto empty = std::ranges::find(projectiles, std::uint64_t{0}, &ProjectileState::id);
        if (empty != projectiles.end() && state_.next_projectile_id != std::numeric_limits<std::uint64_t>::max()) {
            *empty = {state_.next_projectile_id++, actor.x, actor.y, static_cast<std::uint8_t>(i),
                actor.attack_slot, attack->advanced.projectile_lifetime, actor.face_right, actor.attack_generation,
                actor.scripted_attack};
            events.items[events.count++] = {state_.tick, actor.id, EventKind::ProjectileSpawned, actor.motion,
                0, {}, 0, 0, empty->id};
        }
    }

    std::array<WorldRect, max_projectiles> sweeps{};
    std::array<Fixed, max_projectiles> prior_x{};
    for (std::size_t k = 0; k < projectiles.size(); ++k) {
        auto& shot = projectiles[k];
        if (shot.id == 0) {
            continue;
        }
        const auto before = projectile_box(shot);
        prior_x[k] = shot.x;
        const auto speed = Fixed::pixels(characters_[shot.owner].attacks[shot.attack_slot].advanced.projectile_speed);
        shot.x = shot.x + (shot.face_right ? speed : zero - speed);
        --shot.remaining;
        const auto after = projectile_box(shot);
        sweeps[k] = {std::min(before.left, after.left), after.bottom, std::max(before.right, after.right), after.top};
    }

    std::array<std::optional<Contact>, 2> contacts{};
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        const auto& actor = fighters[i];
        const auto& defender = fighters[1 - i];
        if (invulnerable(defender, characters_[1 - i])) {
            continue;
        }
        const auto hurts = collision_boxes(1 - i, BoxKind::Hurt);
        const auto* attack = active_attack(i);
        if (attack && !actor.attack_connected &&
            (attack->advanced.kind != AttackKind::Throw || grounded(defender, stage_))) {
            const auto category = attack->advanced.kind == AttackKind::Throw ? BoxKind::Throw : BoxKind::Hit;
            for (const auto box : collision_boxes(i, category)) {
                if (touches(box, hurts)) {
                    contacts[i] = Contact{actor.attack_slot, defender.x == actor.x ? actor.face_right : defender.x > actor.x};
                    break;
                }
            }
        }
        if (!contacts[i]) {
            std::size_t oldest = max_projectiles;
            for (std::size_t k = 0; k < projectiles.size(); ++k) {
                const auto& shot = projectiles[k];
                if (shot.id && shot.owner == i && (oldest == max_projectiles || shot.id < projectiles[oldest].id) &&
                    touches(sweeps[k], hurts)) {
                    oldest = k;
                }
            }
            if (oldest != max_projectiles) {
                const auto& shot = projectiles[oldest];
                const auto before_x = prior_x[oldest];
                contacts[i] = Contact{shot.attack_slot,
                    before_x == defender.x ? shot.face_right : defender.x > before_x, oldest};
            }
        }
        if (auto& hit = contacts[i]) {
            hit->scripted_attack = hit->projectile == max_projectiles ? actor.scripted_attack :
                projectiles[hit->projectile].scripted_attack;
            const auto& move = characters_[i].attacks[hit->slot].advanced;
            const auto* armor = current_attack(defender, characters_[1 - i]);
            hit->blocked = move.kind != AttackKind::Throw && guarding(defender, stage_, rules_, move.guard, hit->push_right);
            hit->armored = !hit->blocked && move.kind != AttackKind::Throw && defender.armor > 0 &&
                armor && armor->armor.contains(defender.motion_tick);
            hit->counter = !hit->blocked && !hit->armored && armor && defender.motion_tick <
                static_cast<unsigned>(characters_[1 - i].attacks[defender.attack_slot].startup);
        }
    }

    const auto is_throw = [&](std::size_t player) {
        return contacts[player] && characters_[player].attacks[contacts[player]->slot].advanced.kind == AttackKind::Throw;
    };
    if (is_throw(0) && is_throw(1)) {
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            fighters[i].attack_connected = true;
            state_.hitstop = std::max(state_.hitstop, characters_[i].attacks[contacts[i]->slot].hitstop);
            contacts[i].reset();
        }
        events.items[events.count++] = {state_.tick, fighters[0].id, EventKind::ThrowClash,
            Motion::Attacking, 0, {}, 0, fighters[1].id};
    } else {
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            if (is_throw(i) && contacts[1 - i] && contacts[1 - i]->projectile == max_projectiles) {
                contacts[1 - i].reset();
            }
        }
    }

    for (std::size_t i = 0; i < fighters.size(); ++i) {
        if (const auto& hit = contacts[i]) {
            auto& attacker = fighters[i];
            const bool current = attacker.attack_slot == hit->slot && !attacker.attack_fresh &&
                (hit->projectile == max_projectiles ||
                    projectiles[hit->projectile].attack_generation == attacker.attack_generation);
            if (current && !hit->armored) {
                attacker.confirm = hit->blocked ? Confirm::Block : Confirm::Hit;
            }
            if (hit->projectile == max_projectiles) {
                attacker.attack_connected = true;
            } else {
                projectiles[hit->projectile] = {};
            }
        }
    }
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        const auto& hit = contacts[i];
        if (!hit) {
            continue;
        }
        auto& attacker = fighters[i];
        auto& defender = fighters[1 - i];
        const auto& attack = characters_[i].attacks[hit->slot];
        const auto& move = attack.advanced;
        const auto& character = characters_[i];
        const auto stats = hit->scripted_attack.value_or(ScriptAttack{attack.damage, attack.hitstun, attack.knockback});
        const int base_damage = stats.damage + (hit->counter ? move.counter_damage : 0);
        const int scale = std::clamp(100 - defender.combo_hits * character.combo_decay,
            std::clamp(character.combo_minimum, 1, 100), 100);
        const int scaled_damage = base_damage > 0 ? std::max(1, base_damage * scale / 100) : 0;
        const int damage = hit->blocked ? 0 : std::min(defender.health,
            hit->armored ? base_damage : scaled_damage);
        defender.health -= damage;
        attacker.meter = std::min(characters_[i].meter_max, attacker.meter + move.meter_gain);
        state_.hitstop = std::max(state_.hitstop, attack.hitstop);
        const bool absorbed = hit->armored && defender.health > 0;
        if (!hit->blocked && !absorbed) {
            defender.combo_hits = std::min(defender.combo_hits + 1, 65535);
            defender.combo_damage += damage;
            defender.combo_scale = hit->armored ? 100 : scale;
            for (std::size_t resource = 0; resource < character.gameplay.resources.size(); ++resource) {
                const auto& definition = character.gameplay.resources[resource];
                attacker.gameplay.resources[resource] = static_cast<std::uint16_t>(std::min(definition.maximum,
                    attacker.gameplay.resources[resource] + definition.on_hit));
            }
        }
        const auto kind = hit->blocked ? EventKind::Blocked : (absorbed ? EventKind::Armored
            : (move.kind == AttackKind::Throw ? EventKind::Throw
                : (hit->counter ? EventKind::CounterHit : EventKind::Hit)));

        if (absorbed) {
            --defender.armor;
        } else {
            defender.clear_attack();
            defender.gameplay.ability = no_attack;
            defender.gameplay.ability_frame = 0;
            defender.gameplay.velocity = defender.gameplay.distance = 0;
            defender.stun = hit->blocked ? attack.blockstun : stats.stun + (hit->counter ? move.counter_stun : 0);
            auto velocity = Fixed::pixels(stats.knockback);
            if (hit->blocked) {
                velocity = Fixed::raw(velocity.bits() / 2);
            } else if (move.launch > 0) {
                defender.vertical_speed = Fixed::pixels(move.launch);
            }
            defender.knockback = hit->push_right ? velocity : zero - velocity;
            defender.down = hit->blocked ? 0 : move.knockdown;
            defender.wake = defender.down > 0 ? characters_[1 - i].wake_up : 0;
            if (defender.down > 0) {
                defender.stun = 0;
            }
            defender.motion = defender.health == 0 ? Motion::Knockout
                : (hit->blocked ? Motion::Blocking : (defender.down > 0 ? Motion::Knockdown : Motion::Hitstun));
            defender.motion_tick = 0;
        }
        if (!hit->blocked && !absorbed) {
            schedule_cue(i, hit->slot, CueTrigger::Hit);
        }
        events.items[events.count++] = {state_.tick, attacker.id, kind, defender.motion,
            0, {}, damage, defender.id};
    }
    for (auto& shot : projectiles) {
        if (shot.id && (shot.remaining == 0 || shot.x < Fixed::pixels(stage_.left - 256) ||
            shot.x > Fixed::pixels(stage_.right + 256))) {
            shot = {};
        }
    }
}
}
