# Development status

- **Milestone** — December 24, 2026 foundation milestone. The tentative public version is 0.0.010. Version 0.1.0 is reserved for a larger release with scope and timing to be decided.
- **Branch and version** — dev, 0.0.006.
- **Phase** — Phase 03, Expanded Combat Systems, complete. Owner approved High effort.
- **Implemented** — Ground throws and clashes, swept projectiles, high and low guard, counter hits, armor and invulnerability, launch and knockdown reactions, invulnerable wake-up, meter and super freeze, and scheduled cinematic cues. Studio can author the new settings and playtest them.
- **Compatibility** — Schema 1, 2 and 3 open directly and upgrade to schema 4 on save. Schema 3 combat settings survive migration. Projects saved to schema 4 require the newer Studio or Runtime. See [project format](project-format.md).
- **Architectural decisions** — Simulation evaluates both contacts before applying damage and stun. Snapshot version 3 includes pending cues, live projectiles, and all new combat state. Studio and Runtime share the simulation, project model, and SDL match view.
- **Stabilization fixes** — Ambiguous JSON with duplicate keys is rejected before edits, Studio keeps playtest input in its active context, and Runtime validates explicit player selections while retaining the default solo mirror match.
- **Sprite controls** — A stabilization follow-up added per-character sprite scale and default horizontal flip in schema 3. Studio and Runtime share the visual placement calculation around the frame origin.
- **Verification** — Version 0.0.006 passed 46 Windows Release tests and 39 Windows headless tests. Opened a schema 3 project in Studio, authored a projectile, verified its 65 damage in Local Match, then saved as schema 4 and loaded it in standalone Runtime.
- **Build reproducibility** — The previous 0.0.005 review had matching executable SHA-256 hashes across two independent build directories and the existing candidate. The [foundation release review](foundation-release-review.md) records that evidence.
- **Known limitations** — Native Linux verification remains open. Studio control remaps are session-only. Cinematic cues have timing and actor bindings, with playback deferred to the cinematic phase. Project licensing remains undecided.
- **Phase 06 reference** — The owner supplied a visual reference for the [Studio refresh](design/phase-06-studio-refresh.md). Implementation remains subject to Phase 06 approval.
- **Pending** — Phase 04 requires High effort and explicit owner approval. Foundation release review and release decisions remain subject to separate approval. [Draft release notes](foundation-release-notes.md)
- **Next steps after approval** — Implement motion and charge inputs, command priorities, combo and damage scaling, cancel windows and gatlings, the Studio command editor, and combo debugging tools.
