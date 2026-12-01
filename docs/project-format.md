# Project format

Studio creates a UTF-8 JSON file with the extension `.ffproject`. Enter a path in an existing folder and a project name in the Workspace panel, then select **Create project**. Enter the path and select **Open project**, or choose a recent project from Project Explorer. Edit the name in the Inspector and select **Save** or press Ctrl+S. Use **File → Close project** after saving or reverting changes.

```json
{
  "schemaVersion": 3,
  "id": "5312e3c19fe64419877eca468114a723",
  "name": "Training Room",
  "characterDefinitions": [],
  "stageDefinitions": []
}
```

The schema version is independent of the engine version. The project ID is a generated stable, 32-character lowercase hexadecimal string. The name is a nonblank single line up to 200 UTF-8 bytes. Studio preserves unknown fields when saving a supported manifest. Unsupported and malformed manifests, including duplicate fields, are protected from overwrite. New projects require a free filename. Saves stage a complete file next to the destination and publish it only after the write succeeds. Edit a manifest from one Studio instance at a time.

Schema 1 and 2 projects open directly and upgrade to schema 3 on save. The migration keeps project IDs and unknown fields. Legacy characters load with combat slots disabled and existing animation and movement data intact. If a legacy extension uses a newly reserved combat, animation, or stage field, Studio protects the original file and reports the conflict. Keep an earlier copy to open the project in an earlier Studio build.

Each character has a stable ID, movement parameters in raw signed Q16.16 units, and animations keyed by motion. Frames and collision boxes hold stable IDs so reordering preserves fields attached to them. Frames store their duration, marker, sprite region, and origin. Boxes store a category and the rectangle `[x, y, width, height]` in actor-local pixels. Unknown fields in retained character, animation, frame, and box data are preserved on save.

The character `combat` object stores maximum health, action priority, and moves keyed by L/M/H/S. Stage definitions include stable IDs, ground height and horizontal bounds, two spawn coordinates, camera limits, a round timer, and an optional background reference. Retained combat and stage objects preserve extension fields.

Imported PNG references are project-relative and stay under `assets/`. Keep the manifest and assets directory together when moving or copying a project. Missing sprites are reported in the preview. Recent projects and the dock layout are stored in Studio preferences.

The optional character `spriteAppearance` object stores `scalePercent` from 1 through 400 and `flipHorizontal` for left-facing source art. Missing settings default to 100 percent and right-facing art. Builds before 0.0.005 use the original sprite appearance.
