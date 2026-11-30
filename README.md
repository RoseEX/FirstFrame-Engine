<div align="center">

<img src="assets/branding/banner.png" alt="FirstFrame" width="100%">

### A purpose-built 2D fighting game engine.

*Every fight begins with a frame.*

![Status](https://img.shields.io/badge/STATUS-EARLY_DEVELOPMENT-ED4545?style=for-the-badge)
![C++](https://img.shields.io/badge/C++-20-292D36?style=for-the-badge&logo=cplusplus)
![SDL](https://img.shields.io/badge/SDL-3-292D36?style=for-the-badge)
![Lua](https://img.shields.io/badge/Lua-5.4-292D36?style=for-the-badge&logo=lua)

[Vision](#vision) · [Features](#planned-features) · [Architecture](#architecture) · [Roadmap](#roadmap)

</div>

---

## Vision

**Your fighters. Your rules.**

FirstFrame Engine is a specialized traditional 2D fighting game engine designed from scratch around frame accuracy, deterministic combat and creative freedom. From grounded footsies to fast-paced air combat, FirstFrame aims to provide the tools to build complete fighting games without relying on a general-purpose engine.

> [!NOTE]
> FirstFrame is in early development. All features and technology choices below describe the proposed direction, not currently available functionality.

## Planned features

| | |
| :--- | :--- |
| **⚔️ Combat systems** <br> Attacks, throws, blocking, parries, cancels, combos and custom resources. | **⏱️ Frame accuracy** <br> Deterministic 60 Hz simulation, hitstop, frame data and collision boxes. |
| **🎮 Input system** <br> Motion commands, charge inputs and configurable buffering. | **🎨 Visual development** <br> Character, animation, collision, stage and HUD editors. |
| **🌐 Rollback multiplayer** <br> State snapshots, synchronization and low-latency online play. | **🧩 Extensibility** <br> Lua scripting, JSON-driven characters and configurable game rules. |
| **🏆 Game modes** <br> Local versus, training, arcade, AI and replays. | **📦 Distribution** <br> Standalone game exports for Windows and Linux. |

## Architecture

| Product | Responsibility |
| :--- | :--- |
| **FirstFrame Engine** | Deterministic gameplay simulation and reusable combat systems. |
| **FirstFrame Studio** | Visual development environment for creating complete fighting games. |
| **FirstFrame Runtime** | Lightweight standalone executable for exported games. |

```mermaid
flowchart TD
    A[FirstFrame Studio] --> C[FirstFrame Engine]
    B[FirstFrame Runtime] --> C
    C --> D[Deterministic Simulation]
    C --> E[Presentation and Platform]
    D --> F[Combat / Input / Collision]
    D --> G[Snapshots / Replays / Rollback]
    E --> H[Rendering / Audio / Assets]
```

Gameplay state will be serializable and independent of presentation.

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

![Progress](https://img.shields.io/badge/PHASES_COMPLETED-0%2F12-ED4545?style=flat-square)

| Phase | Milestone | Status |
| :---: | :--- | :---: |
| 00 | Project foundation | ⬜ Planned |
| 01 | Deterministic simulation core | ⬜ Planned |
| 02 | First playable prototype | ⬜ Planned |
| 03 | Combat foundation | ⬜ Planned |
| 04 | Advanced combat and input commands | ⬜ Planned |
| 05 | Data-driven characters | ⬜ Planned |
| 06 | Editor foundation | ⬜ Planned |
| 07 | Character creation suite | ⬜ Planned |
| 08 | Game creation suite | ⬜ Planned |
| 09 | Game modes, AI and replays | ⬜ Planned |
| 10 | Rollback multiplayer | ⬜ Planned |
| 11 | Distribution and documentation | ⬜ Planned |

## Development principles

- Frame accuracy and determinism first.
- Separate simulation, rendering and editor functionality.
- Prefer configurable systems over hardcoded mechanics.
- Validate changes with automated tests.
- Complete and review each phase before advancing.

## Getting started

Build instructions and sample projects will be provided once the project foundation is implemented.

## License

Licensing has not yet been established.

---

<div align="center">

<img src="assets/branding/logo.png" alt="FirstFrame logo" width="100">

*Make every frame count.*

</div>
