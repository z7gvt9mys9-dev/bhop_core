#pragma once

// Retries until the event manager is captured; cheap to call every frame.
void Events_TryRegister();
void Events_Unregister();
void Events_OnStartupServer();

// true while mp warmup period is active (gamerules lookup is cached)
bool IsWarmup();
