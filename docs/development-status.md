# Development status

- **Milestone** — December 24, 2026 target for 0.1.0, subject to acceptance and owner approval.
- **Branch and version** — dev, 0.0.003.
- **Phase** — Phase 02, Playable Combat and Game Creation, complete. Owner approved High effort.
- **Implemented** — Data-driven LMHS combat, deterministic contact and round resolution, attack and stage editing, Studio local versus, standalone Runtime project loading, and the original Rooftop Relay demo.
- **Compatibility** — Schema 1 and 2 open directly and upgrade to schema 3 on save. Existing character data and retained extension fields survive migration. Legacy characters load with combat disabled until authored. See [project format](project-format.md).
- **Architectural decisions** — Simulation collects both contacts before applying damage and stun. Studio and Runtime share the same simulation, project model, and SDL match view.
- **Verification** — Windows UCRT64 GCC 15.2 and CMake 4.2.3 built both presets. CTest passed 31 desktop tests and 26 headless tests, including both launches, Runtime demo loading, all four attack slots for both demo characters, and combat snapshot replay. In Studio, created the demo through the editor, changed attack damage and a spawn, landed hits from both players, and saved. Runtime loaded and rendered the edited project. A native Linux environment was unavailable.
- **Known limitations** — Studio control remaps are session-only. Phase 02 supports local matches and manifest loading. Export packaging and networking remain future work.
- **Pending** — Christmas stabilization requires Medium effort and explicit owner approval.
- **Next steps after approval** — Run the complete milestone regression pass, address gameplay and editor defects, verify project saves and Runtime compatibility, and prepare the demonstration and reproducible Windows build for the 0.1.0 release review.
