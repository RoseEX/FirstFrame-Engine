# Building FirstFrame

Use CMake 3.25 or newer, Ninja, Git, and a C++20 toolchain. On Windows, run from a Visual Studio Developer PowerShell for MSVC or put the MSYS2 UCRT64 toolchain on PATH. The first configure fetches the source dependencies.

```powershell
cmake --preset desktop
cmake --build --preset desktop
ctest --preset desktop
```

Launch `build/desktop/bin/FirstFrameStudio.exe` and `build/desktop/bin/FirstFrameRuntime.exe` on Windows. The desktop CTest suite includes a one-frame window and renderer smoke test for each application. Run it in an interactive desktop session.

The headless preset builds the platform-independent targets and tests without SDL or Dear ImGui. It works with the same commands using the `headless` preset on Windows or Linux. The desktop preset also exercises remapping with a virtual SDL gamepad. Studio uses PNG loading built into the pinned SDL release.

| Dependency | Pinned release | License |
| --- | --- | --- |
| [SDL](https://github.com/libsdl-org/SDL/tree/release-3.4.20) | 3.4.20 | zlib |
| [Dear ImGui](https://github.com/ocornut/imgui/tree/v1.92.8-docking) | 1.92.8-docking | MIT |
| [JSON for Modern C++](https://github.com/nlohmann/json/tree/v3.12.0) | 3.12.0 | MIT |
| [Catch2](https://github.com/catchorg/Catch2/tree/v3.15.0) | 3.15.0 | Boost Software License 1.0 |

CMake pins each dependency to its upstream commit. MinGW-built executables may need the matching UCRT64 compiler runtime DLLs on PATH.
