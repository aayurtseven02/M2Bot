#ifndef GMB_INJECTOR_H
#define GMB_INJECTOR_H

#include <windows.h>

#include <cstdint>
#include <string>

namespace gmb {

// Yalnizca kullanicinin acikca verdigi PID ve DLL yoluyla, belgelenmis
// LoadLibraryW yukleyicisini kullanir. Koruma/anti-cheat atlatma veya gizli
// manuel esleme yapmaz.
bool InjectLibrary(DWORD process_id, const std::wstring& dll_path,
                   std::string& error);

} // namespace gmb

#endif