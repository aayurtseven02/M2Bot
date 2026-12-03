#include <windows.h>

#include "monitor_thread.h"

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Start(LPVOID) {
    return gmb::StartMonitorThread() ? 0u : 1u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Stop(LPVOID) {
    // Bu export DllMain disindan cagrilir; kontrollu unload senaryosunda
    // monitor threadinin bitmesini sinirli sure bekler.
    return gmb::StopMonitorAndWait(2000) ? 0u : 1u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_IsRunning(LPVOID) {
    return gmb::IsMonitorRunning() ? 1u : 0u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Version(LPVOID) {
    return 0x00010000u;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(module);
        gmb::SetBridgeModuleHandle(module);
        // DllMain yalnizca thread olusturur; dosya, bekleme veya tarama yapmaz.
        if (!gmb::StartMonitorThread()) {
            return FALSE;
        }
        break;
    case DLL_PROCESS_DETACH:
        // Bekleme yapilmaz. Monitor kisa bekleme dilimlerinde dur bayragini
        // kontrol eder; kontrollu kapanis IPC Shutdown komutuyla yapilir.
        gmb::RequestMonitorStop();
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    default:
        break;
    }
    return TRUE;
}