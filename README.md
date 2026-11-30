# FirstFrame Engine

**Every fight begins with a frame.**

FirstFrame is a purpose-built traditional 2D fighting game engine designed to give creators precise control over combat, animation, frame data and game rules.

> **Status: Early development.** The following features and architecture are planned, not yet implemented.

## Vision

A complete fighting game creation ecosystem built from scratch, supporting grounded footsies, fast-paced air combat and custom fighting game mechanics without relying on a general-purpose engine.

## Planned features

- Deterministic 60 Hz simulation, independent of rendering.
- Frame-accurate combat, hitboxes, hurtboxes, pushboxes and throwboxes.
- Configurable movement, attacks, blocking, parries, cancels and combos.
- Motion inputs, charge commands and input buffering.
- Data-driven characters, animations, stages and game rules.
- Visual character, animation, collision, stage and HUD editors.
- Lua scripting for custom mechanics.
- Local versus, training, arcade, AI and replays.
- Rollback multiplayer and standalone game exports.

## Technology stack

| Component | Proposed technology |
| --- | --- |
| Engine | C++20 |
| Rendering, audio, input and platform | SDL3 |
| Visual editor | Dear ImGui |
| Scripting | Lua 5.4 |
| Data serialization | JSON |
| Build system | CMake |
| Testing | Catch2 |
| Target platforms | Windows and Linux |

## Architecture

- **FirstFrame Engine** — deterministic simulation and reusable gameplay systems.
- **FirstFrame Studio** — visual development environment for creating complete fighting games.
- **FirstFrame Runtime** — standalone runtime for exported games.

Gameplay state will be serializable and independent of presentation to support deterministic replays, frame stepping and future rollback networking.

## Roadmap

- [ ] Phase 00 — Project foundation
- [ ] Phase 01 — Deterministic simulation core
- [ ] Phase 02 — First playable prototype
- [ ] Phase 03 — Combat foundation
- [ ] Phase 04 — Advanced combat and input commands
- [ ] Phase 05 — Data-driven characters
- [ ] Phase 06 — Editor foundation
- [ ] Phase 07 — Character creation suite
- [ ] Phase 08 — Game creation suite
- [ ] Phase 09 — Game modes, AI and replays
- [ ] Phase 10 — Rollback multiplayer
- [ ] Phase 11 — Distribution and documentation

## Development principles

- Frame accuracy and determinism first.
- Separate simulation, rendering and editor functionality.
- Prefer configurable systems over hardcoded mechanics.
- Validate changes with automated tests.
- Complete and review each development phase before advancing.

## Getting started

Build instructions and sample projects will be provided once the project foundation is implemented.

## License

Licensing has not yet been established.

---

**FirstFrame — Make every frame count.**
