#ifndef GMB_MONITOR_THREAD_H
#define GMB_MONITOR_THREAD_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gmb {

void SetBridgeModuleHandle(HMODULE module);
bool StartMonitorThread();
void RequestMonitorStop();
bool StopMonitorAndWait(DWORD timeout_ms);
bool IsMonitorRunning();

} // namespace gmb

#endif