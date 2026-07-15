#include "bhop_core.h"

#include <convar.h>
#include <interfaces/interfaces.h>
#include <schemasystem/schemasystem.h>

#include "commands.h"
#include "config.h"
#include "events.h"
#include "movement.h"
#include "vtable_finder.h"

BhopPlugin g_BhopPlugin;
PLUGIN_EXPOSE(BhopPlugin, g_BhopPlugin);

IVEngineServer2* g_pEngine = nullptr;
ISource2Server* g_pServer = nullptr;
IServerGameClients* g_pGameClients = nullptr;
IGameEventManager2* g_pGameEventManager = nullptr;
INetworkServerService* g_pNetServerService = nullptr;
CGameEntitySystem* g_pGameEntitySystem = nullptr;
IGameEventSystem* g_pGameEventSystem = nullptr;
// g_pNetworkMessages is defined by the SDK's interfaces library

// SDK code (entity2) links against this free function
CGameEntitySystem* GameEntitySystem()
{
	return g_pGameEntitySystem;
}

BhopSettings g_Cfg;
BhopPlayer g_Players[BHOP_MAXPLAYERS];
uint64_t g_GrantMask = 0;
float g_flActiveFrom = -1.0f;

static int g_iEventMgrHookId = 0;
static int g_iEntSysHookId = 0;

#ifdef _WIN32
#define SERVER_LIB "server.dll"
#else
#define SERVER_LIB "/libserver.so"
#endif

// engine passes this by reference only; sourcehook needs a complete type
class GameSessionConfiguration_t
{
};

SH_DECL_HOOK3_void(IServerGameDLL, GameFrame, SH_NOATTRIB, 0, bool, bool, bool);
SH_DECL_HOOK4_void(IServerGameClients, ClientPutInServer, SH_NOATTRIB, 0, CPlayerSlot, char const*, int, uint64);
SH_DECL_HOOK5_void(IServerGameClients, ClientDisconnect, SH_NOATTRIB, 0, CPlayerSlot, ENetworkDisconnectionReason, const char*, uint64, const char*);
SH_DECL_HOOK3_void(INetworkServerService, StartupServer, SH_NOATTRIB, 0, const GameSessionConfiguration_t&, ISource2WorldSession*, const char*);
SH_DECL_HOOK2(IGameEventManager2, LoadEventsFromFile, SH_NOATTRIB, 0, int, const char*, bool);
SH_DECL_HOOK2_void(CEntitySystem, Spawn, SH_NOATTRIB, 0, int, const EntitySpawnInfo_t*);

void BHOP_Log(const char* fmt, ...)
{
	char buf[512];
	va_list va;
	va_start(va, fmt);
	V_vsnprintf(buf, sizeof(buf), fmt, va);
	va_end(va);
	ConColorMsg(Color(120, 180, 255, 255), "[BHOP] %s\n", buf);
}

CEntityInstance* GetControllerBySlot(int iSlot)
{
	if (!g_pGameEntitySystem || iSlot < 0 || iSlot >= BHOP_MAXPLAYERS)
		return nullptr;
	return g_pGameEntitySystem->GetEntityInstance(CEntityIndex(iSlot + 1));
}

int FindSlotBySteam64(uint64_t steam64)
{
	for (int i = 0; i < BHOP_MAXPLAYERS; i++)
	{
		if (g_Players[i].steam64 == steam64)
			return i;
	}
	return -1;
}

// ---------------------------------------------------------------------------
// Plugin
// ---------------------------------------------------------------------------

bool BhopPlugin::Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late)
{
	PLUGIN_SAVEVARS();

	GET_V_IFACE_CURRENT(GetEngineFactory, g_pCVar, ICvar, CVAR_INTERFACE_VERSION);
	GET_V_IFACE_ANY(GetEngineFactory, g_pSchemaSystem, ISchemaSystem, SCHEMASYSTEM_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetFileSystemFactory, g_pFullFileSystem, IFileSystem, FILESYSTEM_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetEngineFactory, g_pEngine, IVEngineServer2, SOURCE2ENGINETOSERVER_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetServerFactory, g_pServer, ISource2Server, SOURCE2SERVER_INTERFACE_VERSION);
	GET_V_IFACE_ANY(GetServerFactory, g_pGameClients, IServerGameClients, SOURCE2GAMECLIENTS_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetEngineFactory, g_pNetServerService, INetworkServerService, NETWORKSERVERSERVICE_INTERFACE_VERSION);
	GET_V_IFACE_ANY(GetEngineFactory, g_pGameEventSystem, IGameEventSystem, GAMEEVENTSYSTEM_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetEngineFactory, g_pNetworkMessages, INetworkMessages, NETWORKMESSAGES_INTERFACE_VERSION);

	g_SMAPI->AddListener(this, this);

	SH_ADD_HOOK(IServerGameDLL, GameFrame, g_pServer, SH_MEMBER(this, &BhopPlugin::Hook_GameFrame), true);
	SH_ADD_HOOK(IServerGameClients, ClientPutInServer, g_pGameClients, SH_MEMBER(this, &BhopPlugin::Hook_ClientPutInServer), true);
	SH_ADD_HOOK(IServerGameClients, ClientDisconnect, g_pGameClients, SH_MEMBER(this, &BhopPlugin::Hook_ClientDisconnect), true);
	SH_ADD_HOOK(INetworkServerService, StartupServer, g_pNetServerService, SH_MEMBER(this, &BhopPlugin::Hook_StartupServer), true);

	// Capture engine singletons without per-update signatures: hook a virtual
	// through the vtable found by RTTI and grab `this` on the first call.
	if (void* pEventMgrVtbl = FindVirtualTable(SERVER_LIB, "CGameEventManager"))
	{
		g_iEventMgrHookId = SH_ADD_DVPHOOK(IGameEventManager2, LoadEventsFromFile,
			reinterpret_cast<IGameEventManager2*>(pEventMgrVtbl),
			SH_MEMBER(this, &BhopPlugin::Hook_LoadEventsFromFile), false);
	}
	else
	{
		V_strncpy(error, "Failed to locate CGameEventManager vtable", maxlen);
		return false;
	}

	if (void* pEntSysVtbl = FindVirtualTable(SERVER_LIB, "CGameEntitySystem"))
	{
		g_iEntSysHookId = SH_ADD_DVPHOOK(CEntitySystem, Spawn,
			reinterpret_cast<CEntitySystem*>(pEntSysVtbl),
			SH_MEMBER(this, &BhopPlugin::Hook_EntitySystemSpawn), true);
	}
	else
	{
		V_strncpy(error, "Failed to locate CGameEntitySystem vtable", maxlen);
		return false;
	}

	ConVar_Register(FCVAR_RELEASE | FCVAR_GAMEDLL);

	return true;
}

void BhopPlugin::AllPluginsLoaded()
{
	LoadBhopConfig(); // missing file is fine — defaults match the spec
}

bool BhopPlugin::Unload(char* error, size_t maxlen)
{
	// Don't leave clients predicting an autobhop no one will confirm
	for (int i = 0; i < BHOP_MAXPLAYERS; i++)
		if (g_Players[i].cvarState == 1)
			Movement_SendAutobhopCvar(i, false);

	Events_Unregister();

	SH_REMOVE_HOOK(IServerGameDLL, GameFrame, g_pServer, SH_MEMBER(this, &BhopPlugin::Hook_GameFrame), true);
	SH_REMOVE_HOOK(IServerGameClients, ClientPutInServer, g_pGameClients, SH_MEMBER(this, &BhopPlugin::Hook_ClientPutInServer), true);
	SH_REMOVE_HOOK(IServerGameClients, ClientDisconnect, g_pGameClients, SH_MEMBER(this, &BhopPlugin::Hook_ClientDisconnect), true);
	SH_REMOVE_HOOK(INetworkServerService, StartupServer, g_pNetServerService, SH_MEMBER(this, &BhopPlugin::Hook_StartupServer), true);
	if (g_iEventMgrHookId)
		SH_REMOVE_HOOK_ID(g_iEventMgrHookId);
	if (g_iEntSysHookId)
		SH_REMOVE_HOOK_ID(g_iEntSysHookId);

	ConVar_Unregister();
	return true;
}

// ---------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------

void BhopPlugin::Hook_GameFrame(bool simulating, bool bFirstTick, bool bLastTick)
{
	Events_TryRegister();

	if (simulating)
		Movement_OnGameFrame();
}

void BhopPlugin::Hook_ClientPutInServer(CPlayerSlot slot, char const* pszName, int type, uint64 xuid)
{
	int iSlot = slot.Get();
	if (iSlot < 0 || iSlot >= BHOP_MAXPLAYERS)
		return;

	g_Players[iSlot].Reset();
	g_GrantMask &= ~(1ull << iSlot);

	if (xuid) // humans only, bots keep steam64 = 0
		g_Players[iSlot].steam64 = xuid;
}

void BhopPlugin::Hook_ClientDisconnect(CPlayerSlot slot, ENetworkDisconnectionReason reason, const char* pszName, uint64 xuid, const char* pszNetworkID)
{
	int iSlot = slot.Get();
	if (iSlot < 0 || iSlot >= BHOP_MAXPLAYERS)
		return;

	g_Players[iSlot].Reset();
	g_GrantMask &= ~(1ull << iSlot);
}

void BhopPlugin::Hook_StartupServer(const GameSessionConfiguration_t& config, ISource2WorldSession*, const char*)
{
	// new map: curtime restarts, all per-round state is stale
	g_flActiveFrom = -1.0f;
	for (int i = 0; i < BHOP_MAXPLAYERS; i++)
		g_Players[i].hurtUntil = 0.0f;
	Events_OnStartupServer();
}

int BhopPlugin::Hook_LoadEventsFromFile(const char* filename, bool bSearchAll)
{
	if (!g_pGameEventManager)
	{
		g_pGameEventManager = META_IFACEPTR(IGameEventManager2);
		BHOP_Log("captured game event manager");
	}
	RETURN_META_VALUE(MRES_IGNORED, 0);
}

void BhopPlugin::Hook_EntitySystemSpawn(int nCount, const EntitySpawnInfo_t* pInfo)
{
	CGameEntitySystem* pSys = reinterpret_cast<CGameEntitySystem*>(META_IFACEPTR(CEntitySystem));
	if (g_pGameEntitySystem != pSys)
	{
		g_pGameEntitySystem = pSys;
		BHOP_Log("captured game entity system");
	}
	RETURN_META(MRES_IGNORED);
}
