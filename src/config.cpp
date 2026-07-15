#include "bhop_core.h"
#include "config.h"

#include <KeyValues.h>
#include <filesystem.h>

static const char* CONFIG_PATH = "addons/bhop_core/configs/bhop.ini";

void LoadBhopConfig()
{
	// spec defaults
	g_Cfg.mode          = 1;
	g_Cfg.jumpVelocity  = 300.0f;
	g_Cfg.maxSpeed      = 320.0f;
	g_Cfg.freezeDelay   = 10.0f;
	g_Cfg.hurtDelay     = 15.0f;
	g_Cfg.blockWarmup   = true;
	g_Cfg.clientPredict = true;
	g_Cfg.debug         = false;

	KeyValues* kv = new KeyValues("Bhop");
	KeyValues::AutoDelete autoDelete(kv);

	if (!kv->LoadFromFile(g_pFullFileSystem, CONFIG_PATH))
	{
		BHOP_Log("%s not found, using defaults", CONFIG_PATH);
		return;
	}

	g_Cfg.mode          = kv->GetInt("mode", g_Cfg.mode) == 2 ? 2 : 1;
	g_Cfg.jumpVelocity  = kv->GetFloat("jump_velocity", g_Cfg.jumpVelocity);
	g_Cfg.maxSpeed      = kv->GetFloat("max_speed", g_Cfg.maxSpeed);
	g_Cfg.freezeDelay   = kv->GetFloat("freeze_delay", g_Cfg.freezeDelay);
	g_Cfg.hurtDelay     = kv->GetFloat("hurt_delay", g_Cfg.hurtDelay);
	g_Cfg.blockWarmup   = kv->GetInt("block_warmup", g_Cfg.blockWarmup ? 1 : 0) != 0;
	g_Cfg.clientPredict = kv->GetInt("client_predict", g_Cfg.clientPredict ? 1 : 0) != 0;
	g_Cfg.debug         = kv->GetInt("debug", 0) != 0;

	BHOP_Log("config: mode=%d jump_vel=%.0f max_speed=%.0f freeze_delay=%.1f hurt_delay=%.1f block_warmup=%d client_predict=%d",
		g_Cfg.mode, g_Cfg.jumpVelocity, g_Cfg.maxSpeed, g_Cfg.freezeDelay, g_Cfg.hurtDelay, g_Cfg.blockWarmup, g_Cfg.clientPredict);
}
