#pragma once

// Per-tick bhop pass over all granted players. Called from GameFrame.
void Movement_OnGameFrame();

// true when the round window is open and warmup does not block it;
// exposed for bhop_status
bool Movement_WindowOpen(float now);

// Pushes sv_autobunnyhopping "1"/"0" to a single client (CNETMsg_SetConVar),
// so its prediction performs the auto-jump itself. Updates cvarState.
void Movement_SendAutobhopCvar(int iSlot, bool bOn);
