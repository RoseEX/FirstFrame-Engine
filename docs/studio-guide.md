# Studio character tools

Use **New / Open**, **Save**, and **Play** in the Workspace toolbar. **F5** starts or restarts Local Match. Select a character or stage in Project Explorer to jump to its editor. Filter the imported PNG list and select a PNG while editing a frame to reuse it. **Window → Reset workspace layout** restores the default panel arrangement.

1. Create or open a project in **Workspace → Project file**. In the **Characters** tab, choose **New character**, give it a name, and adjust walking speed, jump, and gravity. Speeds are pixels per tick and gravity is pixels per tick squared.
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
3. For a super, enable the character's meter in **Meter and wake-up**, then set the move's cost and freeze ticks. **Cinematic cue** can schedule a named event on activation or hit. Delay is measured in gameplay ticks, excluding freezes.
4. Restart **Local Match** to apply edits. Use the collision overlay, meter and frame readouts, and last-event message to inspect the result.

## Author commands and combos

1. Enable the destination move in **Attacks**. In **Commands**, select **Add command** and choose the input button and destination. Use a preset such as **236** for down, down-forward, forward or **[4]6** for hold back, then forward. Edit the steps, charge hold, and timing for custom commands.
2. Set command priorities when two commands use the same input. A lower number wins when both destinations are available. Keep **Allow direct L / M / H / S attacks** enabled for ordinary button presses. Configure the damage drop per hit and minimum combo damage on the same tab.
3. In **Attacks**, pick the opening move, expand **Cancel routes**, and select **Add cancel route**. Set the destination, confirm requirement, first frame, and window length. For an L-to-M hit cancel, set the destination to M and the requirement to **Hit**. The first frame uses zero-based numbering.
4. Restart **Local Match** and enable **Command and combo debugger**. The direction history runs oldest to newest. The panel shows each player's combo hits, damage, and last damage multiplier, plus the latest matched command and cancel. Pause and step by tick to check timing.

## Author character scripts

1. Select a character and open **Scripts**. Paste Lua source or choose **Insert starter script**. Enable the script and grant the attack or cinematic capability if the source uses it.
2. Select **Validate source** to compile without running it. Save the project with Ctrl+S.
3. Restart **Local Match**. The starter script increases `focus` and enters `focused` when you press the logical S action. The script readout shows state, age, resources, and any fault. The default Player 1 S key is J.

See the [Lua gameplay API](scripting.md) for all hooks and functions.
