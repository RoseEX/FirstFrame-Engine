# Lua gameplay API 1

Each character can have one optional Lua 5.4 script. In Studio, select the character and open **Scripts** to edit the source, enable it, grant capabilities, and validate it. Restart **Local Match** to use edits. Script source and capabilities are part of the project. Each fighter in a mirror match has independent state and resources.

## Events and context

Every invocation evaluates the source anew. Read `ff.event` to choose the handler. Keep persistent gameplay data in the engine through `ff.transition` and `ff.set`.

| Event | Timing | Result |
| --- | --- | --- |
| `tick` | After logical input sampling, before attack activation, in player order. Hitstop and super freeze suppress new tick callbacks. The tick that starts a super runs before the freeze takes effect. | Request one attack and one cue if permitted. |
| `cinematic_condition` | Before the character's queued cue fires. Applies to authored attack cues and script requests when the cinematic capability is enabled. | Return `false` to discard the cue. `true` or no return lets it fire. Reads are allowed. |
| `cinematic` | After an accepted cue emits its match event. | Update state and resources, use engine RNG, or queue one later cue. |

| Read-only field | Meaning |
| --- | --- |
| `ff.version` | API version, currently 1 |
| `ff.event` | Event name from the table above |
| `ff.tick` | Zero-based gameplay clock. It advances on ordinary simulation ticks. |
| `ff.actor`, `ff.target` | Stable match actor IDs, 1 or 2 |
| `ff.health`, `ff.opponent_health`, `ff.meter` | Health and the script owner's native meter |
| `ff.motion`, `ff.direction` | Native motion name and current facing-relative numpad direction |
| `ff.state`, `ff.state_age` | Custom state name and completed `tick` invocations since transition. The empty state has age zero. |
| `ff.cue` | Name of the current cinematic cue or an empty string on `tick` |

## Calls

| Call | Behavior |
| --- | --- |
| `ff.held(key)`, `ff.pressed(key)` | Read a logical input. Keys are `Left`, `Right`, `Down`, `Up`, `L`, `M`, `H`, and `S`. |
| `ff.get(name)` | Read a signed 32-bit resource. A missing resource is zero. |
| `ff.set(name, value)` | Set a resource. Zero removes it. Each fighter can have up to eight nonzero resources. |
| `ff.transition(name)` | Change the custom state and reset its age. Use `""` to clear it. Requesting the current name keeps its age. Custom states can drive subsequent gameplay decisions. Native hitstun and movement still apply. |
| `ff.random(max)` | Draw an integer from 1 through `max` from the engine's seeded RNG. `max` is at most 2,147,483,647. |
| `ff.attack(slot, damage, hitstun, knockback)` | Request a variant of an enabled LMHS attack. It uses the slot's animation, boxes, timings, meter, and advanced effects. Override base damage (0–10,000), hitstun (0–600 ticks), and knockback (0–64 pixels). |
| `ff.trigger(name, delay)` | Schedule a named cue on the gameplay clock. Use 0–1,800 ticks from `tick` or 1–1,800 from `cinematic`. The shared queue holds 16 cues. Additional requests are skipped when full. |

Names for custom states, resources, and script cues start with an ASCII letter or underscore and can include digits, underscores, and hyphens. The maximum length is 32 characters. Mutating calls and RNG are unavailable in `cinematic_condition`.

Grant **Allow attack requests** for `ff.attack` and **Allow cinematic conditions, cues and callbacks** for `ff.trigger` and both cue hooks. When an attack request is legal, it takes priority over buffered inputs and consumes the corresponding LMHS buffer. Grounding, stun, meter, and cancel windows still apply. A rejected request leaves native input selection available. The script's other successful state updates still apply.

## Example

Enable the H slot and grant the attack and cinematic capabilities for this example. Press S to focus. Press H while focused to request a stronger version of H and schedule a cue. The cue condition checks the state when the cue becomes due.

```lua
if ff.event == "tick" then
    if ff.pressed("S") then
        ff.transition("focused")
    elseif ff.pressed("H") and ff.state == "focused" then
        ff.attack("H", 140, 18, 8)
        ff.trigger("focus_strike", 6)
    end
elseif ff.event == "cinematic_condition" then
    return ff.cue ~= "focus_strike" or ff.state == "focused"
elseif ff.event == "cinematic" and ff.cue == "focus_strike" then
    ff.set("focus_cues", ff.get("focus_cues") + 1)
    ff.transition("")
end
```

Cue events carry their name, actor, target, and sequence ID. Visual playback belongs to the cinematic runtime phase.

## Execution and replay

The gameplay subset supports scalar locals, functions, control flow, strings, and signed 64-bit Lua integers. Use `//` for integer division. Floating-point literals, `/`, `^`, table constructors, global writes, bytecode, and standard libraries are unavailable. The VM exposes the read-only `ff` API. Game code has no access to the filesystem, network, system clock, or process environment. [Lua 5.4 Reference Manual](https://www.lua.org/manual/5.4/manual.html)

Each call has an 8,192-instruction budget and a 256 KiB Lua allocation limit. Source is limited to 16 KiB. Invalid source, a forbidden call, a runtime error, or a quota failure disables the script for the rest of the match. The failing invocation commits no state, RNG draw, attack request, or cue. Native combat continues and a cue that faults during its condition still emits. Restart the match to re-enable the edited script.

Snapshots save the bounded state, resources, faults, engine RNG, and outstanding attack and cue data. Temporary Lua locals and closures expire at the end of each invocation. Replays use identical source, capabilities, and engine build.
