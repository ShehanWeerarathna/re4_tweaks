// ModernControls.cpp
// Modern third-person keyboard & mouse controls (camera-relative movement, free camera, aim-to-camera).
// Work in progress. See NOTES.md / CLAUDE.md in the repo root.
//
// Confirmed conventions (see NOTES.md):
//  - Leon's facing ang_A0.y and the camera yaw atan2(dX, dZ) share the same zero and direction.
//  - Walking forward moves along (sin(yaw), cos(yaw)) on X/Z.
//  - Turning RIGHT makes the yaw go DOWN.

#include <cmath>
#include <algorithm>
#include "dllmain.h"
#include "Patches.h"
#include "Settings.h"
#include "Game.h"
#include "imgui.h"

namespace
{
	constexpr float kRadToDeg = 57.2957795f;

	// Camera yaw in the same style as ang_A0.y would be if forward = (sin(yaw), cos(yaw)) on the X/Z plane.
	// Whether that assumption is right is exactly what the debug overlay is for.
	float CameraYawFromPoints(const Vec& campos, const Vec& target)
	{
		return std::atan2(target.x - campos.x, target.z - campos.z);
	}

	const char* DeviceName(InputDevices d)
	{
		switch (d)
		{
		case InputDevices::Keyboard: return "Keyboard";
		case InputDevices::Mouse: return "Mouse";
		case InputDevices::XinputController: return "XInput pad";
		case InputDevices::DinputController: return "DInput pad";
		}
		return "?";
	}
}

// ---------------------------------------------------------------------------------------------
// Feature 1: camera-relative movement ("ModernMovement")
// ---------------------------------------------------------------------------------------------
//
// How it works, in plain words:
//  1. Right after the game converts the keyboard into "actions held" (Key_btn_on), we look at
//     forward/back/left/right and work out which world direction the player wants, relative to
//     where the camera is looking.
//  2. We then tell the game "only FORWARD is held", so it plays the normal walk/run animations and
//     never does tank-turning, backpedalling or quick-turns.
//  3. We rotate Leon a little each frame toward the wanted direction, and push the camera's
//     free-look offset the other way by the same amount, so the camera stays still in the world
//     instead of swinging after him.

static uint32_t* pKeyBtnOn = nullptr;   // Key_btn_on, low 32 bits (movement bits live here)
static uint32_t* pKeyBtnTrg = nullptr;  // Key_btn_trg, low 32 bits

static void(__cdecl* PadRead_orig)() = nullptr;

static bool bModernMoveActive = false;    // were we steering Leon last frame?
static float fModernMoveTargetYaw = 0.0f; // the world direction we want Leon to face (debug display)

static constexpr uint32_t kMoveBits = uint32_t(KEY_BTN::KEY_FORWARD) | uint32_t(KEY_BTN::KEY_BACK) |
	uint32_t(KEY_BTN::KEY_LEFT) | uint32_t(KEY_BTN::KEY_RIGHT);

// Is Leon in a situation where normal on-foot walking/running applies?
static bool ModernMovementAllowed(cPlayer* pl)
{
	if (!re4t::cfg->bModernMovement || !pl || !CamCtrl)
		return false;

	// The camera can only go fully around Leon with CameraImprovements, which this feature relies on.
	if (!re4t::cfg->bCameraImprovements)
		return false;

	if (!isKeyboardMouse())
		return false;

	GLOBAL_WK* pG = GlobalPtr();
	if (!pG)
		return false;

	uint32_t* sta = pG->flags_STATUS_0_501C;
	static const Flags_STATUS blockers[] = {
		Flags_STATUS::STA_EVENT, Flags_STATUS::STA_MOVIE_ON, Flags_STATUS::STA_MOVIE2_ON,
		Flags_STATUS::STA_SUB_SCRN, Flags_STATUS::STA_CAM_SHOULDER, Flags_STATUS::STA_SCOPE_CAMERA,
		Flags_STATUS::STA_RIDE_GONDOLA, Flags_STATUS::STA_SUSPEND, Flags_STATUS::STA_PL_SWIM,
		Flags_STATUS::STA_PL_BOAT, Flags_STATUS::STA_PL_LADDER, Flags_STATUS::STA_PL_CATCHED,
	};
	for (auto f : blockers)
		if (FlagIsSet(sta, uint32_t(f)))
			return false;

	// Aiming (gun or knife) keeps the game's own behaviour for now (feature 3 will change this).
	uint32_t on = *pKeyBtnOn;
	if (on & (uint32_t(KEY_BTN::KEY_KAMAE) | uint32_t(KEY_BTN::KEY_KAMAE_KNIFE)))
		return false;

	return true;
}

static void ModernMovement_Update()
{
	cPlayer* pl = PlayerPtr();
	if (!ModernMovementAllowed(pl))
	{
		bModernMoveActive = false;
		return;
	}

	uint32_t on = *pKeyBtnOn;
	float fwd = ((on & uint32_t(KEY_BTN::KEY_FORWARD)) ? 1.0f : 0.0f) - ((on & uint32_t(KEY_BTN::KEY_BACK)) ? 1.0f : 0.0f);
	float right = ((on & uint32_t(KEY_BTN::KEY_RIGHT)) ? 1.0f : 0.0f) - ((on & uint32_t(KEY_BTN::KEY_LEFT)) ? 1.0f : 0.0f);

	if (fwd == 0.0f && right == 0.0f)
	{
		// No direction held (or opposite keys cancel out): make sure the game sees no movement at all.
		*pKeyBtnOn &= ~kMoveBits;
		*pKeyBtnTrg &= ~kMoveBits;
		bModernMoveActive = false;
		return;
	}

	// Wanted world direction = camera direction + key direction.
	// Right turns make the yaw go down, so "right" is a negative offset.
	const CAMERA_POINT& cp = CamCtrl->m_camera_38;
	float camYaw = CameraYawFromPoints(cp.Campos_0, cp.Target_C);
	float targetYaw = camYaw + std::atan2(-right, fwd);
	fModernMoveTargetYaw = targetYaw;

	// Tell the game: only FORWARD is held.
	*pKeyBtnOn = (on & ~kMoveBits) | uint32_t(KEY_BTN::KEY_FORWARD);
	uint32_t trg = *pKeyBtnTrg & ~kMoveBits;
	if (!bModernMoveActive)
		trg |= uint32_t(KEY_BTN::KEY_FORWARD); // "just pressed" on the first frame
	*pKeyBtnTrg = trg;

	// Turn Leon toward the wanted direction, limited to a maximum speed.
	// deltaTime_70 is 1.0 per 30fps frame (0.5 at 60fps), so this is frame-rate independent.
	constexpr float kTurnPerFrame30 = 0.30f; // radians per 1/30 s, about 515 deg/s
	constexpr float kPi = 3.14159265f;
	constexpr float kTwoPi = 6.2831853f;
	float diff = std::remainder(targetYaw - pl->ang_A0.y, kTwoPi);

	// When the wanted direction is (almost) exactly behind Leon, "turn left" and "turn right" are
	// equally short and rounding can flip between them every frame. Keep turning the way we already were.
	static float lastTurnSign = 1.0f;
	if (std::fabs(diff) > (kPi - 0.05f) && bModernMoveActive)
		diff = std::fabs(diff) * lastTurnSign;

	float maxStep = kTurnPerFrame30 * GlobalPtr()->deltaTime_70;
	float step = std::clamp(diff, -maxStep, maxStep);
	if (step != 0.0f)
		lastTurnSign = (step > 0.0f) ? 1.0f : -1.0f;

	pl->ang_A0.y = std::remainder(pl->ang_A0.y + step, kTwoPi);

	// Keep the camera still in the world: the follow camera sits at "Leon's facing + offset",
	// so when Leon turns by +step we move the offset by the matching amount.
	// Measured in game (2026-12-05): fCameraPosX = -PI * fMousePosX, i.e. fMousePosX -1..+1 covers
	// a full circle around Leon (with CameraImprovements on).
	if (fMousePosX && fCameraPosX)
	{
		*fMousePosX += step / kPi;

		// Keep fMousePosX inside -1..+1. Past +1 the camera code misbehaves and the camera swings
		// around, which changes "where the camera looks" and made Leon spin in circles.
		// -1 and +1 are the same spot (directly behind/in front), so wrapping by 2 changes nothing visually.
		// fCameraPosX is moved by a full turn too, so the camera doesn't sweep the long way around.
		if (*fMousePosX > 1.0f)
		{
			*fMousePosX -= 2.0f;
			*fCameraPosX += kTwoPi;
		}
		else if (*fMousePosX < -1.0f)
		{
			*fMousePosX += 2.0f;
			*fCameraPosX -= kTwoPi;
		}
	}

	bModernMoveActive = true;
}

// Runs once per game frame, right after the game reads the keyboard/pad.
static void __cdecl PadRead_hook()
{
	PadRead_orig();
	ModernMovement_Update();
}

bool ModernMovement_IsActive()
{
	return re4t::cfg->bModernMovement && isKeyboardMouse();
}

void re4t::init::ModernControls()
{
	// Key_btn_on / Key_btn_trg addresses (same patterns as Game.cpp)
	auto pattern = hook::pattern("A1 ? ? ? ? 33 C9 83 E0 ? 83 3D");
	pKeyBtnOn = *pattern.count(1).get(0).get<uint32_t*>(1);

	pattern = hook::pattern("A1 ? ? ? ? 25 ? ? ? ? 0B C1 74 ? 88 0D");
	pKeyBtnTrg = *pattern.count(1).get(0).get<uint32_t*>(1);

	// The main loop calls the routine that converts keyboard/pad state into Key_btn_on.
	// That call goes through a small "jump stub"; we redirect the stub to our hook, which calls
	// the original and then applies our changes. (Function at 0x967360 in v1.1.0, stub 0x407509.)
	pattern = hook::pattern("E8 ? ? ? ? 85 F6 74 ? 56 E8 ? ? ? ? 83 C4 04 F6 05");
	auto padReadThunk = injector::GetBranchDestination(pattern.count(1).get(0).get<uint8_t>(0));
	ReadCall(padReadThunk.as_int(), PadRead_orig);
	InjectHook(padReadThunk.as_int(), PadRead_hook, HookType::Jump);

	spd::log()->info("{} -> ModernControls hooks installed (ModernMovement {})", __FUNCTION__,
		re4t::cfg->bModernMovement ? "enabled" : "disabled");
}

// Called every rendered frame from EndSceneHook. Only reads game memory, never writes.
void ModernControls_DrawDebug()
{
	if (!re4t::cfg->bShowModernControlsDebug)
		return;

	ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.6f);
	ImGui::Begin("Modern controls debug", nullptr,
		ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);

	cPlayer* pl = PlayerPtr();
	if (!pl)
	{
		ImGui::TextUnformatted("No player loaded.");
		ImGui::End();
		return;
	}

	const float plYaw = pl->ang_A0.y;
	ImGui::Text("Leon pos   X %9.1f  Y %9.1f  Z %9.1f", pl->pos_94.x, pl->pos_94.y, pl->pos_94.z);
	ImGui::Text("Leon yaw   %7.3f rad  (%7.1f deg)", plYaw, plYaw * kRadToDeg);

	// Movement since last frame, as an angle. Tells us which direction Leon is really moving.
	static Vec lastPos = { 0, 0, 0 };
	static float moveYaw = 0.0f;
	float dx = pl->pos_94.x - lastPos.x;
	float dz = pl->pos_94.z - lastPos.z;
	if ((dx * dx + dz * dz) > 0.01f && (dx * dx + dz * dz) < 10000.0f)
		moveYaw = std::atan2(dx, dz);
	lastPos = pl->pos_94;
	ImGui::Text("Move dir   %7.1f deg  (atan2(dX, dZ) of last step)", moveYaw * kRadToDeg);

	if (CamCtrl)
	{
		const CAMERA_POINT& cp = CamCtrl->m_camera_38;
		float camYaw = CameraYawFromPoints(cp.Campos_0, cp.Target_C);
		ImGui::Separator();
		ImGui::Text("Cam pos    X %9.1f  Y %9.1f  Z %9.1f", cp.Campos_0.x, cp.Campos_0.y, cp.Campos_0.z);
		ImGui::Text("Cam yaw    %7.1f deg  (atan2(dX, dZ) of target - pos)", camYaw * kRadToDeg);

		float diff = std::remainder(camYaw - plYaw, 6.2831853f);
		ImGui::Text("Cam - Leon %7.1f deg", diff * kRadToDeg);
	}

	ImGui::Separator();
	if (fMousePosX && fCameraPosX)
		ImGui::Text("fMousePosX %6.3f   fCameraPosX %6.3f", *fMousePosX, *fCameraPosX);

	uint64_t keys = Key_btn_on();
	auto on = [keys](KEY_BTN b) { return (keys & (uint64_t)b) ? "X" : "."; };
	ImGui::Text("Keys  Fwd[%s] Back[%s] Left[%s] Right[%s] Run[%s] Aim[%s]",
		on(KEY_BTN::KEY_FORWARD), on(KEY_BTN::KEY_BACK), on(KEY_BTN::KEY_LEFT), on(KEY_BTN::KEY_RIGHT),
		on(KEY_BTN::KEY_RUN), on(KEY_BTN::KEY_KAMAE));
	ImGui::Text("ModernMovement %s  active %s  target %6.1f deg", re4t::cfg->bModernMovement ? "ON" : "off",
		bModernMoveActive ? "yes" : "no", fModernMoveTargetYaw * kRadToDeg);
	ImGui::Text("Device %s   Routine bytes (pl+0xFC) %08X", DeviceName(LastUsedDevice()), *(uint32_t*)((uint8_t*)pl + 0xFC));

	ImGui::End();
}
