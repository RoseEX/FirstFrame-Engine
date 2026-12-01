# FirstFrame foundation release draft notes

Tentative version `0.0.010`. Review the final candidate before publishing.

FirstFrame's first milestone lets you build and play a local 2D fighting game on Windows. Create a project in Studio, define fighters and a stage, and run a two-player match in Studio or in the standalone Runtime.

## What’s included

- **FirstFrame Studio** for project creation, PNG and sprite sheet import, character and animation editing, collision boxes, attack frame data, and stage setup. Sprite scale and default horizontal flip are saved per character.
- **Local versus combat** with four configurable Light, Medium, Heavy, and Special attack slots, blocking, hitstun, blockstun, hitstop, knockback, health, and round outcomes.
- **Standalone Runtime** for opening a playable project outside Studio. Use a project path or drop the manifest on the Runtime window.
- **Rooftop Relay** as an editable learning project. Two original fighters, Relay and Kiln, spar on Signal Rooftop with four moves each.

## Getting started

Follow the [Windows build instructions](building.md) and open the [Rooftop Relay project](../examples/rooftop-relay/) in Studio. In **Local Match**, choose the fighters and stage, then select **Start local match**. To create your own game, use **Workspace → Project file**. The [Studio guide](studio-guide.md) walks through character, attack, and stage setup.

## Project compatibility

Studio opens schema 1 and 2 projects and upgrades them to schema 3 when saved. Keep a copy in the earlier schema if you still use an older Studio build. Move the manifest and its assets directory together.

## Current scope

The milestone is verified on Windows x64. Play is local for two players, and Studio control remaps last for the current session. If building with MSYS2 UCRT64, run from that toolchain environment or place its matching compiler runtime DLLs beside the executables.
