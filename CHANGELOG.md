# Changelog

## 0.0.005

- Add saved per-character sprite scale and default horizontal flip in Studio and Runtime.

## 0.0.004

- Reject duplicate manifest fields before opening or saving a project.
- Keep keyboard input in its active Studio context and improve the local match readouts.
- Distinguish the default solo mirror match from an invalid explicit Runtime selection.
- Add the Windows Release preset and regressions for round completion, project data, and Runtime selection.

## 0.0.003

- Added data-driven LMHS combat, blocking, frame windows, health, hitstop, knockback, and round outcomes.
- Added attack and stage authoring and an integrated local match with collision and frame diagnostics.
- Added standalone Runtime project loading and the original Rooftop Relay demonstration.
- Added schema 3 migration for earlier projects and automated combat, compatibility, and Runtime tests.

## 0.0.002

- Added fixed-point match state, deterministic movement, animation events, a seeded RNG, input history, snapshots, and checksums.
- Added Studio character and movement tools, PNG and sprite-sheet frames, animation playback, per-frame collision editing, and a two-player movement preview.
- Added schema 2 character authoring with schema 1 load and migration support.
- Added desktop keyboard and gamepad remapping plus simulation, compatibility, and input tests.

## 0.0.001

- Established the CMake desktop and headless builds and the FirstFrame version source.
- Added the standalone Runtime shell and dockable Studio workspace.
- Added schema 1 project creation, loading, saving, validation, and recent projects.
- Added project-format and application launch tests.
