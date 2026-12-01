# Architecture

FirstFrame Core provides build version information. The project library owns schema validation and persistence and builds independently of the desktop. The SDL desktop library owns window and renderer lifetime. Studio adds Dear ImGui and authors projects through the project library. Runtime is a separate application with its own desktop entry point.

The platform-independent C++20 simulation advances from one logical input frame per player. Ordered fixed-point updates, seeded RNG, and canonical snapshots support deterministic replay. Studio and Runtime load the same typed project definitions and use the same local match view. The future Server will run the same simulation headlessly and own match outcomes. See [determinism](determinism.md).

Author gameplay through data and build the relevant Studio tools in the same phase. Optional Lua gameplay extensions run through a bounded engine API. Cinematic cues already use the simulation clock. The future cinematic player will use presentation tracks for media and simulation ticks for gameplay events.
