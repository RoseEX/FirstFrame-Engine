# Development status

- **Milestone** — December 24, 2026 target for 0.1.0, subject to acceptance and owner approval.
- **Branch and version** — dev, 0.0.001.
- **Phase** — Phase 00, Engine and Studio Foundation, complete. Owner approved Medium effort.
- **Implemented** — Modular build targets and pinned dependencies, Studio and Runtime desktop shells, schema 1 project workflow, version metadata, and tests.
- **Compatibility** — First project format. No earlier schemas require migration. See [project format](project-format.md).
- **Architectural decisions** — The project model and engine core build without desktop dependencies. Desktop apps share SDL support. Future simulation will be a separate headless C++ target.
- **Verification** — Windows UCRT64 GCC 15.2, CMake 4.2.3, and Ninja built both presets. CTest passed 7 desktop tests and 5 headless tests, including both desktop launches. In Studio, created a project, edited its name, saved with Ctrl+S, closed it, and reopened it from Recent Projects. The saved name and ID matched. A native Linux environment was unavailable.
- **Known limitations** — Studio uses Dear ImGui with keyboard navigation. Runtime currently opens a versioned window. Phase 01 supplies simulation and character tools and Phase 02 adds playable combat and standalone game loading.
- **Pending** — Phase 01 requires High effort and explicit owner approval.
- **Next steps after approval** — Establish fixed-point and tick primitives, snapshot and checksum tests, logical inputs and movement, then share those fundamentals with Studio character, animation, and collision authoring.
