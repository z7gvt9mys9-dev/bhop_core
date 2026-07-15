// Minimal runtime schema field access: offsets are resolved through the game's
// schema system at runtime, so no per-update gamedata is needed for fields.
#pragma once

#include <cstdint>

class CEntityInstance;

// Returns flattened field offset or -1 if not found (logged once).
int32_t Schema_GetOffset(const char* className, const char* fieldName);

template <typename T>
T Schema_Get(void* pInstance, const char* className, const char* fieldName, T defaultValue = T())
{
	int32_t off = Schema_GetOffset(className, fieldName);
	if (off < 0 || !pInstance)
		return defaultValue;
	return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(pInstance) + off);
}

// Write + mark the field dirty for networking (entity must be a CEntityInstance).
template <typename T>
bool Schema_SetNetworked(CEntityInstance* pEntity, const char* className, const char* fieldName, const T& value);

// Write without dirtying (non-networked fields).
template <typename T>
bool Schema_Set(void* pInstance, const char* className, const char* fieldName, const T& value)
{
	int32_t off = Schema_GetOffset(className, fieldName);
	if (off < 0 || !pInstance)
		return false;
	*reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(pInstance) + off) = value;
	return true;
}

void Schema_NetworkStateChanged(CEntityInstance* pEntity, int32_t offset);

// Flags a changed field of a networked pawn component (CCSPlayer_MovementServices
// etc.) through the component's __m_pChainEntity chainer, so the owning client's
// prediction picks the change up.
bool Schema_ChainNetworkStateChanged(void* pComponent, const char* className, int32_t fieldOffset);

// Write a pawn-component field + chain-flag it for networking.
// Skips both the write and the dirtying when the value is unchanged.
template <typename T>
bool Schema_SetChainNetworked(void* pComponent, const char* className, const char* fieldName, const T& value)
{
	int32_t off = Schema_GetOffset(className, fieldName);
	if (off < 0 || !pComponent)
		return false;
	T* pField = reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(pComponent) + off);
	if (*pField == value)
		return true; // no change, no dirty
	*pField = value;
	Schema_ChainNetworkStateChanged(pComponent, className, off);
	return true;
}

template <typename T>
bool Schema_SetNetworked(CEntityInstance* pEntity, const char* className, const char* fieldName, const T& value)
{
	int32_t off = Schema_GetOffset(className, fieldName);
	if (off < 0 || !pEntity)
		return false;
	T* pField = reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(pEntity) + off);
	if (*pField == value)
		return true; // no change, no dirty
	*pField = value;
	Schema_NetworkStateChanged(pEntity, off);
	return true;
}
