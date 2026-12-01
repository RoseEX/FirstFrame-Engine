# Development status

- **Milestone** — December 24, 2026 target for 0.1.0, subject to acceptance and owner approval.
- **Branch and version** — dev, 0.0.005.
- **Phase** — Christmas stabilization complete. Owner approved Medium effort.
- **Implemented** — Data-driven LMHS combat, deterministic contact and round resolution, attack and stage editing, Studio local versus, standalone Runtime project loading, and the original Rooftop Relay demo.
- **Compatibility** — Schema 1 and 2 open directly and upgrade to schema 3 on save. Existing character data and retained extension fields survive migration. Legacy characters load with combat disabled until authored. See [project format](project-format.md).
- **Architectural decisions** — Simulation collects both contacts before applying damage and stun. Studio and Runtime share the same simulation, project model, and SDL match view.
- **Stabilization fixes** — Ambiguous JSON with duplicate keys is rejected before edits, Studio keeps playtest input in its active context, and Runtime validates explicit player selections while retaining the default solo mirror match.
- **Sprite controls** — A stabilization follow-up added per-character sprite scale and default horizontal flip in schema 3. Studio and Runtime share the visual placement calculation around the frame origin.
- **Verification** — Version 0.0.005 passed 36 Windows Release tests and 29 Windows headless tests. Set scale to 50% and enabled flip in Studio, saved the QA project, then loaded and rendered it in Runtime.
- **Build reproducibility** — For 0.0.004, two separate Release build directories produced matching SHA-256 hashes for Studio and Runtime with UCRT64 GCC 15.2, GNU ld 2.45, CMake 4.2.3, Ninja 1.13.2, and the same pinned dependency checkouts in this workspace.
- **Known limitations** — Native Linux verification remains open. Studio control remaps are session-only. Project licensing remains undecided. Export packaging and networking remain future work.
- **Pending** — The 0.1.0 release review requires High effort and explicit owner approval. Version promotion, merging, tagging, and publishing each require explicit authorization.
- **Next steps after approval** — Review the full milestone acceptance criteria, project compatibility, determinism, reproducibility, known issues, and documentation. Prepare release notes and report the release decisions to the owner.
