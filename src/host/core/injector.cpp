#include "injector.h"

#include <windows.h>

#include <cstdint>
#include <string>

namespace gmb {
namespace {

bool ValidateArchitecture(HANDLE process, std::string& error) {
    BOOL host_wow64 = FALSE;
    BOOL target_wow64 = FALSE;
    if (!IsWow64Process(GetCurrentProcess(), &host_wow64) ||
        !IsWow64Process(process, &target_wow64)) {
        error = "Surec mimarisi sorgulanamadi, Win32 hata=" + std::to_string(GetLastError());
        return false;
    }
    if (host_wow64 && !target_wow64) {
        error = "Hedef surec x86 degil; GameMemoryBridge yalnizca Win32/x86 destekler";
        return false;
    }
    if (!host_wow64 && target_wow64) {
        error = "Host/hedef mimari uyusmazligi";
        return false;
    }
    return true;
}

} // namespace

bool InjectLibrary(DWORD process_id, const std::wstring& dll_path, std::string& error) {
    if (process_id == 0 || process_id == GetCurrentProcessId()) {
        error = "Gecerli ve hosttan farkli bir hedef PID gerekli";
        return false;
    }
    if (dll_path.empty() || GetFileAttributesW(dll_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = "DLL dosyasi bulunamadi";
        return false;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                     PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                                 FALSE, process_id);
    if (process == nullptr) {
        error = "Hedef surec acilamadi, Win32 hata=" + std::to_string(GetLastError());
        return false;
    }
    if (!ValidateArchitecture(process, error)) {
        CloseHandle(process);
        return false;
    }

    const std::size_t path_bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    void* remote_path = VirtualAllocEx(process, nullptr, path_bytes,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (remote_path == nullptr) {
        error = "Hedefte DLL yolu icin bellek ayrilamadi, Win32 hata=" + std::to_string(GetLastError());
        CloseHandle(process);
        return false;
    }

    SIZE_T written = 0;
    if (!WriteProcessMemory(process, remote_path, dll_path.c_str(), path_bytes, &written) ||
        written != path_bytes) {
        error = "DLL yolu hedefe yazilamadi, Win32 hata=" + std::to_string(GetLastError());
        VirtualFreeEx(process, remote_path, 0, MEM_RELEASE);
        CloseHandle(process);
        return false;
    }

    // Host ve hedef ayni makinede x86 oldugu icin kernel32 image base ve
    // LoadLibraryW adresi ortaktir. Forwarded export RVA hesabi yapilmaz;
    // GetProcAddress'in cozdugu gercek fonksiyon adresi kullanilir.
    HMODULE local_kernel = GetModuleHandleW(L"kernel32.dll");
    FARPROC local_load_library = local_kernel == nullptr
                                     ? nullptr
                                     : GetProcAddress(local_kernel, "LoadLibraryW");
    if (local_load_library == nullptr) {
        error = "LoadLibraryW adresi cozumlenemedi";
        VirtualFreeEx(process, remote_path, 0, MEM_RELEASE);
        CloseHandle(process);
        return false;
    }

    HANDLE thread = CreateRemoteThread(
        process, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(local_load_library),
        remote_path, 0, nullptr);
    if (thread == nullptr) {
        error = "Uzak yukleyici threadi baslatilamadi, Win32 hata=" + std::to_string(GetLastError());
        VirtualFreeEx(process, remote_path, 0, MEM_RELEASE);
        CloseHandle(process);
        return false;
    }

    const DWORD wait = WaitForSingleObject(thread, 10000);
    if (wait != WAIT_OBJECT_0) {
        error = "Uzak LoadLibraryW threadi 10 saniye icinde tamamlanmadi";
        CloseHandle(thread);
        // Thread hala calisiyor olabilir; yolu ve surec handle'ini sizinti olarak
        // birakmak yerine thread bitince temizlenecek sekilde kapatilir.
        CloseHandle(process);
        return false;
    }

    DWORD remote_module = 0;
    if (!GetExitCodeThread(thread, &remote_module) || remote_module == 0) {
        error = "LoadLibraryW DLL'i yukleyemedi; mimari, bagimlilik veya DllMain hatasi olabilir";
        CloseHandle(thread);
        VirtualFreeEx(process, remote_path, 0, MEM_RELEASE);
        CloseHandle(process);
        return false;
    }

    CloseHandle(thread);
    VirtualFreeEx(process, remote_path, 0, MEM_RELEASE);
    CloseHandle(process);
    return true;
}

} // namespace gmb