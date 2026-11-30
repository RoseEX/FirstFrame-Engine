# Architecture

FirstFrame Core provides build version information. The project library owns schema validation and persistence and builds independently of the desktop. The SDL desktop library owns window and renderer lifetime. Studio adds Dear ImGui and authors projects through the project library. Runtime is a separate application with its own desktop entry point.

The next phase adds a platform-independent C++20 simulation target. One tick consumes one logical input frame per player. Internally ordered integer and fixed-point updates, seeded RNG, and canonical snapshots are the basis for deterministic replay. SDL clients will schedule ticks and present the resulting state. Studio, Runtime, and the future headless Server will share the simulation. The Server will own match outcomes.

Author gameplay through data and build the relevant Studio tools in the same phase. Future Lua gameplay extensions will run through controlled engine APIs. Optional cinematics will use presentation tracks for media and simulation ticks for gameplay events. Neither future feature has a dependency in the foundation build.
