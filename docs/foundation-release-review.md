# FirstFrame foundation release review

The Windows milestone checks passed for candidate `0.0.005` at commit `485dd3c` on December 1, 2026. The owner later set `0.0.010` as the tentative foundation release version and reserved `0.1.0` for a larger release. The evidence below describes the reviewed candidate. Public release scope still depends on the project's licensing and whether the release will include Windows binaries.

## Milestone acceptance

| Area | Result and evidence |
| --- | --- |
| Engine | The Windows Release build succeeded. The headless suite verified the 60 Hz clock, fixed-point movement, LMHS input and attacks, health, blocking, hitstun, blockstun, hitstop, knockback, collision boxes, and round outcomes. |
| Studio | Project creation, loading, saving, PNG import, character and animation editing, visual collision authoring, attack and stage editing, and local playtesting were exercised during development. For this review, Studio generated a fresh project through its demonstration workflow. The candidate also retains the verified sprite scale and default flip controls. |
| Runtime | The Release executable loaded and rendered the shipped game and the newly generated project after relocation to a path containing a non-ASCII character. Runtime startup and player selection passed. A complete knockout round was verified through the shared match engine. A full two-player round in the standalone Runtime window was outside the observed desktop checks. |
| Rooftop Relay | The playable project contains Relay, Kiln, and Signal Rooftop, with original sprite sheets and background art. Tests exercised all four attacks from both characters and finished a round with a knockout. |
| Quality | The fresh Windows Release suite passed 36 of 36 tests. The fresh Windows headless suite passed 29 of 29 tests. The build, project format, determinism, combat, and Studio guides document the candidate. No critical crash occurred in these checks. |

## Architecture and compatibility

The simulation is independent of windowing, rendering, and wall time. Studio and Runtime share the project model, input adapter, and match presentation. The host schedules simulation ticks and the simulation fixes contact order, snapshot encoding, and round outcomes. Tests check identical replay after restore, including input and RNG state, combat events, hitstop, and outcome.

Schema 1 and 2 projects load and upgrade to schema 3 on save. Migrations preserve stable IDs and retained extension fields. Legacy attack slots start disabled. Unsupported or ambiguous manifests are protected from overwrite. The sprite settings are optional in schema 3 and default to 100 percent scale and right-facing source art. The manifest and its project-relative assets can move together.

## Windows build reproducibility

Built in two empty Release build directories from the same workspace and verified that all four dependency source checkouts were clean and at their recorded pins. The toolchain was x64 MSYS2 UCRT64 GCC 15.2.0, GNU ld 2.45, CMake 4.2.3, and Ninja 1.13.2. Each executable matched across both clean builds and the existing candidate build.

| Executable | Candidate SHA-256 |
| --- | --- |
| FirstFrameStudio.exe | `48e51b00cdf0213fd7a5e457e64e98b81b845652c969506e3162c19ed268283f` |
| FirstFrameRuntime.exe | `cefd62c090a32c0cf7578ffd01211787dd1ac18a03a7ecc308d2dc7c6616a936` |

Both apps passed a Windows-only PATH smoke test with the matching UCRT64 compiler DLLs beside the executables. The complete compiler DLL set for these builds is `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, and `libwinpthread-1.dll`. This was a local staging check on the development machine. Native Linux, another Windows host, and another compiler were outside the verified build scope.

## Owner decisions

- Confirm the FirstFrame license and intended release assets. The repository currently leaves project licensing undecided. A Windows binary download would include the runtime DLLs and applicable notices.
- Confirm the foundation release version and approve its promotion on `dev` when ready. Rebuild and retest the actual candidate to establish its checksums and test results.
- Review the promoted commit before authorizing a push, a merge to `main`, a tag, or publication. A trial integration of the reviewed candidate with GitHub `main` was clean, retained the Ko-fi link, and excluded `AGENTS.md` from the resulting tree.

See the [draft release notes](foundation-release-notes.md), [build instructions](building.md), [project format](project-format.md), and [determinism guide](determinism.md).
