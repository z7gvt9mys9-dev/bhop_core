#include "bhop_core.h"
#include "movement.h"
#include "events.h"
#include "schema.h"

#include <cmath>
#include <const.h>
#include <inetchannel.h>
#include <mathlib/vector.h>
#include <networksystem/inetworkserializer.h>
#include <networksystem/netmessage.h>

#include "networkbasetypes.pb.h"

// game/shared/in_buttons.h is not in the SDK public tree; these bits are stable
static constexpr uint64_t BUTTON_JUMP = 1ull << 1;
static constexpr uint64_t BUTTON_MOVELEFT = 1ull << 9;  // A
static constexpr uint64_t BUTTON_MOVERIGHT = 1ull << 10; // D

bool Movement_WindowOpen(float now)
{
	if (g_flActiveFrom < 0.0f || now < g_flActiveFrom)
		return false;
	if (g_Cfg.blockWarmup && IsWarmup())
		return false;
	return true;
}

static CEntityInstance* GetPawn(int iSlot)
{
	CEntityInstance* pController = GetControllerBySlot(iSlot);
	if (!pController || !g_pGameEntitySystem)
		return nullptr;
	CEntityHandle hPawn = Schema_Get<CEntityHandle>(pController, "CBasePlayerController", "m_hPawn");
	return g_pGameEntitySystem->GetEntityInstance(hPawn);
}

static uint64_t ReadButtons(void* pMoveServices)
{
	int32_t offButtons = Schema_GetOffset("CPlayer_MovementServices", "m_nButtons");
	int32_t offStates = Schema_GetOffset("CInButtonState", "m_pButtonStates");
	if (offButtons < 0 || offStates < 0)
		return 0;
	return *reinterpret_cast<uint64_t*>(reinterpret_cast<uintptr_t>(pMoveServices) + offButtons + offStates);
}

void Movement_SendAutobhopCvar(int iSlot, bool bOn)
{
	if (!g_pNetworkMessages || !g_pGameEventSystem || iSlot < 0 || iSlot >= BHOP_MAXPLAYERS)
		return;

	INetworkMessageInternal* pMsg = g_pNetworkMessages->FindNetworkMessagePartial("SetConVar");
	if (!pMsg)
		return;

	auto* data = pMsg->AllocateMessage()->ToPB<CNETMsg_SetConVar>();
	auto* cvar = data->mutable_convars()->add_cvars();
	cvar->set_name("sv_autobunnyhopping");
	cvar->set_value(bOn ? "1" : "0");

	uint64 clients = 1ull << iSlot;
	g_pGameEventSystem->PostEventAbstract(CSplitScreenSlot(-1), false, BHOP_MAXPLAYERS, &clients,
		pMsg, data, 0, NetChannelBufType_t::BUF_RELIABLE);

	delete data;

	g_Players[iSlot].cvarState = bOn ? 1 : 0;
	if (g_Cfg.debug)
		BHOP_Log("slot %d: client sv_autobunnyhopping -> %d", iSlot, bOn ? 1 : 0);
}

void Movement_OnGameFrame()
{
	if (!g_GrantMask || !g_pGameEntitySystem)
		return;

	CGlobalVars* gv = GetGlobals();
	if (!gv)
		return;
	float now = gv->curtime;

	bool windowOpen = Movement_WindowOpen(now);

	for (int i = 0; i < BHOP_MAXPLAYERS; i++)
	{
		if (!SlotGranted(i))
			continue;

		bool bActive = windowOpen && now >= g_Players[i].hurtUntil;

		// Keep the client's prediction in sync with what the server will do:
		// while bhop is active for this player, their client runs
		// sv_autobunnyhopping 1 and predicts the auto-jump itself — that is
		// what removes the land-stop-then-push artifact on real-world ping.
		int8_t wantCvar = (g_Cfg.clientPredict && bActive) ? 1 : 0;
		if (g_Players[i].steam64 && g_Players[i].cvarState != wantCvar)
			Movement_SendAutobhopCvar(i, wantCvar == 1);

		if (!bActive)
			continue;

		CEntityInstance* pPawn = GetPawn(i);
		if (!pPawn)
			continue;
		if (Schema_Get<int32_t>(pPawn, "CBaseEntity", "m_iHealth") <= 0)
			continue;

		uint8_t moveType = Schema_Get<uint8_t>(pPawn, "CBaseEntity", "m_MoveType");
		if (moveType != MOVETYPE_WALK)
			continue; // ladder / noclip / observer / dead

		void* pMoveServices = Schema_Get<void*>(pPawn, "CBasePlayerPawn", "m_pMovementServices");
		if (!pMoveServices)
			continue;

		bool bOnGround = (Schema_Get<uint32_t>(pPawn, "CBaseEntity", "m_fFlags") & FL_ONGROUND) != 0;

		// No landing/jump slowdown while bhop is granted. Stamina is a predicted
		// field: the write must be chain-networked, otherwise the client keeps
		// predicting the slowdown the server no longer applies (= visible jitter)
		Schema_SetChainNetworked<float>(pMoveServices, "CCSPlayer_MovementServices", "m_flStamina", 0.0f);

		Vector vel = Schema_Get<Vector>(pPawn, "CBaseEntity", "m_vecAbsVelocity");
		float speed2d = sqrtf(vel.x * vel.x + vel.y * vel.y);
		// speed of the previous (airborne) tick — before this tick's friction
		float prevSpeed = g_Players[i].prevSpeed2d;

		// Horizontal speed cap, applied only while on the ground (the landing
		// tick, in practice). Trimming every airborne tick is not predicted by
		// the client and rubber-bands the whole flight.
		if (bOnGround && speed2d > g_Cfg.maxSpeed)
		{
			float k = g_Cfg.maxSpeed / speed2d;
			vel.x *= k;
			vel.y *= k;
			speed2d = g_Cfg.maxSpeed;
			Schema_Set<Vector>(pPawn, "CBaseEntity", "m_vecAbsVelocity", vel);
		}

		g_Players[i].prevSpeed2d = speed2d;

		uint64_t buttons = ReadButtons(pMoveServices);

		if (!(buttons & BUTTON_JUMP))
			continue;

		if (Schema_Get<float>(pPawn, "CBaseEntity", "m_flWaterLevel") >= 0.5f)
			continue;

		if (g_Cfg.mode == 2)
		{
			// Engine-native autobhop path; dead in current subtick CS2, kept in
			// case Valve bring it back
			Schema_SetChainNetworked<bool>(pMoveServices, "CCSPlayer_MovementServices", "m_bOldJumpPressed", false);
		}
		else if (bOnGround)
		{
			// The landing happened inside this tick's move, so one tick of
			// ground friction has already been applied — restore the horizontal
			// speed the client's prediction kept (it jumped in-move, no friction).
			// The 1.15 guard caps the boost to roughly one tick worth of
			// friction, so a stale prevSpeed can never catapult anyone.
			float target = fminf(prevSpeed, g_Cfg.maxSpeed);
			target = fminf(target, speed2d * 1.15f);
			if (speed2d > 1.0f && target > speed2d)
			{
				float k = target / speed2d;
				vel.x *= k;
				vel.y *= k;
				g_Players[i].prevSpeed2d = target;
			}

			// Pisex-style launch straight from the ground; the engine jump code
			// (and its 1.1x speed clamp) never runs
			vel.z = g_Cfg.jumpVelocity;
			Schema_Set<Vector>(pPawn, "CBaseEntity", "m_vecAbsVelocity", vel);
		}
	}
}
