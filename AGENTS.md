# FirstFrame development instructions

- Resume by reading this file and docs/development-status.md. Inspect the current branch and uncommitted changes, verify the recorded checkpoint, and continue only the approved phase.
- Develop on dev. Preserve user changes and branding. Never force-push, delete branches, push, merge to main, tag, or publish a release without owner authorization. Review, document, verify, and commit completed phases locally before reporting them.
- Use C++20 with descriptive names, explicit ownership, and narrow public interfaces. Keep the simulation independent of SDL, ImGui, audio, wall time, and networking. Share gameplay and project parsing across Studio, Runtime, and the future Server.
- Follow docs/building.md for CMake preset and Catch2/CTest commands. Run targeted tests during development and build and test at phase completion. Report actual results and disclose gaps.
- Maintain VERSION as the authoritative app and build version and update CHANGELOG.md for validated increments. Use 0.0.001, 0.0.002, and so on until the approved 0.1.0 release, then use SemVer.
- Keep project schema versions independent of engine versions. Use stable IDs and project-relative paths. Preserve supported unknown fields, protect unsupported projects from overwrite, and add tested migrations and backups when needed.
- Develop Studio and Engine in parallel. Every major gameplay feature needs corresponding authoring tools in its phase or an explicitly approved follow-up. Keep ordinary game creation data-driven and usable without programming.
- Authoritative simulation defaults to 60 Hz with defined numeric behavior, stable identifiers and tick ordering, seeded RNG, canonical snapshots, restoration, and checksums. Treat LMHS as configurable logical actions.
- Lua 5.4 is optional. Expose a versioned API with deterministic gameplay state, capability controls, and resource limits. Keep randomness, I/O, and timing under engine control. Treat project content as untrusted and keep dependencies pinned.
- Cinematics are optional. Separate presentation tracks from deterministic tick-scheduled gameplay events. Include authoritative sequence state in snapshots and prevent visual skipping from changing competitive timing. Keep gameplay playable in projects with no cinematics.
- Keep Server self-hostable and headless. Server authority owns outcomes. Preserve client/server asset separation and document security decisions for authentication, permissions, and persistence when those phases are approved.
- Update docs/development-status.md at meaningful checkpoints. Record the milestone, phase, version, branch, status, compatibility, verification, risks, effort settings, pending approvals, and exact next steps. Keep README and technical documentation aligned with shipped functionality.

## Roadmap and approval gates

| Phase | Objectives | Thinking effort |
| --- | --- | --- |
| Planning | Repository and initial architecture review | High |
| 00 | Engine and Studio foundation | Medium |
| 01 | Deterministic simulation and character tools | High |
| 02 | Playable combat and game creation | High |
| Stabilization | Christmas milestone QA and documentation | Medium |
| Release review | Review and approve 0.1.0 | High |
| 03–05 | Expanded combat, commands and combos, Lua | High |
| 06 | Studio refinement | Medium |
| 07 | Advanced character suite | High |
| 08A | Complete game creation suite | Medium |
| 08B–09 | Cinematic runtime, Cutscene Editor, modes, AI, replays | High |
| 10A | Dedicated server foundation | High |
| 10B | Authoritative rollback | Extra High |
| 10C–D | Accounts, lobbies, matchmaking | High |
| 10E–G | Dashboard, moderation, monitoring | Medium |
| 10H–I | Rankings, security, load testing and optimization | High |
| 11 | Distribution and export tools | Medium |

Before each phase, present the objectives, required effort and rationale, technical risks, and the approval request. Wait for the owner to confirm the setting and explicitly approve the phase. Obtain approval for significant architectural changes. If substantial complexity requires a higher effort mid-phase, preserve the current state, report the issue and uncommitted work, and request approval.
