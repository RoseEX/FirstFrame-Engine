# Project format

Studio creates a UTF-8 JSON file with the extension `.ffproject`. Enter a path in an existing folder and a project name in the Workspace panel, then select **Create project**. Enter the path and select **Open project**, or choose a recent project from Project Explorer. Edit the name in the Inspector and select **Save** or press Ctrl+S. Use **File → Close project** after saving or reverting changes.

```json
{
  "schemaVersion": 1,
  "id": "5312e3c19fe64419877eca468114a723",
  "name": "Training Room"
}
```

The schema version is independent of the engine version. The project ID is a generated stable, 32-character lowercase hexadecimal string. The name is a nonblank single line up to 200 UTF-8 bytes. Studio preserves unknown fields when saving a supported manifest. Unsupported and malformed manifests are protected from overwrite. New projects require a free filename. Saves stage a complete file next to the destination and publish it only after the write succeeds. Edit a manifest from one Studio instance at a time.

Recent projects and the dock layout are stored in Studio preferences. Asset references and migrations will be introduced with a schema that needs them.
