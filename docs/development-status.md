# Development status

- **Milestone** — December 24, 2026 target for 0.1.0, subject to acceptance and owner approval.
- **Branch and version** — dev, 0.0.002.
- **Phase** — Phase 01, Deterministic Simulation and Character Tools, complete. Owner approved High effort.
- **Implemented** — 60 Hz simulation, fixed-point movement, LMHS logical inputs with a buffer and history, snapshots and checksums, seeded RNG, animation markers, and per-frame collision. Studio authors characters, PNG sprites, animation, and boxes and runs a two-player movement preview.
- **Compatibility** — Schema 1 opens directly and upgrades to schema 2 on save. Stable IDs and retained extension data survive edits. See [project format](project-format.md).
- **Architectural decisions** — Simulation owns event timing and collision. The project library shares typed character data with it. SDL translates local input and draws PNG sprites outside the simulation.
- **Verification** — Windows UCRT64 GCC 15.2 and CMake 4.2.3 built the desktop and headless presets. CTest passed 21 desktop tests and 17 headless tests, including snapshot and replay checks and virtual SDL gamepad input. In Studio, opened a schema 1 project, authored two sprite frames and a hurtbox, walked and jumped in the movement preview, then saved and reopened the data as schema 2. A native Linux environment was unavailable.
- **Known limitations** — Studio control remaps are session-only. Hit and hurt boxes can be authored and previewed. Combat resolution and standalone Runtime project loading are pending Phase 02.
- **Pending** — Phase 02 requires High effort and explicit owner approval.
- **Next steps after approval** — Add moves and attack frame data tied to LMHS, deterministic contact and round resolution, Studio attack and stage authoring, integrated local playtesting, Runtime project loading, and the demonstration project.
