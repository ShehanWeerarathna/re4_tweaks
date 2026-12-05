# NOTES.md — confirmed facts, addresses and findings

Game: RE4 UHD Steam, `bio4.exe` game version **1.1.0** (as reported in `dinput8.log`).
re4_tweaks finds everything by byte pattern, so raw addresses are rarely needed. Addresses below are only for
x32dbg/CE work and are marked (static) when they are fixed in bio4.exe.

Legend: ✅ confirmed at runtime · 📄 known from re4_tweaks source/SDK (not yet checked by us) · ❓ guess

## Player
- 📄 `PlayerPtr()` -> `cPlayer*` (Leon). Inherits `cCoord`:
  - `pos_94` (Vec x,y,z float) — world position.
  - `ang_A0` (Vec) — rotation; `ang_A0.y` = facing (yaw) in radians. MouseTurning writes this directly to turn Leon.
- 📄 `cPlayer + 0x1D8` = `MOTION_INFO`; `Mot_attr_40 = 4` stops the motion system applying rotation/position (used
  by MouseTurning during turn animations).
- 📄 `cPlayer + 0xFC` = state/routine bytes (e.g. `0x4020300` written when walk->run in pl_R1_Walk).

## Player movement routines (hooked by MouseTurning.cpp, found by pattern)
- 📄 `pl_R1_Walk`, `pl_R1_Run`, `pl_R1_Back` (walk backwards), `pl_R1_Turn` (standing turn left/right),
  `pl_R1_Turn180` (quick turn). These read `Key_btn_on` bits to decide what Leon does.

## Input
- 📄 `Key_btn_on()` — 64-bit mask of game actions held this frame; `Key_btn_trg()` — pressed this frame.
  Bits in `SDK/pad.h` `KEY_BTN`: FORWARD 0x1, BACK 0x2, RIGHT 0x4, LEFT 0x8, KAMAE(aim) 0x10, RUN 0x40,
  FIRE 0x80, 180TURN 0x100 ... These already reflect the player's key bindings.
- 📄 `LastUsedDevice()` 0 keyboard, 1 mouse, 2 XInput, 3 DInput. `isKeyboardMouse()` / `isController()`.
- 📄 `MouseDeltaX/Y` (int32) — raw mouse movement this frame.

## Camera
- 📄 `CamCtrl` (CameraControl*). `CamCtrl->m_camera_38` = CAMERA_POINT {Campos_0, Target_C, Roll, Fovy}
  -> camera yaw can be computed from Target - Campos.
- 📄 The normal follow camera is positioned **relative to Leon's facing**. The horizontal offset is
  `fCameraPosX` (= CameraQuasiFPS::m_direction_ratio_208), driven by `fMousePosX` (mouse free-look, -1..1).
  With CameraImprovements on, `fMousePosX` flips sign at ±1 so the camera can go fully around.
- 📄 MouseTurning TypeA turns Leon by `factor` and adds `factor / 3.0` to `fMousePosX` (with CameraImprovements)
  -> roughly: 1.0 of fMousePosX ≈ 3 rad of camera offset. Useful to keep the camera still while Leon rotates.

## Angle conventions ✅ (confirmed 2026-12-05 with the debug overlay)
- `ang_A0.y` and camera yaw `atan2(target.x - campos.x, target.z - campos.z)` share the same zero and direction.
- Walking forward moves Leon along `(sin(yaw), cos(yaw))` on X/Z (move dir 82° vs facing 77.5°).
- Turning RIGHT makes the yaw go DOWN (77.5° -> 62.1°). So "right of camera" = camYaw - 90°.
- Standing still, normal camera: camera yaw ≈ Leon yaw + ~11-13° (over-the-shoulder offset), fMousePosX ≈ 0.
- With normal tank turning the camera follows Leon (Cam - Leon stayed 11.4° after a right turn).
- Example world coords (village): Leon X -54600, Y -293, Z -17800; camera ~1850 units above/behind.
- Routine bytes at pl+0xFC were `00010000` standing (FC=00 FD=00 FE=01 FF=00).

## Camera offset ✅ (measured from video 2026-12-05, CameraImprovements on)
- `fCameraPosX = -PI * fMousePosX` exactly (ratios 3.14 at several values). fMousePosX -1..+1 = full circle.
- Turning Leon by `step` rad and adding `step / PI` to fMousePosX keeps the camera fixed in the world (checked:
  cam yaw stayed within ~6° while Leon turned 176°).
- If fMousePosX goes past ±1 (our code can push it there) the camera swings wildly -> Leon spun in circles.
  CameraImprovements only flips at exactly ±1.0. Fix: wrap by 2 ourselves and shift fCameraPosX by 2*PI.
- With the camera settled behind Leon, fMousePosX rests around 0.06 (cam - Leon ≈ 0).

## Key-reading routine ("PadRead") — found by static analysis of bio4.exe v1.1.0
- 📄 Key_btn_on = 0xC62F08 (64-bit), Key_btn_trg = 0xC62F10 (static).
- 📄 Function at **0x967360** builds Key_btn_on from keyboard/pad (only writer of 0xC62F08 is at 0x9684A6).
  Plain `ret`, no arguments. Reached through incremental-link stub **0x407509** (`jmp`).
  Called from 0x5AC058 (main loop) and 0x654B80.
- Hook used by ModernControls: pattern `E8 ? ? ? ? 85 F6 74 ? 56 E8 ? ? ? ? 83 C4 04 F6 05` (the call at 0x5AC058),
  redirect the stub to our function, call original, then rewrite the movement bits.
- Static analysis setup: Python venv with capstone + pefile in the session scratchpad (bio4.exe on disk is not
  encrypted; image base 0x400000).

## Open questions
- ❓ Does the PadRead hook run before Leon's movement routine in the same frame? (Feature 1 test will show.)
- ❓ Does `STA_PL_ACTION` get set during normal walking? (Not used as a blocker for now.)
