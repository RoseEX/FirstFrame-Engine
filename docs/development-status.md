# Development status

- **Milestone** — December 24, 2026 foundation milestone. The tentative public version is 0.0.010. Version 0.1.0 is reserved for a larger release with scope and timing to be decided.
- **Branch and version** — dev, 0.0.009.
- **Phase** — Phase 06, Studio Refresh, complete. Owner approved Medium effort.
- **Implemented** — Docked project navigation, PNG filtering and reuse, frame thumbnails beneath the viewport, a frame inspector, viewport fit, quick play, project-wide edit history, and timed recovery drafts. [Studio guide](studio-guide.md)
- **Compatibility** — Projects use schema 6 and match snapshots use version 5. The refreshed dock layout has its own preference file.
- **Architectural decisions** — Undo stores up to 24 authored project states per open project. Recovery writes a separate draft and checks the saved manifest before offering it. The timeline loads thumbnails only for visible frames. Studio reduces its redraw rate when unfocused.
- **Stabilization fixes** — Ambiguous JSON with duplicate keys is rejected before edits, Studio keeps playtest input in its active context, and Runtime validates explicit player selections while retaining the default solo mirror match.
- **Sprite controls** — A stabilization follow-up added per-character sprite scale and default horizontal flip in schema 3. Studio and Runtime share the visual placement calculation around the frame origin.
- **Verification** — 62 Windows Release and 55 Windows headless tests passed, including undo/redo and recovery checks. In a disposable Studio project, the animation workspace displayed its viewport, thumbnails and inspector. Ctrl+Z and Ctrl+Y restored and reapplied the sprite scale. The draft was retained on exit without modifying the saved manifest. Recovery reopening was verified in tests.
- **Build reproducibility** — The previous 0.0.005 review had matching executable SHA-256 hashes across two independent build directories and the existing candidate. The [foundation release review](foundation-release-review.md) records that evidence.
- **Known limitations** — Native Linux verification remains open. Each character has one gameplay script. Scripted variants use the authored LMHS slots and custom states use the gameplay API. Studio control remaps are session-only. Visual cinematic playback remains in the cinematic phase. Project licensing remains undecided.
- **Phase 06 reference** — The [Studio refresh reference](design/phase-06-studio-refresh.md) guided the layout, color treatment and animation workflow.
- **Pending** — Phase 07 requires High effort and explicit owner approval under the repository roadmap. The foundation release remains subject to separate approval. [Draft release notes](foundation-release-notes.md)
- **Next steps after approval** — Expand the animation timeline and sprite-sheet tools, collision and attack editing, character state and resource authoring, validation, and cinematic assignments.
