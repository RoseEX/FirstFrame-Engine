# Project format

Studio creates a UTF-8 JSON file with the extension `.ffproject`. Enter a path in an existing folder and a project name in the Workspace panel, then select **Create project**. Enter the path and select **Open project**, or choose a recent project from Project Explorer. Edit the name in the Inspector and select **Save** or press Ctrl+S. Use **File → Close project** after saving or reverting changes.

```json
{
  "schemaVersion": 2,
  "id": "5312e3c19fe64419877eca468114a723",
  "name": "Training Room",
  "characterDefinitions": []
}
```

The schema version is independent of the engine version. The project ID is a generated stable, 32-character lowercase hexadecimal string. The name is a nonblank single line up to 200 UTF-8 bytes. Studio preserves unknown fields when saving a supported manifest. Unsupported and malformed manifests are protected from overwrite. New projects require a free filename. Saves stage a complete file next to the destination and publish it only after the write succeeds. Edit a manifest from one Studio instance at a time.

Schema 1 projects open directly and upgrade to schema 2 on save. The migration adds the character list and keeps project IDs and unknown fields. If a legacy extension already uses the reserved `characterDefinitions` name, Studio protects the original file and reports the conflict. Older Studio builds require a schema 1 copy.

Each character has a stable ID, movement parameters in raw signed Q16.16 units, and animations keyed by motion. Frames and collision boxes hold stable IDs so reordering preserves fields attached to them. Frames store their duration, marker, sprite region, and origin. Boxes store a category and the rectangle `[x, y, width, height]` in actor-local pixels. Unknown fields in retained character, animation, frame, and box data are preserved on save.

Imported PNG references are project-relative and stay under `assets/`. Keep the manifest and assets directory together when moving or copying a project. Missing sprites are reported in the preview. Recent projects and the dock layout are stored in Studio preferences.
