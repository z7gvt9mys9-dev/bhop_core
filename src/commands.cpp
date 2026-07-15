#include "bhop_core.h"
#include "commands.h"
#include "config.h"
#include "events.h"
#include "movement.h"

#include <convar.h>

// ---------------------------------------------------------------------------
// server console commands (integration surface for the C# VIP plugin)
// ---------------------------------------------------------------------------

CON_COMMAND_F(vip_bhop, "vip_bhop <steamid64> <1|0> — grant/revoke bhop", FCVAR_GAMEDLL)
{
	if (args.ArgC() < 3)
	{
		Msg("Usage: vip_bhop <steamid64> <1|0>\n");
		return;
	}

	uint64_t steam64 = strtoull(args[1], nullptr, 10);
	int enable = atoi(args[2]);

	if (!steam64)
	{
		Msg("[BHOP] invalid steamid64: %s\n", args[1]);
		return;
	}

	int iSlot = FindSlotBySteam64(steam64);
	if (iSlot < 0)
	{
		Msg("[BHOP] player %llu is not online\n", (unsigned long long)steam64);
		return;
	}

	if (enable)
		g_GrantMask |= 1ull << iSlot;
	else
	{
		g_GrantMask &= ~(1ull << iSlot);
		g_Players[iSlot].hurtUntil = 0.0f;

		// stop the client predicting auto-jumps the server won't confirm
		if (g_Players[iSlot].cvarState == 1)
			Movement_SendAutobhopCvar(iSlot, false);
	}

	Msg("[BHOP] %llu (slot %d): bhop %s\n",
		(unsigned long long)steam64, iSlot, enable ? "granted" : "revoked");
}

CON_COMMAND_F(bhop_reload, "Reload bhop_core config", FCVAR_GAMEDLL)
{
	LoadBhopConfig();
}

CON_COMMAND_F(bhop_status, "bhop_core status", FCVAR_GAMEDLL)
{
	CGlobalVars* gv = GetGlobals();
	float now = gv ? gv->curtime : 0.0f;

	Msg("[BHOP] mode=%d jump_vel=%.0f max_speed=%.0f freeze_delay=%.1f hurt_delay=%.1f block_warmup=%d\n",
		g_Cfg.mode, g_Cfg.jumpVelocity, g_Cfg.maxSpeed, g_Cfg.freezeDelay, g_Cfg.hurtDelay, g_Cfg.blockWarmup);
	Msg("[BHOP] now=%.1f active_from=%.1f warmup=%d window_open=%d grant_mask=0x%llx\n",
		now, g_flActiveFrom, IsWarmup(), Movement_WindowOpen(now), (unsigned long long)g_GrantMask);

	for (int i = 0; i < BHOP_MAXPLAYERS; i++)
	{
		if (!g_Players[i].steam64 && !SlotGranted(i))
			continue;
		Msg("[BHOP]   slot %2d: steam64=%llu granted=%d hurt_until=%.1f\n",
			i, (unsigned long long)g_Players[i].steam64, SlotGranted(i), g_Players[i].hurtUntil);
	}
}
