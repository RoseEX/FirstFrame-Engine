# Development status

- **Milestone** — December 24, 2026 target for 0.1.0, subject to acceptance and owner approval.
- **Branch and version** — dev, 0.0.005.
- **Phase** — 0.1.0 release review complete. Owner approved High effort for the review.
- **Implemented** — Data-driven LMHS combat, deterministic contact and round resolution, attack and stage editing, Studio local versus, standalone Runtime project loading, and the original Rooftop Relay demo.
- **Compatibility** — Schema 1 and 2 open directly and upgrade to schema 3 on save. Existing character data and retained extension fields survive migration. Legacy characters load with combat disabled until authored. See [project format](project-format.md).
- **Architectural decisions** — Simulation collects both contacts before applying damage and stun. Studio and Runtime share the same simulation, project model, and SDL match view.
- **Stabilization fixes** — Ambiguous JSON with duplicate keys is rejected before edits, Studio keeps playtest input in its active context, and Runtime validates explicit player selections while retaining the default solo mirror match.
- **Sprite controls** — A stabilization follow-up added per-character sprite scale and default horizontal flip in schema 3. Studio and Runtime share the visual placement calculation around the frame origin.
- **Verification** — Fresh 0.0.005 builds passed 36 Windows Release tests and 29 Windows headless tests. A Studio-generated project loaded and rendered in Runtime after relocation.
- **Build reproducibility** — Two independent build directories and the existing 0.0.005 candidate produced matching executable SHA-256 hashes. The toolchain, hashes, and acceptance evidence are in the [release review](release-review-0.1.0.md).
- **Known limitations** — Native Linux verification remains open. Studio control remaps are session-only. Project licensing remains undecided. Export packaging and networking remain future work.
- **Pending** — The owner needs to decide the licensing and asset scope for publication. Version promotion, pushing, merging, tagging, and publishing each require explicit authorization. [Draft release notes](release-notes-0.1.0.md)
- **Next steps after approval** — Promote the version on dev, update the release documentation, then rebuild and retest the promoted binaries before requesting integration and publication authorization.
