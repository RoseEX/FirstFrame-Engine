# Architecture

FirstFrame Core provides build version information. The project library owns schema validation and persistence and builds independently of the desktop. The SDL desktop library owns window and renderer lifetime. Studio adds Dear ImGui and authors projects through the project library. Runtime is a separate application with its own desktop entry point.

The platform-independent C++20 simulation advances from one logical input frame per player. Ordered fixed-point updates, seeded RNG, and canonical snapshots support deterministic replay. Studio schedules preview ticks and renders snapshots and frame-entry events through SDL. Character authoring uses the same typed definitions as simulation. Phase 02 will connect standalone game loading to Runtime, and the future Server will run the same simulation headlessly and own match outcomes. See [determinism](determinism.md).

Author gameplay through data and build the relevant Studio tools in the same phase. Future Lua gameplay extensions will run through controlled engine APIs. Optional cinematics will use presentation tracks for media and simulation ticks for gameplay events. Neither future feature has a dependency in the foundation build.
