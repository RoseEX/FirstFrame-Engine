<div align="center">

<img src="assets/branding/banner.png" alt="FirstFrame" width="100%">

### A purpose-built 2D fighting game engine.

*Every fight begins with a frame.*

![Status](https://img.shields.io/badge/STATUS-EARLY_DEVELOPMENT-ED4545?style=for-the-badge)
![C++](https://img.shields.io/badge/C++-20-292D36?style=for-the-badge&logo=cplusplus)
![SDL](https://img.shields.io/badge/SDL-3-292D36?style=for-the-badge)
![Lua](https://img.shields.io/badge/Lua-5.4-292D36?style=for-the-badge&logo=lua)

[Vision](#vision) · [Features](#available-on-dev) · [Getting started](#getting-started) · [Architecture](#architecture) · [Roadmap](#roadmap)

</div>

---

## Vision

**Your fighters. Your rules.**

FirstFrame Engine is a specialized traditional 2D fighting game engine designed from scratch around frame accuracy, deterministic combat and creative freedom. From grounded footsies to fast-paced air combat, FirstFrame aims to provide the tools to build complete fighting games without relying on a general-purpose engine.

The goal is simple: make traditional fighting game development accessible to everyone, from first-time creators to experienced developers. Standard gameplay mechanics should require no programming, with optional Lua scripting for advanced customization.

> [!NOTE]
> The development branch contains the FirstFrame source and build instructions. The current development version is **0.0.017**. [Changelog](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/CHANGELOG.md)

## Available on dev

- **Studio authoring.** Slice PNG sprite sheets into animation frames, edit collision boxes on the canvas, and organize images in nested asset folders. Set shared health, movement, and stage defaults with per-entry overrides. [Sprite sheet guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#import-a-sprite-sheet) · [Project standards](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#set-project-wide-standards)
- **Custom combat.** Author attacks, movement abilities, states, movesets, resources, and cancels. Review startup, active, and recovery in a single row of numbered simulation-frame boxes. [Combat customization guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#customize-a-games-combat-layout)
- **Configurable controls.** Use a three-, four-, or six-button template or define your own actions. Build commands from motions, charges, chords, and ordered inputs. Set project defaults for keyboard and controller and let players remap their bindings during play. [Command guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#author-commands-and-combos)
- **Local versus and tag teams.** Play 1v1 or enable two- or three-fighter teams with shared meter, individual health, manual tags, and knockout replacement. [Tag Team setup](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#create-a-tag-team-game)
- **Game settings and exports.** Configure internal resolution, startup window, scaling, filtering, fullscreen, and a fixed simulation rate that defaults to 60 Hz. Set up stages, menus, HUD, and audio, then export a playable folder with the standalone Runtime and referenced assets. [Configuration and export guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#configure-and-export-a-game)
- **Optional Lua 5.4.** Script custom gameplay conditions and effects through the deterministic gameplay API. [Lua gameplay guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/scripting.md)

## Getting started

1. Switch to the development branch and build FirstFrame. [Development branch](https://github.com/RoseEX/FirstFrame-Engine/tree/dev) · [Build instructions](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/building.md)
2. Launch **FirstFrame Studio** and create a project, or open **Rooftop Relay** to try a local match. Rooftop Relay was made with ChatGPT to test FirstFrame's capabilities. [Studio guide](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md) · [Rooftop Relay example](https://github.com/RoseEX/FirstFrame-Engine/tree/dev/examples/rooftop-relay/)
3. Use **Local Match** to playtest, then use **Project → Export** to package the saved game. [Local playtest](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#build-and-play-a-match) · [Export](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#configure-and-export-a-game)

## Architecture

| Component | Responsibility |
| :--- | :--- |
| **FirstFrame Engine** | Deterministic gameplay simulation, reusable combat systems and standalone game runtime. |
| **FirstFrame Studio** | Visual development environment for creating complete fighting games. |
| **FirstFrame Server** | Planned optional headless server for matchmaking and hosting matches. |

```mermaid
flowchart TD
    A[FirstFrame Studio] --> C[FirstFrame Engine]
    B[Exported Game] --> C
    S[FirstFrame Server - planned] -.-> D
    C --> D[Deterministic Simulation]
    C --> E[Presentation and Platform]
    D --> F[Combat / Input / Collision]
    D --> G[State Snapshots]
    E --> H[Rendering / Audio / Assets]
```

Studio playtests and the standalone Runtime share the same simulation. Gameplay snapshots store simulation state independently of rendering and audio.

## Multiplayer and self-hosting

Online multiplayer is planned. The server roadmap includes optional dedicated hosting on Windows and Linux, including Ubuntu servers and VPS instances.

- Automatic matchmaking and public or private lobbies.
- Direct IP connections and basic player identification.
- Dedicated match hosting with rollback networking and shared deterministic simulation.
- Headless operation, simple configuration and console administration.
- No mandatory accounts, external services, subscriptions or database installation for basic multiplayer.

The intended workflow is to export a server alongside the game, copy it to a host, and launch it. Players would connect through the game's multiplayer menu.

## Accessibility

- Studio themes include light, dark, and high contrast. Adjust the font size and interface scale, choose a docking preset, or enable reduced motion.
- Project validation opens the relevant editor from each finding. Undo and redo cover project edits, and draft recovery helps recover unsaved changes.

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
| 03 | [Expanded combat](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/combat.md) | Implemented on `dev` |
| 04 | [Input commands, combos and cancels](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/combat.md#commands-and-cancels) | Implemented on `dev` |
| 05 | [Optional Lua gameplay scripting](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/scripting.md) | Implemented on `dev` |
| 06 | [Studio refresh](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md) | Implemented on `dev` |
| 06B | [Studio UX, accessibility and developer experience](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#review-authoring-changes) | In review |
| 07 | [Advanced Character & Gameplay Customization](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#customize-a-games-combat-layout) | Implemented on `dev` |
| 08A | [Project Settings, stage presentation and playable export](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#configure-and-export-a-game) | Implemented on `dev` |
| 08B–08C | Cinematic runtime and Cutscene Editor | Planned |
| 09 | [Local Tag Team mode](https://github.com/RoseEX/FirstFrame-Engine/blob/dev/docs/studio-guide.md#create-a-tag-team-game) | Implemented on `dev` |
| 09 | Additional game modes, AI and replay tools | Planned |
| 10A–10I | Dedicated servers, rollback, online services and administration | Planned |
| 11 | Distribution and export tools | Planned |

The foundation release is pending. Version `0.1.0` is reserved for a larger release.

## Development principles

- Frame accuracy, determinism and accessibility first.
- Keep the engine focused: simple tools, minimal infrastructure and no unnecessary services.
- Separate simulation, rendering and editor functionality.
- Prefer configurable systems over hardcoded mechanics.
- Validate changes with automated tests.
- Complete and review each phase before advancing.

## Support FirstFrame

[Support FirstFrame on Ko-fi](https://ko-fi.com/roseex)

## License

Licensing has not yet been established.

---

<div align="center">

<img src="assets/branding/logo.png" alt="FirstFrame logo" width="100">

*Make every frame count.*

</div>
