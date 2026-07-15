#include "bhop_core.h"
#include "events.h"
#include "schema.h"

static bool s_bRegistered = false;
static int s_iRetryThrottle = 0;
static void* s_pGameRules = nullptr;
static bool s_bGameRulesSearched = false;

static const char* s_EventNames[] = {
	"round_start",
	"round_freeze_end",
	"player_hurt",
	"player_spawn",
};

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static int EventSlot(IGameEvent* event, const char* key)
{
	CPlayerSlot slot = event->GetPlayerSlot(key);
	int i = slot.Get();
	return (i >= 0 && i < BHOP_MAXPLAYERS) ? i : -1;
}

static void* FindGameRules()
{
	if (s_bGameRulesSearched)
		return s_pGameRules;
	if (!g_pGameEntitySystem)
		return nullptr;

	s_bGameRulesSearched = true;
	for (int i = 0; i < 512; i++)
	{
		CEntityInstance* pEnt = g_pGameEntitySystem->GetEntityInstance(CEntityIndex(i));
		if (pEnt && !strcmp(pEnt->GetClassname(), "cs_gamerules"))
		{
			s_pGameRules = Schema_Get<void*>(pEnt, "CCSGameRulesProxy", "m_pGameRules");
			break;
		}
	}
	return s_pGameRules;
}

bool IsWarmup()
{
	void* pRules = FindGameRules();
	if (!pRules)
		return false;
	return Schema_Get<bool>(pRules, "CCSGameRules", "m_bWarmupPeriod");
}

static int GetTeam(int iSlot)
{
	CEntityInstance* pController = GetControllerBySlot(iSlot);
	if (!pController)
		return 0;
	return Schema_Get<uint8_t>(pController, "CBaseEntity", "m_iTeamNum");
}

// ---------------------------------------------------------------------------
// listener
// ---------------------------------------------------------------------------

class BhopEventListener : public IGameEventListener2
{
public:
	void FireGameEvent(IGameEvent* event) override
	{
		const char* name = event->GetName();
		CGlobalVars* gv = GetGlobals();
		float now = gv ? gv->curtime : 0.0f;

		if (!strcmp(name, "round_start"))
		{
			// window closes until this round's freeze time is over
			g_flActiveFrom = -1.0f;
			for (int i = 0; i < BHOP_MAXPLAYERS; i++)
				g_Players[i].hurtUntil = 0.0f;
		}
		else if (!strcmp(name, "round_freeze_end"))
		{
			g_flActiveFrom = now + g_Cfg.freezeDelay;
			if (g_Cfg.debug)
				BHOP_Log("freeze end, bhop active at %.1f (now %.1f)", g_flActiveFrom, now);
		}
		else if (!strcmp(name, "player_hurt"))
		{
			// only enemy damage suspends bhop (per spec decision):
			// no attacker (fall/world) and teammate damage do not count
			int victim = EventSlot(event, "userid");
			int attacker = EventSlot(event, "attacker");
			if (victim < 0 || attacker < 0 || attacker == victim)
				return;
			if (GetTeam(attacker) == GetTeam(victim))
				return;

			g_Players[victim].hurtUntil = now + g_Cfg.hurtDelay;
			if (g_Cfg.debug && SlotGranted(victim))
				BHOP_Log("slot %d hurt by enemy, bhop suspended until %.1f", victim, g_Players[victim].hurtUntil);
		}
		else if (!strcmp(name, "player_spawn"))
		{
			int iSlot = EventSlot(event, "userid");
			if (iSlot >= 0)
			{
				g_Players[iSlot].hurtUntil = 0.0f;
				g_Players[iSlot].prevSpeed2d = 0.0f; // pre-death speed is not restorable
			}
		}
	}
};

static BhopEventListener s_Listener;

void Events_TryRegister()
{
	if (s_bRegistered || !g_pGameEventManager)
		return;
	if (s_iRetryThrottle++ % 64 != 0)
		return;

	bool allOk = true;
	for (const char* name : s_EventNames)
	{
		if (g_pGameEventManager->FindListener(&s_Listener, name))
			continue;
		if (!g_pGameEventManager->AddListener(&s_Listener, name, true))
			allOk = false;
	}

	if (allOk)
	{
		s_bRegistered = true;
		BHOP_Log("game events hooked");
	}
}

void Events_Unregister()
{
	if (g_pGameEventManager)
		g_pGameEventManager->RemoveListener(&s_Listener);
	s_bRegistered = false;
}

void Events_OnStartupServer()
{
	s_pGameRules = nullptr;
	s_bGameRulesSearched = false;
	s_bRegistered = false; // listeners survive?, re-add defensively (FindListener guards dupes)
	s_iRetryThrottle = 0;
}
