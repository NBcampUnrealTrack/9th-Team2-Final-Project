#include "NPC/LCONPCDebug.h"

#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarNPCDebugText(
		TEXT("lco.NPC.DebugText"), 0,
		TEXT("Show NPC status and group trigger debug text (0=off, 1=on)."), ECVF_Default);
}

bool LCONPCDebug::IsTextEnabled()
{
	return CVarNPCDebugText.GetValueOnGameThread() != 0;
}
#endif
