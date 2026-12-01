# Development status

- **Milestone** — December 24, 2026 foundation milestone. The tentative public version is 0.0.010. Version 0.1.0 is reserved for a larger release with scope and timing to be decided.
- **Branch and version** — dev, 0.0.005.
- **Phase** — Foundation release review completed for candidate 0.0.005 with owner-approved High effort. The release target was subsequently revised.
- **Implemented** — Data-driven LMHS combat, deterministic contact and round resolution, attack and stage editing, Studio local versus, standalone Runtime project loading, and the original Rooftop Relay demo.
- **Compatibility** — Schema 1 and 2 open directly and upgrade to schema 3 on save. Existing character data and retained extension fields survive migration. Legacy characters load with combat disabled until authored. See [project format](project-format.md).
- **Architectural decisions** — Simulation collects both contacts before applying damage and stun. Studio and Runtime share the same simulation, project model, and SDL match view.
- **Stabilization fixes** — Ambiguous JSON with duplicate keys is rejected before edits, Studio keeps playtest input in its active context, and Runtime validates explicit player selections while retaining the default solo mirror match.
- **Sprite controls** — A stabilization follow-up added per-character sprite scale and default horizontal flip in schema 3. Studio and Runtime share the visual placement calculation around the frame origin.
- **Verification** — Fresh 0.0.005 builds passed 36 Windows Release tests and 29 Windows headless tests. A Studio-generated project loaded and rendered in Runtime after relocation.
- **Build reproducibility** — Two independent build directories and the existing 0.0.005 candidate produced matching executable SHA-256 hashes. The toolchain, hashes, and acceptance evidence are in the [foundation release review](foundation-release-review.md).
- **Known limitations** — Native Linux verification remains open. Studio control remaps are session-only. Project licensing remains undecided. Export packaging and networking remain future work.
- **Phase 06 reference** — The owner supplied a visual reference for the [Studio refresh](design/phase-06-studio-refresh.md). Implementation remains subject to Phase 06 approval.
- **Pending** — Confirm the foundation release version, licensing, asset scope, and next development phase with the owner. Version promotion, pushing, merging, tagging, and publishing each require explicit authorization. [Draft release notes](foundation-release-notes.md)
- **Next steps after approval** — Continue validated development increments on dev. When the foundation release is approved, rebuild and retest its actual candidate before requesting integration and publication authorization.
