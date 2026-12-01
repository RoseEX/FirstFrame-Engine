# FirstFrame Studio guide

The toolbar groups editors into **Project**, **Characters**, **Stages**, **Game**, and **Playtest**. Press **Ctrl+P** to find an editor by name. **F5** starts or restarts Local Match by default. Choose **Back to editing** in Local Match to return to the previous editor.

Use **Window → Workspace layout** to choose Default, Compact, Animation, or Playtesting. You can redock and resize the panels. **Window → Editor Preferences** controls themes, accent, interface scale, font size, the playtest shortcut, and tooltips. Studio supports keyboard navigation. The current desktop interface has no screen-reader integration for individual editor controls.

1. Choose **New / Open** and enter or browse to a .ffproject file. To create a game, choose a template and optionally include sample characters and a stage. In **Characters → Overview**, choose **New character** and select starting stats. You can seed the Idle frame and portrait from PNGs. Speeds are pixels per tick and gravity is pixels per tick squared.
2. In **Animation**, select a motion and add a frame. Select a thumbnail in the timeline to edit that frame. In **Inspector**, import a PNG by entering its path and clicking **Import PNG**. Studio copies it into the project's `assets` folder. Set the sprite region, origin, frame duration in ticks, and optional event marker. Duplicate a frame to reuse its sprite and edit the next region. Use the viewport's **Fit** button to inspect the artwork. Motions with no authored clip use Idle.
3. Enable **Draw boxes**, choose a brush, and drag on the canvas. Red is Hit, blue is Hurt, gold is Push, and purple is Throw. Use the Collision Boxes controls to move, resize, duplicate, delete, copy, or paste boxes. Coordinates are relative to the actor origin and Y increases upward. Toggle category visibility to inspect overlapping boxes.
4. Open **Movement Preview**, choose the second character, then select **Start / reset preview**. Use **Pause** and **Step tick** to inspect motion, animation markers, and positions. Restart after character or input policy changes to test the new definitions.
5. Press Ctrl+S to save. Ctrl+Z and Ctrl+Y undo and redo the last 24 project edits. Text fields keep their own text undo while focused. **Revert to saved** restores the last saved authoring data. PNG imports are independent project files and remain available on disk.

Player 1 defaults to WASD for directions and F/G/H/J for LMHS. Player 2 uses the arrow keys and numpad 1–4. A gamepad uses the D-pad or left stick for directions and the four face buttons for LMHS. In **Controls**, select a binding and press the desired key or gamepad button. Opposite-direction policy and remapped inputs apply in the current Studio session.

### Size and orient a character's sprites

Select a character and open a frame in **Animation**. In the Inspector, set **Sprite scale** or click a percentage preset. Enable **Flip horizontally** for left-facing source art. These settings apply to every frame for that character in Studio previews and Runtime. The origin stays anchored and fighters still turn to face their opponent. Use **Zoom** to adjust the canvas view. Collision boxes use game pixels. Save with Ctrl+S.

### Recover a draft

Studio writes a separate recovery copy of a valid unsaved draft at five-second intervals. **Keep draft and exit** writes it immediately. On reopening the same project, choose **Restore draft** or **Keep saved project**. A draft based on an older manifest is skipped. Saving clears the recovery copy.

## Build and play a match

1. Select a character in **Characters**, then open **Attacks**. Fill the unassigned LMHS slots with starter attacks, or configure and enable each one. The attack's selected animation can refer to an authored clip. Select **Use hitboxes from animation frames** to use the Hit boxes from that clip during its active ticks.
2. In **Stages**, create a stage. Set the ground, boundaries, player spawns, round time, and camera range. Import an optional PNG background. The stage preview shows the floor, boundaries, and spawn positions.
3. In **Local Match**, choose both players and the stage, then select **Start local match**. Hold away to block. Use the collision overlay and frame readouts to inspect contacts. Select **Restart match** to apply current project settings and selections. **Stop match** returns to the setup without changing project data.
4. Save the project. Open the saved manifest in Runtime to play it outside Studio.

To start with a complete original game, enter an unused manifest path under **Project file** and choose **Create demonstration**.

## Author expanded moves

1. In **Attacks**, pick an LMHS slot and choose **Strike**, **Throw**, or **Projectile**. Throws can use a fixed box or frame-authored Throw boxes. A projectile uses the fixed box as its own shape. Set its speed and lifetime, then test it at a distance.
2. Set **Guard level** for a strike or projectile. Expand **Advanced combat** to set launch, knockdown, counter bonuses, and invulnerability or armor windows. Window start frames are zero-based. Author **Knockdown** and **Wake Up** animations as needed.
3. For a super, set the character's meter in **Characters → Overview**, then use **Show advanced properties** in **Attacks** to edit the move's cost and freeze ticks. **Cinematic cue** can schedule a named event on activation or hit. Delay is measured in gameplay ticks, excluding freezes.
4. Restart **Local Match** to apply edits. Use the collision overlay, meter and frame readouts, and last-event message to inspect the result.

## Author commands and combos

1. Enable the destination move in **Attacks**. In **Commands**, select **Add command** and choose the input button and destination. Use a preset such as **236** for down, down-forward, forward or **[4]6** for hold back, then forward. Edit the steps, charge hold, and timing for custom commands.
2. Set command priorities when two commands use the same input. A lower number wins when both destinations are available. Keep **Allow direct L / M / H / S attacks** enabled for ordinary button presses. Configure the damage drop per hit and minimum combo damage on the same tab.
3. In **Attacks**, pick the opening move, expand **Cancel routes**, and select **Add cancel route**. Set the destination, confirm requirement, first frame, and window length. For an L-to-M hit cancel, set the destination to M and the requirement to **Hit**. The first frame uses zero-based numbering.
4. Restart **Local Match** and enable **Command and combo debugger**. The direction history runs oldest to newest. The panel shows each player's combo hits, damage, and last damage multiplier, plus the latest matched command and cancel. Pause and step by tick to check timing.

## Author character scripts

1. Select a character and open **Scripts**. Paste Lua source or select **Tick callback** and choose **Use template**. Enable the script and grant the attack or cinematic capability if the source uses it.
2. Select **Validate source** to compile without running it. Save the project with Ctrl+S.
3. Restart **Local Match**. The starter script increases `focus` and enters `focused` when you press the logical S action. The script readout shows state, age, resources, and any fault. The default Player 1 S key is J.

See the [Lua gameplay API](scripting.md) for all hooks and functions.

## Customize a game's combat layout

1. Open **Actions** and choose a three-, four-, or six-button template, or start with **Custom layout**. Rename actions and enter defaults for each player's keyboard and the gamepad. Examples include `K`, `Keypad 6`, and `rightshoulder`. The built-in layout is Light, Medium, Heavy, and Special. Action IDs stay stable when names and physical defaults change.
2. In **Attacks**, create or duplicate a move. Set its frame data, guard and contact behavior, animation, resources, combo hit requirements, and eligibility. Use **Animation → Animation tools → New custom animation** to create an independent clip. Drag frame thumbnails to reorder them, or use **Import sprite sheet** to add frames from a grid. Set collision boxes on the resulting frames.
3. Use **Assignments** to choose an attack for each action and numpad direction in a selected context. A cell can create, edit, replace, or remove its assignment. Use **Commands** for charges, directional sequences, timed button combinations, ordered action presses, and movement ability destinations. Add another row with the same input and a different context to give an action multiple meanings. Lower priority numbers win. The **Allow direct L / M / H / S attacks** option controls the built-in fallback. Empty matrix cells are valid.
4. Open **Gameplay** to author movement abilities, resources, states, and alternate movesets. Set the ability's timing, eligibility, costs, and animation, then select it as a command destination. Set up cancel routes in **Attacks** for attack-to-movement or attack-to-attack transitions. To allow a movement-to-attack cancel, enable attacks on the ability and set its attack window. Use **Required ability** in a command to target a specific dash, run, or other movement.
5. To transform a character, create a moveset, assign it to a state, and create a transition into that state. Restrict attacks to that moveset where needed. A transition selects the new moveset for future actions. Existing projectiles retain the move that launched them. Enable a resource's gauge to show it during play.
6. Use **Validate** to check the draft's project data, sprite paths, and enabled Lua source. Save, then restart **Local Match**. Open **Command decisions** to see buffered commands, eligibility, priorities, and active cancel windows. Use **Pause** and **Step tick** to inspect a decision before it scrolls past.

**Controls** in Studio changes the current player's physical mapping. In Runtime, press **F2** and use the arrow keys to select the player and action. Press **Enter**, then press the physical key or gamepad button. The player mapping lasts for the session and leaves the saved project defaults intact.

New commands start with **Destination → None**. Choose an attack or a movement ability when the command is ready for play. A command with no destination can be saved and remains visible in the command debugger. It leaves the input available to other commands and direct attacks.

**Frame data** shows startup, active, and recovery together. Each numbered box is one simulation tick, or 1/60 of a second at the default project rate. Scroll horizontally for long moves. Frame numbers start at 0, as they do in cancel windows.

Use **Delete attack** to remove a custom move or **Clear attack slot** to reset a default move. Affected commands switch to **None**, and incoming cancel routes are removed. **Animation tools** can delete a custom clip or clear frames from a motion slot. When a custom clip is deleted, attacks and abilities assigned to it use their motion slot.

Use **Delete character** or **Delete stage** to remove an entry and its playable-list membership. **Gameplay** shows which references to clear before deleting a referenced definition. In **Assets**, right-click a folder and choose **Delete folder** to move its assets and subfolders up one level. Press Ctrl+Z to undo project edits.

### Use Lua with custom gameplay

Enable the script and **Allow custom gameplay conditions and effects** in **Scripts**. Enter a matching name in an attack, command, cancel route, ability, or transition's **Lua condition** field. Return `true` for that name when `ff.event` is `"condition"`. Conditions can read state and resources. They cannot change gameplay state or draw random numbers. The engine allows up to 16 condition evaluations per fighter per tick.

```lua
if ff.event == "condition" and ff.condition == "can_burst" then
    return ff.health <= 300
end
```

Use the stable IDs displayed by the authoring tools. `ff.held(id)` and `ff.pressed(id)` read custom actions. `ff.attack(id, damage, hitstun, knockback)` requests a move by ID and requires the attack capability. `ff.move(id)` requests an authored movement ability on the tick event. `ff.character_state` and `ff.ability` expose the current IDs. `ff.change_state(id)` changes an authored state, while `ff.resource(id)` and `ff.set_resource(id, value)` access authored resources. For a movement activation callback, handle `ff.event == "movement"` and read `ff.ability`.

## Configure and export a game

1. Open **Project → Settings → Display**. The project defaults to a 1920 × 1080 render target, a 1280 × 720 startup window, and a 16:9 aspect ratio. Choose a lower preset such as 320 × 180 or 640 × 360 for pixel art, or enter custom dimensions. The logical coordinate height is 540 units and the aspect ratio sets its width. Set the internal dimensions to the same aspect as the logical canvas for consistent pixel density.
2. Choose **Fit** for letterboxing, **Integer** for whole-number scaling with Fit when the window is too small, **Stretch** to fill the window at its aspect ratio, or **Fill** to cover the window and crop the edges. **Pixel-art filtering** defaults to nearest neighbour and controls character sprites and scaling from the render target. **Stage art filtering** defaults to linear and controls stage background and foreground images. Enable **Start fullscreen** or use **F11** during play.
3. Use **Game → Game rules** for round time and required wins. The simulation runs at a fixed 60 ticks per second by default. Change the project rate before tuning moves. Movement, animation, and input windows are authored in ticks, so changing the rate changes their duration in seconds. Round timers keep their configured duration in seconds. Snapshots require a matching simulation rate.
4. Open **Stages** to set boundaries, player spawns, camera limits, zoom, vertical offset and parallax. Import a background or ground foreground as a PNG, pick a clear color, and assign a WAV for looping stage music. The stage map shows placement and camera limits. Use **Preview gameplay camera** to see how the scene will frame the starting positions.
5. In **Menus and HUD**, enable the selection menu, edit the game title and button labels, set the menu colors, and choose which HUD elements and hit sparks to show. The current Runtime font supports ASCII. Use **Character and stage selection** to limit the playable roster and stages. Use **Audio** to import WAV sounds for hits and blocks and set music and sound volumes. Restart Local Match to preview updated audio or round settings.
6. Save the project. Open **Project → Export**, enter the path of a new folder inside an existing directory, and choose **Export playable folder**. The new folder includes Runtime, the saved project, and the project's referenced PNG and WAV assets. Run the program inside that folder to open the game.

Use the arrow keys or a gamepad D-pad in the selection menu. Confirm and advance between rounds with **Enter** or the gamepad's south button. **F3** returns to the selection menu when the project enables it.

To package a saved project from a terminal, run `FirstFrameStudio --export-game PROJECT.ffproject DESTINATION`.

## Create a tag-team game

1. In **Game → Game rules → Tag Team**, enable **Tag Team** and choose two or three fighters per team. Leave **Bring in a reserve after knockout** enabled to keep the round going while that team has a healthy reserve. Turning it off lets a knockout end the round.
2. Enable **Allow manual tagging** to cycle through living teammates. Set the cooldown in simulation ticks and select a logical action, or keep **Dedicated Tag action**. The dedicated action defaults to **L** for Player 1, **Keypad 5** for Player 2, and **left shoulder** on a gamepad. Choose a separate action from attacks or movement because Tag reserves the selected action while this mode is active.
3. Start **Local Match** and choose a lead and reserves for each side. In Runtime, enable **Launch into selection menu** for lineup selection on startup, or press **F3** to return to team selection.
4. Tag while grounded and free to act. The next living fighter in the lineup enters with their own health, resources, and script state. Tagging keeps the team's meter. The lead supplies the starting amount and the largest meter limit among the selected fighters sets its capacity. The HUD shows the reserves' health below the active health and shared meter. A time limit compares the percentage of health remaining across the entire team.

## Import a sprite sheet

1. Select the character and the animation you want to populate. Open **Animation → Import sprite sheet** even if the animation is empty. Choose **Browse…** to pick an external PNG. To reuse a project PNG, right-click it under **Assets** and choose **Use as sprite sheet**.
2. Set the columns and rows. Expand **Margins and spacing** for sheets with padding or gutters. The preview highlights the cells being imported. Click a cell to choose where to start, then set **Frame count** or choose **All remaining cells**. By default, frames read across each row. Enable **Read columns first** to read down each column.
3. Set **Ticks per frame** and the origin. Use **Import frames** to add them to the timeline. For an animation with one empty placeholder, **Replace the blank frame** replaces it with the imported frames.
4. Open the **Inspector** to adjust source crop and pivot per frame. Collision boxes have their own **Box bounds** fields. Middle-drag to pan the animation viewport. **Fit** recenters the canvas and fits the selected sprite.

## Set project-wide standards

1. Open **Project → Standards** and set default health, meter, wake-up, and movement for characters. For stages, set geometry, round time, zoom, camera offset, and parallax. Meter start and capacity share a link. Stage geometry links boundaries, camera limits, and spawn points together.
2. New characters created with **Project defaults** and new stages inherit these values. In an individual character or stage, clear **Use project default** to make an override starting from the current effective value.
3. For existing entries, expand **Apply to existing entries**. Pick a standard, review the current and new values, select the entries, and choose **Link selected to project default**. One undo restores the prior selection's link states.
4. Restart Local Match to apply standards changes. An exported game will use the same effective values.

## Review authoring changes

- In **Animation**, use **View options** to enable onion skinning, change grid snapping, or adjust collision-box labels and opacity. With **Draw boxes** off, drag a box to move it or use its corner handles to resize it. Shift-click or choose **Select all frames** to apply timing, pivot, or copied collision boxes across frames.
- In **Commands**, use **Direction keypad** to build a motion or **Record input** to capture Player 1 directions and the last action chord. The recorded values are editable. Set the destination when ready.
- In **Assets**, drag PNGs in from the file manager, then drag an asset onto the Sprite section of a selected animation frame. Right-click a PNG to label, duplicate, favorite, or find its usages.
- Choose **New folder** in **Assets** to organize PNGs. Open a folder to create a subfolder or use **Rename this folder**. Move a PNG by dropping it onto a folder or choosing **Move to folder** from its context menu. Folder changes save with the project and preserve existing sprite references.
- Choose **Validate** in the global toolbar to see errors, warnings, and suggestions. Each finding can open the relevant editor.
