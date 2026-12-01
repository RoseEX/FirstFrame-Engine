# Phase 06 Studio refresh reference

Use the owner-supplied mockup to guide a native, dockable Studio layout. The character viewport and animation timeline should stay visible while the user changes properties or collision boxes. Use a dark interface with restrained FirstFrame red for the active selection and primary Play action.

| Area | Design direction |
| --- | --- |
| Toolbar | Put New, Open, Save, and Play within reach. Use established keyboard shortcuts and display shortcuts in tooltips. |
| Project Explorer and Assets | Show characters, stages, and project resources in a tree. Keep imported assets searchable and close to whichever editor uses them. |
| Character workspace | Give the viewport the center of the layout. Put animation, attacks, movement, and collision tools in clear tabs. Show transparency, the origin, and the frame position. Keep zoom, fit, and playback near the preview. |
| Animation timeline | Put the motion list next to a row of selectable frame thumbnails. Indicate the playhead, frame duration, and loop state. Keep the project's simulation-tick timing visible where relevant. |
| Inspector | Show properties for the current selection. Bring sprite scale, default flip, origin, playback, and collision controls beside the viewport. |
| Output and status | Keep validation and playtest messages in a lower dock. Show the current project and whether it is ready to play. |

Prioritize the common workflow of opening a character, selecting a motion and frame, adjusting the sprite and collision boxes, saving, and playtesting. Keep it usable at the current default window size as well as when maximized. Treat the mockup's example data and controls as design cues. Add visible commands when their workflows are supported.

The original screenshot is kept locally at `docs/design/references/phase-06-studio-refresh.png`. Version 0.0.009 introduced the refreshed workspace. [Studio guide](../studio-guide.md)
