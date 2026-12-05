#include "memory/module_resolver.h"

#include <algorithm>
#include <cctype>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#endif

namespace ara {
namespace {

std::string ToLowerAscii(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

#ifdef _WIN32

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                           static_cast<int>(wide.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        result.data(), needed, nullptr, nullptr);
    return result;
}

bool IsUserSpaceAddress(uint64_t address) {
    // x64 kullanici modu adres siniri (Win10/11: 0x7FFFFFFEFFFF).
    return address != 0 && address < 0x00007FFFFFFF0000ULL;
}

// Toolhelp32 ile modul listesi. Basarisiz olursa false doner.
bool CollectModulesToolhelp(uint32_t pid, std::vector<ModuleInfo>& out, std::string& error) {
    const HANDLE snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                                       static_cast<DWORD>(pid));
    if (snapshot == INVALID_HANDLE_VALUE) {
        error = "CreateToolhelp32Snapshot basarisiz (modul listesi)";
        return false;
    }

    MODULEENTRY32W entry {};
    entry.dwSize = sizeof(entry);
    bool any = false;
    if (::Module32FirstW(snapshot, &entry) != FALSE) {
        bool first = true;
        do {
            const std::string name = WideToUtf8(entry.szModule);
            if (name.empty()) {
                continue;
            }
            ModuleInfo info;
            info.name = name;
            info.base = reinterpret_cast<uint64_t>(entry.modBaseAddr);
            info.size = static_cast<uint32_t>(entry.modBaseSize);
            info.isMain = first;
            info.valid = info.base != 0 && info.size != 0 && IsUserSpaceAddress(info.base);
            first = false;
            if (info.valid) {
                out.push_back(info);
                any = true;
            }
        } while (::Module32NextW(snapshot, &entry) != FALSE);
    }
    ::CloseHandle(snapshot);

    if (!any) {
        error = "modul listesi bos (Toolhelp32)";
        return false;
    }
    return true;
}

// EnumProcessModulesEx yedek yolu.
bool CollectModulesPsapi(const ProcessHandle& process, std::vector<ModuleInfo>& out,
                         std::string& error) {
    if (process.NativeHandle() == nullptr) {
        error = "surec taniticisi gecersiz";
        return false;
    }
    HANDLE handle = static_cast<HANDLE>(process.NativeHandle());

    HMODULE modules[1024] = {};
    DWORD needed = 0;
    if (::EnumProcessModulesEx(handle, modules, sizeof(modules), &needed, LIST_MODULES_ALL) == FALSE) {
        error = "EnumProcessModulesEx basarisiz";
        return false;
    }

    const DWORD available = static_cast<DWORD>(needed / sizeof(HMODULE));
    const DWORD capacity = static_cast<DWORD>(sizeof(modules) / sizeof(modules[0]));
    const DWORD count = std::min<DWORD>(available, capacity);
    HMODULE mainModule = nullptr;
    for (DWORD i = 0; i < count; ++i) {
        MODULEINFO moduleInfo {};
        if (::GetModuleInformation(handle, modules[i], &moduleInfo, sizeof(moduleInfo)) == FALSE) {
            continue;
        }
        wchar_t baseName[MAX_PATH] = {};
        if (::GetModuleBaseNameW(handle, modules[i], baseName,
                                 static_cast<DWORD>(sizeof(baseName) / sizeof(baseName[0]))) == 0) {
            continue;
        }
        ModuleInfo info;
        info.name = WideToUtf8(baseName);
        info.base = reinterpret_cast<uint64_t>(moduleInfo.lpBaseOfDll);
        info.size = static_cast<uint32_t>(moduleInfo.SizeOfImage);
        info.valid = info.base != 0 && info.size != 0 && IsUserSpaceAddress(info.base);
        if (info.valid) {
            out.push_back(info);
            if (mainModule == nullptr && i == 0) {
                mainModule = modules[i];
            }
        }
    }

    if (out.empty()) {
        error = "modul listesi bos (psapi)";
        return false;
    }
    for (auto& module : out) {
        module.isMain = (module.base == reinterpret_cast<uint64_t>(mainModule));
    }
    return true;
}

#endif // _WIN32

} // namespace

ModuleResolver::ModuleResolver(const ProcessHandle& process) : m_process(process) {}

bool ModuleResolver::Refresh(std::string& error) {
    error.clear();
    m_modules.clear();
    m_loaded = false;

    if (!m_process.IsOpen() || m_process.NativeHandle() == nullptr) {
        error = "surec acik degil";
        return false;
    }

#ifdef _WIN32
    std::string toolhelpError;
    if (CollectModulesToolhelp(m_process.Pid(), m_modules, toolhelpError)) {
        m_loaded = true;
        error.clear();
        return true;
    }

    m_modules.clear();
    std::string psapiError;
    if (CollectModulesPsapi(m_process, m_modules, psapiError)) {
        m_loaded = true;
        error.clear();
        return true;
    }

    error = "modul listesi alinamadi: " + toolhelpError + " / " + psapiError;
    return false;
#else
    error = "modul cozumleme yalnizca Windows'ta desteklenir";
    return false;
#endif
}

bool ModuleResolver::Find(const std::string& moduleName, ModuleInfo& out) const {
    if (moduleName.empty()) {
        // Bos ad -> ana modul.
        for (const auto& module : m_modules) {
            if (module.isMain) {
                out = module;
                return true;
            }
        }
        if (!m_modules.empty()) {
            out = m_modules.front();
            return true;
        }
        return false;
    }

    const std::string wanted = ToLowerAscii(moduleName);
    for (const auto& module : m_modules) {
        if (ToLowerAscii(module.name) == wanted) {
            out = module;
            return true;
        }
    }
    return false;
}

bool ModuleResolver::ResolveRva(const std::string& moduleName, uint64_t rva,
                                uint64_t& absoluteAddress, std::string& error) const {
    absoluteAddress = 0;
    if (!m_loaded) {
        error = "modul listesi yuklenmedi";
        return false;
    }

    ModuleInfo module;
    if (!Find(moduleName, module)) {
        error = "modul bulunamadi: " + (moduleName.empty() ? std::string("<ana>") : moduleName);
        return false;
    }
    if (module.base == 0) {
        error = "modul taban adresi sifir: " + module.name;
        return false;
    }
    if (rva >= module.size) {
        error = "RVA modul boyutunu asiyor (" + module.name + ")";
        return false;
    }
    // Tasma denetimi: taban + rva <= UINTPTR_MAX
    if (module.base > (UINT64_MAX - rva)) {
        error = "adres toplamasi tasiyor";
        return false;
    }

    const uint64_t address = module.base + rva;
    if (address <= module.base) {
        error = "gecersiz adres";
        return false;
    }

    absoluteAddress = address;
    error.clear();
    return true;
}

bool ModuleResolver::ObtainFingerprint(const std::string& moduleName,
                                       uint32_t& timeDateStamp,
                                       uint32_t& sizeOfImage,
                                       std::string& error) const {
    timeDateStamp = 0;
    sizeOfImage = 0;

#ifdef _WIN32
    if (m_process.NativeHandle() == nullptr) {
        error = "surec taniticisi gecersiz";
        return false;
    }
    ModuleInfo module;
    if (!Find(moduleName, module)) {
        error = "modul bulunamadi: " + moduleName;
        return false;
    }

    HANDLE handle = static_cast<HANDLE>(m_process.NativeHandle());
    IMAGE_DOS_HEADER dos {};
    SIZE_T read = 0;
    if (::ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(module.base),
                            &dos, sizeof(dos), &read) == FALSE || read != sizeof(dos)) {
        error = "DOS basligi okunamadi";
        return false;
    }
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
        static_cast<uint32_t>(dos.e_lfanew) > 0x1000u) {
        error = "gecersiz DOS basligi";
        return false;
    }

    IMAGE_NT_HEADERS64 nt {};
    const uint64_t ntAddress = module.base + static_cast<uint32_t>(dos.e_lfanew);
    if (ntAddress <= module.base) {
        error = "NT baslik adresi gecersiz";
        return false;
    }
    if (::ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(ntAddress),
                            &nt, sizeof(nt), &read) == FALSE || read != sizeof(nt)) {
        error = "NT basligi okunamadi";
        return false;
    }
    if (nt.Signature != IMAGE_NT_SIGNATURE) {
        error = "PE imzasi gecersiz";
        return false;
    }

    timeDateStamp = nt.FileHeader.TimeDateStamp;
    sizeOfImage = nt.OptionalHeader.SizeOfImage;
    error.clear();
    return true;
#else
    (void)moduleName;
    error = "PE parmak izi yalnizca Windows'ta desteklenir";
    return false;
#endif
}

} // namespace ara
