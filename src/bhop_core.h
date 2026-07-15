#pragma once

#include <ISmmPlugin.h>
#include <tier0/dbg.h>
#include <tier1/strtools.h>
#include <eiface.h>
#include <edict.h> // CGlobalVars (we read curtime)
#include <iserver.h>
#include <igameevents.h>
#include <igameeventsystem.h>
#include <icvar.h>
#include <entity2/entitysystem.h>
#include <networksystem/inetworkmessages.h>

#include <cstdint>

#define BHOP_MAXPLAYERS 64

class BhopPlugin final : public ISmmPlugin, public IMetamodListener
{
public:
	bool Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late) override;
	bool Unload(char* error, size_t maxlen) override;
	void AllPluginsLoaded() override;

	const char* GetAuthor() override		{ return "bhop_core"; }
	const char* GetName() override			{ return "[BHOP] Core"; }
	const char* GetDescription() override	{ return "VIP bunnyhop (standalone)"; }
	const char* GetURL() override			{ return ""; }
	const char* GetLicense() override		{ return "GPL"; }
	const char* GetVersion() override		{ return "1.0.0"; }
	const char* GetDate() override			{ return __DATE__; }
	const char* GetLogTag() override		{ return "BHOP"; }

public: // hooks
	void Hook_GameFrame(bool simulating, bool bFirstTick, bool bLastTick);
	void Hook_ClientPutInServer(CPlayerSlot slot, char const* pszName, int type, uint64 xuid);
	void Hook_ClientDisconnect(CPlayerSlot slot, ENetworkDisconnectionReason reason, const char* pszName, uint64 xuid, const char* pszNetworkID);
	void Hook_StartupServer(const GameSessionConfiguration_t& config, ISource2WorldSession*, const char*);
	int  Hook_LoadEventsFromFile(const char* filename, bool bSearchAll);
	void Hook_EntitySystemSpawn(int nCount, const EntitySpawnInfo_t* pInfo);
};

// ---------------------------------------------------------------------------
// Settings (tuning only — no per-user settings, none of this is stored in DB)
// ---------------------------------------------------------------------------

struct BhopSettings
{
	int   mode;          // 1 = velocity boost (Pisex-like), 2 = engine autobhop
	float jumpVelocity;  // vertical boost for mode 1
	float maxSpeed;      // horizontal speed cap while bhop is granted
	float freezeDelay;   // seconds after round_freeze_end before bhop turns on
	float hurtDelay;     // seconds bhop is suspended after taking enemy damage
	bool  blockWarmup;   // bhop disabled during warmup
	bool  clientPredict; // push sv_autobunnyhopping to the client so its
	                     // prediction auto-jumps too (smooth hops on real ping)
	bool  debug;
};

// ---------------------------------------------------------------------------
// Per-player state
// ---------------------------------------------------------------------------

struct BhopPlayer
{
	uint64_t steam64 = 0;   // 0 = free slot / bot
	float hurtUntil = 0.0f; // curtime until which bhop is suspended
	// horizontal speed on the previous tick; the landing tick eats one tick of
	// ground friction, this lets the launch restore it
	float prevSpeed2d = 0.0f;
	// last sv_autobunnyhopping value pushed to this client: -1 unknown, 0/1 sent
	int8_t cvarState = -1;

	void Reset() { *this = BhopPlayer(); }
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------

extern BhopPlugin g_BhopPlugin;

extern IVEngineServer2* g_pEngine;
extern ISource2Server* g_pServer;
extern IServerGameClients* g_pGameClients;
extern IGameEventManager2* g_pGameEventManager;
extern INetworkServerService* g_pNetServerService;
extern CGameEntitySystem* g_pGameEntitySystem;
extern IGameEventSystem* g_pGameEventSystem;
extern INetworkMessages* g_pNetworkMessages;

extern BhopSettings g_Cfg;
extern BhopPlayer g_Players[BHOP_MAXPLAYERS];

// who has bhop granted via `vip_bhop <steamid64> 1` (the ТЗ flag bitmask)
extern uint64_t g_GrantMask;

// curtime when bhop becomes active this round; <0 while the window is closed
// (before round_freeze_end, or a fresh map/round)
extern float g_flActiveFrom;

inline CGlobalVars* GetGlobals()
{
	return g_pEngine ? g_pEngine->GetServerGlobals() : nullptr;
}

inline bool SlotGranted(int iSlot)
{
	return (g_GrantMask >> iSlot) & 1;
}

// entity index for player slot N is N+1
CEntityInstance* GetControllerBySlot(int iSlot);
int FindSlotBySteam64(uint64_t steam64);

void BHOP_Log(const char* fmt, ...);
