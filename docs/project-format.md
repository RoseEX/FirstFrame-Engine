# Project format

Studio creates a UTF-8 JSON file with the extension `.ffproject`. Choose **New / Open**, enter a path in an existing folder and a project name, then select **Create project**. Enter the path and select **Open project**, or choose a recent project from Project Explorer. Edit the name in the Inspector and select **Save** or press Ctrl+S. Use **File → Close project** after saving or reverting changes.

```json
{
  "schemaVersion": 6,
  "id": "5312e3c19fe64419877eca468114a723",
  "name": "Training Room",
  "characterDefinitions": [],
  "stageDefinitions": []
}
```

The schema version is independent of the engine version. The project ID is a generated stable, 32-character lowercase hexadecimal string. The name is a nonblank single line up to 200 UTF-8 bytes. Studio preserves unknown fields when saving a supported manifest. Unsupported and malformed manifests, including duplicate fields, are protected from overwrite. New projects require a free filename. Saves stage a complete file next to the destination and publish it only after the write succeeds. Edit a manifest from one Studio instance at a time.

Schema 1 through 5 projects open directly and upgrade to schema 6 on save. The migration keeps project IDs and unknown fields. Schema 1 and 2 characters load with combat slots disabled. Schema 3 through 5 characters retain their combat settings. If a legacy extension uses a newly reserved field, Studio protects the original file and reports the conflict. Keep an earlier copy to open the project in an earlier Studio build.

Each character has a stable ID, movement parameters in raw signed Q16.16 units, and animations keyed by motion. Frames and collision boxes hold stable IDs so reordering preserves fields attached to them. Frames store their duration, marker, sprite region, and origin. Boxes store a category and the rectangle `[x, y, width, height]` in actor-local pixels. Unknown fields in retained character, animation, frame, and box data are preserved on save.

The character `combat` object stores maximum health, action priority, and moves keyed by L/M/H/S. Stage definitions include stable IDs, ground height and horizontal bounds, two spawn coordinates, camera limits, a round timer, and an optional background reference. Retained combat and stage objects preserve extension fields.

Schema 4 supports the Throw box category and the Knockdown and Wake Up animation slots. Optional `combat.advanced` settings define meter and wake-up timing. Each move can also have an `advanced` object with its contact type, guard level, reaction, armor and invulnerability windows, projectile travel, meter effects, super freeze, and cinematic cue. Moves with no advanced fields behave as ordinary mid strikes.

Schema 5 adds optional command and combo fields. `combat.commands` holds up to 32 entries with a stable `id`, a `name`, a logical `button` and `target` from LMHS, and a `priority` from -1000 through 1000. `motion` holds up to eight facing-relative numpad directions from 1 through 9. `motionTicks` ranges from 1 through 60 and `endGrace` ranges from 0 through 12. `chargeDirection` uses 0 to disable the charge or a non-neutral numpad direction. `chargeTicks` ranges from 1 through 180. `combat.buttonFallback` defaults to true. `combat.comboScaling` stores `decay` from 0 through 100 and `minimum` from 1 through 100, with defaults of 0 and 20.

Each move's optional `cancelRoutes` holds up to 16 entries with a stable `id`, an LMHS `target`, a zero-based `first` frame from 0 through 1799, a `ticks` duration from 1 through 1800, and a `condition` of `Any`, `Hit`, `Block`, or `Hit or Block`. Unknown fields on retained commands and routes follow their stable IDs.

Schema 6 adds an optional `script` object to each character. It stores `apiVersion` (currently 1), up to 16 KiB of UTF-8 Lua `source`, and the boolean flags `enabled`, `attacks`, and `cinematics`. The flags default to false. Script source travels with the character in the manifest. Studio validates Lua syntax separately so it can retain unfinished drafts. [Lua gameplay API](scripting.md)

Imported PNG references are project-relative and stay under `assets/`. Keep the manifest and assets directory together when moving or copying a project. Missing sprites are reported in the preview. Recent projects and the dock layout are stored in Studio preferences. Unsaved drafts are stored beside the manifest as `.ffproject.autosave` and are offered only when they match the saved project.

The optional character `spriteAppearance` object stores `scalePercent` from 1 through 400 and `flipHorizontal` for left-facing source art. Missing settings default to 100 percent and right-facing art. Builds before 0.0.005 use the original sprite appearance.
