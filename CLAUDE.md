# CLAUDE.md — Modern KB+M controls fork of re4_tweaks

## Project goal
Add modern third-person keyboard & mouse controls to Resident Evil 4 UHD (Steam 2014, game version 1.1.0, 32-bit)
on top of re4_tweaks (loaded as `dinput8.dll` from the game's `Bin32` folder). Controller behaviour must not change.

Features (each one a separate ini + F1-menu toggle, **off by default**, must not break existing re4_tweaks features):
1. Camera-relative WASD movement, Leon smoothly turns to face movement direction (no tank controls).
2. Free mouse camera orbiting Leon while walking/running, independent of his facing.
3. Hold right mouse: Leon snaps to camera direction and aims there (keep "Modern" mouse aiming).
4. EXPERIMENTAL, last: walk slowly while aiming.

## Working rules (from the owner, Chamith)
- Claude can't see/run the game. Chamith is the eyes: ask for **one runtime finding at a time**, with exact
  Cheat Engine / x32dbg steps (or a value to read from our own debug panel).
- **Never modify bio4.exe.** All changes go through the DLL's hooks.
- Small steps: change -> build -> Chamith tests -> fix. Commit after each step that works.
- Explain changes in plain language (owner is not an experienced C++/RE dev).
- Keep NOTES.md (addresses, offsets, functions, findings) and this file (context, build, current phase) up to date.
- Git: work on branch `claude/project-thread-5odpmy`, push there.

## Machine paths
- Repo: `E:\Projects\mods\re4_tweaks`
- Game: `D:\SteamLibrary\steamapps\common\Resident Evil 4\Bin32` (bio4.exe lives here)
- Backup of the re4_tweaks build that was installed before we started (v1.9.1, 2023):
  `...\Bin32\_re4t_backup_2023\` (dinput8.dll, dinput8.ini, re4_tweaks folder). To roll back, copy those back.
- x64dbg: `C:\tools\x64dbg` (use x32dbg for this 32-bit game). Cheat Engine installed. Ghidra + JDK installed.
- Visual Studio Community **2026** (v18, toolset v145, MSVC 14.52) — this is what the project file asks for.

## Build
Submodules are already checked out. From the repo root (PowerShell):
```
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" re4_tweaks.sln /p:Configuration=Release /p:PostBuildEventUseInBuild=false /m /v:minimal /nologo
```
Output: `Release\dinput8.dll` (+ `dinput8.pdb`). `PostBuildEventUseInBuild=false` skips the project's own
copy step (which needs a `BIO4_BIN` env var). Install by copying `dinput8.dll` and `dinput8.pdb` to Bin32.
Do not overwrite the user's `dinput8.ini` after the first install unless new settings require it.
(Platform is Win32 inside the solution; do not pass `/p:Platform=x86`, the solution rejects it.)

## Code map (where things are)
- `dllmain/dllmain.cpp` — entry; calls every `re4t::init::Xxx()` once the exe is unpacked.
- Hooking style: `hook::pattern("byte pattern")` finds code in bio4.exe; `injector::MakeInline<Struct>(start, end)`
  replaces the bytes start..end with a call to `Struct::operator()(reg_pack& regs)` (the struct must redo the
  replaced instructions). `InjectHook(addr, fn, HookType::Call/Jump)` redirects calls. `ReadCall` saves the original.
- `dllmain/Settings.h/.cpp` — ini keys (`re4t::cfg->bXxx`), read/write. `cfgMenu.cpp` — the F1 ImGui menu.
- `dllmain/Game.cpp/.h` — helpers: `PlayerPtr()`, `GlobalPtr()`, `Key_btn_on()`, `isKeyboardMouse()`,
  `CamCtrl`, `cSceSys__scheduler_Hook` (runs once per game frame on the main thread).
- `dllmain/MouseTurning.cpp` — mouse turns Leon (TypeA: Leon follows camera, TypeB: mouse rotates Leon directly).
- `dllmain/CameraTweaks.cpp` — "CameraImprovements": mouse free-look with full 360° range, aiming fixes.
- `dllmain/KeyboardMouseTweaks.cpp` — sprint toggle, raw mouse deltas, misc KB/M fixes.
- `dllmain/SDK/*.h` — reverse-engineered game structs (cPlayer, CameraControl, KEY_BTN, JOY...).

## Current phase
- [x] Step 1: repo explored, summary given.
- [x] Step 2: unmodified build compiled with VS2026 and installed to Bin32 (old build backed up). Game runs.
- [x] Step 3: Feature 1 (camera-relative movement) — "mostly ok and playable" (Chamith, 2026-12-05).
  - [x] 3A: debug overlay (`dllmain/ModernControls.cpp`, ini `[MOUSE] ShowModernControlsDebug`, F1 > Mouse tab)
        showing Leon yaw, movement direction, camera yaw, keys. Done, conventions confirmed (see NOTES.md).
  - [x] 3B: option `[MOUSE] ModernMovement` (off by default): rewrite WASD to "forward only" + rotate Leon toward
        camera-relative direction + compensate camera offset so it stays put. KB/M only, normal walk/run states only.
  - Fixed: Leon spun in circles after ~180° turns (fMousePosX went past ±1; now wrapped, see NOTES.md).
  - Requires CameraImprovements = true.
- [ ] Step 4 (Chamith's request): camera view distance option. Then features 2-4.
