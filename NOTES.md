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

## Open questions (to confirm at runtime)
- ❓ Direction convention of `ang_A0.y`: is "forward" = (sin(y), cos(y)) in x/z? Which way is positive?
- ❓ Does `cSceSys::scheduler` run after the game reads input and before Leon's movement routine each frame?
