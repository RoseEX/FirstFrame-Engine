<div align="center">

<img src="assets/branding/banner.png" alt="FirstFrame" width="100%">

### A purpose-built 2D fighting game engine.

*Every fight begins with a frame.*

![Status](https://img.shields.io/badge/STATUS-EARLY_DEVELOPMENT-ED4545?style=for-the-badge)
![C++](https://img.shields.io/badge/C++-20-292D36?style=for-the-badge&logo=cplusplus)
![SDL](https://img.shields.io/badge/SDL-3-292D36?style=for-the-badge)
![Lua](https://img.shields.io/badge/Lua-5.4-292D36?style=for-the-badge&logo=lua)

[Vision](#vision) · [Features](#planned-features) · [Architecture](#architecture) · [Multiplayer](#multiplayer-and-self-hosting) · [Roadmap](#roadmap)

</div>

---

## Vision

**Your fighters. Your rules.**

FirstFrame Engine is a specialized traditional 2D fighting game engine designed from scratch around frame accuracy, deterministic combat and creative freedom. From grounded footsies to fast-paced air combat, FirstFrame aims to provide the tools to build complete fighting games without relying on a general-purpose engine.

The goal is simple: make traditional fighting game development accessible to everyone, from first-time creators to experienced developers. Standard gameplay mechanics should require no programming, with optional Lua scripting for advanced customization.

> [!NOTE]
> FirstFrame is in early development. The `dev` branch has a dockable Studio with character, animation, collision, attack, command, Lua, and stage tools, plus local two-player playtesting and a standalone Runtime. Online multiplayer is planned.

## Planned features

| | |
| :--- | :--- |
| **⚔️ Combat systems** <br> Attacks, throws, blocking, parries, cancels, combos and custom resources. | **⏱️ Frame accuracy** <br> Deterministic 60 Hz simulation, hitstop, frame data and collision boxes. |
| **🎮 Input system** <br> Motion commands, charge inputs and configurable buffering. | **🎨 Visual development** <br> Character, animation, collision, stage and HUD editors. |
| **🌐 Rollback multiplayer** <br> Rollback networking, matchmaking, private lobbies and optional dedicated servers. | **🧩 Extensibility** <br> Lua scripting, JSON-driven characters and configurable game rules. |
| **🏆 Game modes** <br> Local versus, training, arcade, AI and replays. | **📦 Distribution** <br> Standalone game exports for Windows and Linux. |

## Architecture

| Component | Responsibility |
| :--- | :--- |
| **FirstFrame Engine** | Deterministic gameplay simulation, reusable combat systems and standalone game runtime. |
| **FirstFrame Studio** | Visual development environment for creating complete fighting games. |
| **FirstFrame Server** | Optional headless dedicated server for matchmaking and hosting matches. |

```mermaid
flowchart TD
    A[FirstFrame Studio] --> C[FirstFrame Engine]
    B[Exported Game] --> C
    S[FirstFrame Server] --> D
    C --> D[Deterministic Simulation]
    C --> E[Presentation and Platform]
    D --> F[Combat / Input / Collision]
    D --> G[Snapshots / Replays / Rollback]
    E --> H[Rendering / Audio / Assets]
```

Gameplay state will be serializable and independent of presentation. All components will live in the same repository; exported games and dedicated servers will not require the editor.

## Multiplayer and self-hosting

FirstFrame aims to make online play easy to implement and easy to host. Developers will be able to export an optional dedicated server alongside their game and run it on Windows or Linux, including Ubuntu servers and VPS instances.

- Automatic matchmaking and public or private lobbies.
- Direct IP connections and basic player identification.
- Dedicated match hosting with rollback networking and shared deterministic simulation.
- Headless operation, simple configuration and console administration.
- No mandatory accounts, external services, subscriptions or database installation for basic multiplayer.

The intended workflow is to export the server, copy it to a host and launch it. Players connect through the game's multiplayer menu. Offline and local play will not require a server.

## Accessibility

- Visual sprite importing, animation timelines, hitbox editing and frame data tools.
- Configurable combat and game rules without writing code for standard mechanics.
- Optional Lua scripting for advanced customization.
- Simple game testing and standalone client/server exports.
- Keyboard, controller and arcade stick support.
- Lightweight operation on older hardware where practical.

## Technology stack

| Technology | Purpose |
| :--- | :--- |
| C++20 | Core engine |
| SDL3 | Rendering, input, audio and platform |
| Dear ImGui | Visual editor |
| Lua 5.4 | Gameplay scripting |
| JSON | Data serialization |
| CMake | Build system |
| Catch2 | Automated testing |

**Target platforms:** Windows and Linux.

## Roadmap

| Phase | Milestone | Status |
| :---: | :--- | :--- |
| 00 | Engine and Studio foundation | Implemented on `dev` |
| 01 | Deterministic simulation and character tools | Implemented on `dev` |
| 02 | Playable combat and game creation | Implemented on `dev` |
| 0.0.010 | Foundation release | Tentative target |
| 03 | [Expanded combat](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/combat.md) | Implemented on `dev` |
| 04 | [Input commands, combos and cancels](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/combat.md#commands-and-cancels) | Implemented on `dev` |
| 05 | [Optional Lua gameplay scripting](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/scripting.md) | Implemented on `dev` |
| 06 | [Studio refresh](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md) | Implemented on `dev` |
| 07 | Advanced character tools | Planned |
| 08A–08C | Game creation suite, cinematic runtime and Cutscene Editor | Planned |
| 09 | Game modes, AI and replays | Planned |
| 10A–10I | Dedicated servers, rollback, online services and administration | Planned |
| 11 | Distribution and export tools | Planned |

Version `0.1.0` is reserved for a larger release. Its scope and target date are open.

## Development principles

- Frame accuracy, determinism and accessibility first.
- Keep the engine focused: simple tools, minimal infrastructure and no unnecessary services.
- Separate simulation, rendering and editor functionality.
- Prefer configurable systems over hardcoded mechanics.
- Validate changes with automated tests.
- Complete and review each phase before advancing.

## Getting started

Check out the [development branch](https://github.com/RoseEX/FirstFrame-Engine/tree/dev) to build the current version. See the [build instructions](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/building.md) and [Studio guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md) to create a game, or open the [Rooftop Relay example](https://github.com/RoseEX/FirstFrame-Engine/tree/dev/examples/rooftop-relay/) to try a local match.

Rooftop Relay was made with ChatGPT to test FirstFrame's capabilities.

## Support FirstFrame

[Support FirstFrame on Ko-fi](https://ko-fi.com/roseex)

## License

Licensing has not yet been established.

---

<div align="center">

<img src="assets/branding/logo.png" alt="FirstFrame logo" width="100">

*Make every frame count.*

</div>
