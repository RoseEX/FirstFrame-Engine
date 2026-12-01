# Building FirstFrame

Use CMake 3.25 or newer, Ninja, Git, and a C++20 toolchain. Lua-enabled builds also need a C compiler. On Windows, run from a Visual Studio Developer PowerShell for MSVC or put the MSYS2 UCRT64 toolchain on PATH. The first configure fetches the source dependencies.

```powershell
cmake --preset desktop
cmake --build --preset desktop
ctest --preset desktop
```

### Windows release-mode verification

From the same toolchain shell, use the Windows-only Release preset.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release
```

The executables are under `build/windows-release/bin`. For a repeat build in the same workspace, use a second empty build directory and the same compiler, linker, CMake, Ninja, and pinned dependency source checkouts. Point both configurations at the same checkouts with CMake's `FETCHCONTENT_SOURCE_DIR_<NAME>` overrides if comparing binary hashes. Compare each executable with `cmake -E sha256sum`. MinGW Release links omit the PE link timestamp.

Launch `build/desktop/bin/FirstFrameStudio.exe` and `build/desktop/bin/FirstFrameRuntime.exe` on Windows. The desktop CTest suite includes a one-frame window and renderer smoke test for each application. Run it in an interactive desktop session.

Play the example in Runtime from the repository root.

```powershell
& .\build\desktop\bin\FirstFrameRuntime.exe .\examples\rooftop-relay\rooftop-relay.ffproject
```

Runtime also accepts a dropped manifest and optional 1-based `--p1`, `--p2`, and `--stage` selections. The example's project directory includes its PNGs. For a fresh editable copy, use Studio's **Create demonstration** button or run Studio with `--create-demo PATH.ffproject` in an existing folder.

The headless preset builds the platform-independent targets and tests without SDL or Dear ImGui. It works with the same commands using the `headless` preset on Windows or Linux. The desktop preset also exercises remapping with a virtual SDL gamepad. Studio uses PNG loading built into the pinned SDL release.

Lua gameplay scripting is enabled by default. Configure with `-DFIRSTFRAME_ENABLE_LUA=OFF` to omit the dependency. Both configurations open schema 6 projects and preserve script source. The build without Lua reports enabled scripts as unavailable and uses the project's native gameplay definitions.

| Dependency | Pinned release | License |
| --- | --- | --- |
| [SDL](https://github.com/libsdl-org/SDL/tree/release-3.4.20) | 3.4.20 | zlib |
| [Dear ImGui](https://github.com/ocornut/imgui/tree/v1.92.8-docking) | 1.92.8-docking | MIT |
| [JSON for Modern C++](https://github.com/nlohmann/json/tree/v3.12.0) | 3.12.0 | MIT |
| [Catch2](https://github.com/catchorg/Catch2/tree/v3.15.0) | 3.15.0 | Boost Software License 1.0 |
| [Lua](https://www.lua.org/ftp/) | 5.4.9 | MIT |

CMake pins dependencies to upstream commits or release checksums. MinGW-built executables may need the matching UCRT64 compiler runtime DLLs on PATH.
