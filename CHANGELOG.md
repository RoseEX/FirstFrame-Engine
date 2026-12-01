# Changelog

## 0.0.017

- Show attack timing as a single scrollable row of numbered simulation-frame boxes.
- Add deletion controls for attacks, characters, stages, animations, gameplay definitions, and asset folders.

## 0.0.016

- Give Studio workspace navigation its own widget IDs so the Animation page button and clip picker can share a label.

## 0.0.015

- Organize Studio into five workspaces with a branded toolbar, docking presets, a command palette, and persistent appearance preferences.
- Add project and character creation wizards, shared character and stage standards, individual overrides, and undoable bulk linking.
- Improve timeline and collision editing, add attack templates and frame data, and support directional command recording.
- Add asset thumbnails, labels, drag-and-drop, portrait assignment, and navigable project validation findings.
- Create and rename nested asset library folders and move PNGs between them.

## 0.0.014

- Add an optional two- or three-fighter Tag Team mode with team lineup selection, manual tags, and knockout replacement.
- Share meter across each side while preserving individual fighter health, resources, and script state in deterministic snapshots.

## 0.0.013

- Start new commands with no destination. Assign an attack or movement ability with one selector, or save the command unassigned.

## 0.0.012

- Give the Studio workspace a wider canvas, scalable type, and a Project Settings shortcut.
- Open the sprite-sheet importer from an empty animation or directly from Assets. Preview the grid and configure margins, spacing, frame order, timing, and pivot.
- Separate sprite crop and collision box field IDs. Add viewport panning and per-frame pivot presets.

## 0.0.011

- Add per-project display settings and fixed simulation rates, with pixel-art presets, filtering and fullscreen.
- Extend the Stage editor with camera composition, parallax, foreground art and music.
- Configure runtime menus, character and stage selection, round rules, HUD, hit effects and audio in Studio.
- Export a runnable folder containing Runtime and referenced assets.
- Keep Actions text fields focused while editing action names and defaults.

## 0.0.010

- Add project-defined input layouts, stable custom attacks, contextual command assignments, chords and ordered inputs.
- Author movement abilities, resources, states, alternate movesets, and combat transitions in Studio.
- Add custom animations, sprite-sheet slicing, timeline reordering, and command decision diagnostics.
- Extend the Lua gameplay API and Runtime controls. Add schema 7 and custom gameplay snapshots while retaining the legacy snapshot format.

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
