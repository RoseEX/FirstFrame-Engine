# Changelog

## 0.0.009

- Refresh Studio with docked authoring panels, a searchable PNG list, project navigation, and quick Play.
- Place frame thumbnails and timings beneath the sprite viewport and move editable frame properties into the Inspector.
- Add project-wide undo and redo, timed recovery copies, and recovery on project open.

## 0.0.008

- Add optional Lua 5.4 gameplay scripting and the versioned FirstFrame API.
- Author character states, integer resources, and attack variants. Schedule and filter cinematic cues on the gameplay clock.
- Edit and validate per-character scripts in Studio and inspect their live resources and faults in Local Match.
- Save projects in schema 6 and include script state, cues, and attack overrides in deterministic snapshots.

## 0.0.007

- Add custom facing-relative motion and charge commands with configurable priority.
- Add hit, block, and whiff cancel routes, combo damage scaling, and deterministic snapshot support.
- Author commands and cancel routes in Studio and inspect input history, cancels, and combo damage in Local Match.
- Save projects in schema 5 and retain support for opening schemas 1 through 4.

## 0.0.006

- Add ground throws, projectiles, high and low guard, counter hits, armor and invulnerability.
- Add launch, knockdown and wake-up reactions, meter and super freeze.
- Author expanded moves and timed cinematic cues in Studio and play them in the shared simulation.
- Upgrade projects to schema 4 on save and cover the new combat state in snapshots and tests.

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
