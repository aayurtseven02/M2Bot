#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <TlHelp32.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

struct ProcessMatch {
    DWORD pid = 0;
    std::wstring exeName;
};

struct ModuleFingerprint {
    uint32_t timeDateStamp = 0;
    uint32_t sizeOfImage = 0;
    bool valid = false;
};

struct MemoryRegion {
    uint64_t baseAddress = 0;
    size_t size = 0;
    bool isWritable = false;
};

struct ProcessModuleInfo {
    std::string name;
    uint64_t base = 0;
    uint32_t size = 0;
    bool isMainModule = false;
    bool isSystemModule = false;
};

class MemoryManager {
public:
    MemoryManager() = default;
    ~MemoryManager() { Close(); }

    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;

    static std::string WideToUtf8(std::wstring_view wide) {
        if (wide.empty()) {
            return {};
        }
        const int needed = WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (needed <= 0) {
            return {};
        }
        std::string utf8(static_cast<size_t>(needed), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
        return utf8;
    }

    static std::wstring Utf8ToWide(std::string_view utf8) {
        if (utf8.empty()) {
            return {};
        }
        const int needed = MultiByteToWideChar(
            CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if (needed <= 0) {
            return {};
        }
        std::wstring wide(static_cast<size_t>(needed), L'\0');
        MultiByteToWideChar(
            CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
        return wide;
    }

    static std::vector<ProcessMatch> FindProcessesByName(const wchar_t* processName) {
        std::vector<ProcessMatch> matches;
        if (!processName || processName[0] == L'\0') {
            return matches;
        }

        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) {
            return matches;
        }

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snap, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, processName) == 0) {
                    matches.push_back({ entry.th32ProcessID, entry.szExeFile });
                }
            } while (Process32NextW(snap, &entry));
        }

        CloseHandle(snap);
        return matches;
    }

    bool AttachUtf8(std::string_view processName) {
        const std::wstring wide = Utf8ToWide(processName);
        if (wide.empty()) {
            Close();
            m_lastErrorMessage = "Gecersiz surec adi";
            return false;
        }
        return Attach(wide.c_str());
    }

    bool Attach(const wchar_t* processName) {
        Close();
        m_lastErrorMessage.clear();
        m_lastErrorCode = 0;

        if (!processName || processName[0] == L'\0') {
            m_lastErrorMessage = "Surec adi bos";
            return false;
        }

        const DWORD pid = GetProcessIdByName(processName);
        if (pid == 0) {
            m_lastErrorMessage = "Hedef surec bulunamadi";
            return false;
        }
        return AttachByPid(pid, processName);
    }

    bool AttachByPid(DWORD pid, const wchar_t* moduleName = nullptr) {
        Close();
        m_lastErrorMessage.clear();
        m_lastErrorCode = 0;

        if (pid == 0) {
            m_lastErrorMessage = "Gecersiz PID";
            return false;
        }

        bool writeAccess = true;
        HANDLE proc = OpenProcess(
            PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
            FALSE,
            pid
        );
        if (!proc && GetLastError() == ERROR_ACCESS_DENIED) {
            writeAccess = false;
            proc = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
        }

        if (!proc) {
            m_lastErrorCode = GetLastError();
            if (m_lastErrorCode == ERROR_ACCESS_DENIED) {
                m_lastErrorMessage = "Erisim reddedildi (Yonetici olarak calistirin)";
            } else {
                char buf[64]{};
                std::snprintf(buf, sizeof(buf), "OpenProcess hatasi (Kod: %u)", static_cast<unsigned int>(m_lastErrorCode));
                m_lastErrorMessage = buf;
            }
            return false;
        }

        m_process = proc;
        m_pid = pid;
        m_hasWriteAccess = writeAccess;

        if (!DetectTargetArchitecture()) {
            const DWORD err = m_lastErrorCode;
            const std::string msg = m_lastErrorMessage;
            Close();
            m_lastErrorCode = err;
            m_lastErrorMessage = msg;
            return false;
        }

        DWORD modErr = 0;
        uint32_t modSize = 0;
        m_moduleBase = GetModuleBaseAddress(m_pid, moduleName, modSize, modErr);
        m_moduleSize = modSize;
        if (m_moduleBase == 0) {
            Close();
            m_lastErrorCode = modErr;
            if (modErr == ERROR_ACCESS_DENIED) {
                m_lastErrorMessage = "Modul adresi okunamadi (Erisim reddedildi)";
            } else if (modErr != 0) {
                char buf[64]{};
                std::snprintf(buf, sizeof(buf), "Modul taban adresi alinamadi (Kod: %u)", static_cast<unsigned int>(modErr));
                m_lastErrorMessage = buf;
            } else {
                m_lastErrorMessage = "Modul taban adresi bulunamadi";
            }
            return false;
        }

        ReadModuleFingerprint();
        RefreshModuleList();

        m_lastErrorMessage = m_hasWriteAccess
            ? "Baglandi (Okuma/Yazma)"
            : "Salt okunur baglandi (Yonetici izni yok)";
        return true;
    }

    void Close() {
        if (m_process) {
            CloseHandle(m_process);
            m_process = nullptr;
        }
        m_pid = 0;
        m_moduleBase = 0;
        m_moduleSize = 0;
        m_fingerprint = {};
        m_cachedModules.clear();
        m_hasWriteAccess = false;
        m_isTarget64Bit = false;
        m_pointerSize = 4;
    }

    bool IsAttached() const {
        if (!m_process || m_moduleBase == 0) {
            return false;
        }
        DWORD exitCode = 0;
        return GetExitCodeProcess(m_process, &exitCode) && exitCode == STILL_ACTIVE;
    }

    uint64_t GetModuleBase() const noexcept { return m_moduleBase; }
    uint32_t GetModuleSize() const noexcept { return m_moduleSize; }
    const std::vector<ProcessModuleInfo>& GetCachedModules() const noexcept { return m_cachedModules; }

    void RefreshModuleList() {
        m_cachedModules.clear();
        if (!m_process || m_pid == 0) {
            return;
        }
        HANDLE snap = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 3; ++attempt) {
            snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, m_pid);
            if (snap != INVALID_HANDLE_VALUE) {
                break;
            }
            if (GetLastError() != ERROR_BAD_LENGTH) {
                return;
            }
            Sleep(0);
        }
        if (snap == INVALID_HANDLE_VALUE) {
            return;
        }

        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Module32FirstW(snap, &entry)) {
            do {
                const uint64_t base = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(entry.modBaseAddr));
                const uint32_t size = entry.modBaseSize;
                if (base == 0 || size == 0) {
                    continue;
                }
                ProcessModuleInfo info{};
                info.name = WideToUtf8(entry.szModule);
                info.base = base;
                info.size = size;
                info.isMainModule = (base == m_moduleBase);
                std::string lowerName = info.name;
                for (char& ch : lowerName) {
                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                }
                std::string lowerPath = WideToUtf8(entry.szExePath);
                for (char& ch : lowerPath) {
                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                }
                auto startsWith = [&](std::string_view pfx) {
                    return lowerName.size() >= pfx.size() &&
                           lowerName.compare(0, pfx.size(), pfx) == 0;
                };
                const bool isThirdPartyRuntimeOrCef =
                    !info.isMainModule &&
                    (startsWith("libcef") || startsWith("chrome_") || startsWith("libegl") ||
                     startsWith("libgles") || startsWith("vk_swiftshader") || startsWith("swiftshader") ||
                     startsWith("d3dcompiler") || startsWith("d3dx") || startsWith("xinput") ||
                     startsWith("xaudio") || startsWith("ffmpeg") || startsWith("icudt") ||
                     startsWith("v8") || startsWith("msvcp") || startsWith("msvcr") ||
                     startsWith("vcruntime") || startsWith("ucrtbase") || startsWith("concrt") ||
                     startsWith("vcomp") || startsWith("mfc") || startsWith("atl") ||
                     startsWith("api-ms-") || startsWith("ext-ms-") || startsWith("python") ||
                     startsWith("granny") || startsWith("speedtree") || startsWith("mss32") ||
                     startsWith("miles") || startsWith("bink") || startsWith("fmod") ||
                     startsWith("bass") || startsWith("physx") || startsWith("devil") ||
                     startsWith("ijl") || startsWith("discord") || startsWith("steam") ||
                     startsWith("eosovh") || startsWith("opengl") || startsWith("vulkan") ||
                     startsWith("dxvk") || startsWith("nv") || startsWith("amd") ||
                     startsWith("ati") || startsWith("igd"));
                info.isSystemModule =
                    isThirdPartyRuntimeOrCef ||
                    (lowerPath.find("\\windows\\") != std::string::npos) ||
                    (lowerPath.find("\\winsxs\\") != std::string::npos);
                m_cachedModules.push_back(std::move(info));
            } while (Module32NextW(snap, &entry));
        }
        CloseHandle(snap);
    }

    uint64_t GetModuleBaseForName(std::string_view moduleName) const noexcept {
        if (moduleName.empty()) {
            return m_moduleBase;
        }
        for (const auto& mod : m_cachedModules) {
            if (mod.name.size() != moduleName.size()) {
                continue;
            }
            bool match = true;
            for (size_t i = 0; i < mod.name.size(); ++i) {
                char a = mod.name[i];
                char b = moduleName[i];
                if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
                if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
                if (a != b) {
                    match = false;
                    break;
                }
            }
            if (match) {
                return mod.base;
            }
        }
        return 0;
    }

    bool IsInsideAnyGameModule(uint64_t address, bool includeGameDlls = true) const noexcept {
        if (m_moduleBase != 0 && m_moduleSize != 0 &&
            address >= m_moduleBase && address < (m_moduleBase + static_cast<uint64_t>(m_moduleSize))) {
            return true;
        }
        if (!includeGameDlls) {
            return false;
        }
        for (const auto& mod : m_cachedModules) {
            if (!mod.isMainModule && !mod.isSystemModule &&
                mod.base != 0 && mod.size != 0 &&
                address >= mod.base && address < (mod.base + static_cast<uint64_t>(mod.size))) {
                return true;
            }
        }
        return false;
    }

    bool IsAddressInSystemModule(uint64_t address) const noexcept {
        for (const auto& mod : m_cachedModules) {
            if (mod.isSystemModule && mod.base != 0 && mod.size != 0 &&
                address >= mod.base && address < (mod.base + static_cast<uint64_t>(mod.size))) {
                return true;
            }
        }
        return false;
    }

    bool IsLikelyVtablePointer(uint64_t vptr, bool includeGameDlls = true) const {
        if (vptr < 0x10000ULL || (vptr & 0x3ULL) != 0ULL) {
            return false;
        }
        if (!IsInsideAnyGameModule(vptr, includeGameDlls)) {
            return false;
        }
        uint64_t firstMethod = 0;
        if (!ReadPointer(vptr, firstMethod) || firstMethod < 0x10000ULL) {
            return false;
        }
        return IsInsideAnyGameModule(firstMethod, includeGameDlls);
    }

    std::vector<MemoryRegion> QueryStaticModuleRegions(bool includeGameDlls, bool includeReadOnly = true) const {
        std::vector<MemoryRegion> outRegs;
        if (!IsAttached() || m_moduleBase == 0 || m_moduleSize == 0) {
            return outRegs;
        }
        const auto allRegs = QueryReadableRegions(!includeReadOnly);
        auto addModuleRange = [&](uint64_t mBase, uint32_t mSize) {
            if (mBase == 0 || mSize == 0) {
                return;
            }
            const uint64_t mEnd = mBase + static_cast<uint64_t>(mSize);
            bool added = false;
            for (const auto& r : allRegs) {
                const uint64_t rEnd = r.baseAddress + static_cast<uint64_t>(r.size);
                const uint64_t clipStart = std::max(r.baseAddress, mBase);
                const uint64_t clipEnd = std::min(rEnd, mEnd);
                if (clipEnd > clipStart) {
                    outRegs.push_back({ clipStart, static_cast<size_t>(clipEnd - clipStart), r.isWritable });
                    added = true;
                }
            }
            if (!added) {
                outRegs.push_back({ mBase, static_cast<size_t>(mSize), false });
            }
        };
        addModuleRange(m_moduleBase, m_moduleSize);
        if (includeGameDlls) {
            for (const auto& mod : m_cachedModules) {
                if (!mod.isMainModule && !mod.isSystemModule) {
                    addModuleRange(mod.base, mod.size);
                }
            }
        }
        return outRegs;
    }
    const ModuleFingerprint& GetFingerprint() const noexcept { return m_fingerprint; }
    DWORD GetPid() const noexcept { return m_pid; }
    bool HasWriteAccess() const noexcept { return m_hasWriteAccess; }
    bool IsTarget64Bit() const noexcept { return m_isTarget64Bit; }
    size_t GetPointerSize() const noexcept { return m_pointerSize; }
    DWORD GetLastErrorCode() const noexcept { return m_lastErrorCode; }
    const std::string& GetLastErrorMessage() const noexcept { return m_lastErrorMessage; }

    void ReadModuleFingerprint() {
        m_fingerprint = {};
        m_fingerprint.sizeOfImage = m_moduleSize;

        if (m_moduleBase == 0) {
            return;
        }

        IMAGE_DOS_HEADER dos{};
        if (!ReadMemory<IMAGE_DOS_HEADER>(m_moduleBase, dos) ||
            dos.e_magic != IMAGE_DOS_SIGNATURE ||
            dos.e_lfanew <= 0 ||
            dos.e_lfanew > 0x2000) {
            m_fingerprint.valid = (m_moduleSize != 0);
            return;
        }

        const uint64_t ntAddr = m_moduleBase + static_cast<uint64_t>(dos.e_lfanew);
        IMAGE_NT_HEADERS32 nt32{};
        if (!ReadMemory<IMAGE_NT_HEADERS32>(ntAddr, nt32) ||
            nt32.Signature != IMAGE_NT_SIGNATURE) {
            m_fingerprint.valid = (m_moduleSize != 0);
            return;
        }

        m_fingerprint.timeDateStamp = nt32.FileHeader.TimeDateStamp;
        if (nt32.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            IMAGE_NT_HEADERS64 nt64{};
            if (ReadMemory<IMAGE_NT_HEADERS64>(ntAddr, nt64) && nt64.OptionalHeader.SizeOfImage != 0) {
                m_fingerprint.sizeOfImage = nt64.OptionalHeader.SizeOfImage;
            }
        } else if (nt32.OptionalHeader.SizeOfImage != 0) {
            m_fingerprint.sizeOfImage = nt32.OptionalHeader.SizeOfImage;
        }
        m_fingerprint.valid = (m_fingerprint.sizeOfImage != 0);
    }

    std::vector<MemoryRegion> QueryReadableRegions(bool writableOnly) const {
        std::vector<MemoryRegion> regions;
        if (!IsAttached()) {
            return regions;
        }

        SYSTEM_INFO si{};
        GetNativeSystemInfo(&si);
        uint64_t maxAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress));
        if (!m_isTarget64Bit && maxAddr > 0xFFFEFFFFULL) {
            maxAddr = 0xFFFEFFFFULL;
        }

        uint64_t cursor = 0;
        MEMORY_BASIC_INFORMATION mbi{};
        while (cursor < maxAddr && IsAddressValidForTarget(cursor)) {
            const SIZE_T queried = VirtualQueryEx(
                m_process,
                reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(cursor)),
                &mbi,
                sizeof(mbi));
            if (queried == 0) {
                break;
            }

            const uint64_t regionBase = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mbi.BaseAddress));
            const size_t regionSize = static_cast<size_t>(mbi.RegionSize);
            const uint64_t next = regionBase + static_cast<uint64_t>(regionSize);

            if (mbi.State == MEM_COMMIT && regionSize > 0) {
                const DWORD prot = mbi.Protect;
                const bool blocked = (prot & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE)) != 0;
                const DWORD baseProt = prot & 0xFF;
                const bool writable =
                    baseProt == PAGE_READWRITE ||
                    baseProt == PAGE_WRITECOPY ||
                    baseProt == PAGE_EXECUTE_READWRITE ||
                    baseProt == PAGE_EXECUTE_WRITECOPY;
                const bool readable =
                    writable ||
                    baseProt == PAGE_READONLY ||
                    baseProt == PAGE_EXECUTE_READ;

                if (!blocked && readable && (!writableOnly || writable)) {
                    regions.push_back({ regionBase, regionSize, writable });
                }
            }

            if (next <= cursor) {
                break;
            }
            cursor = next;
        }
        return regions;
    }

    bool ReadBytes(uint64_t address, void* outBuffer, size_t size) const {
        if (!m_process || address == 0 || !outBuffer || size == 0) {
            return false;
        }
        if (static_cast<uint64_t>(size) > (std::numeric_limits<uint64_t>::max)() - address) {
            return false;
        }
        if (!IsAddressValidForTarget(address) ||
            !IsAddressValidForTarget(address + static_cast<uint64_t>(size) - 1ULL)) {
            return false;
        }
        SIZE_T bytesRead = 0;
        return ReadProcessMemory(
            m_process,
            reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(address)),
            outBuffer,
            size,
            &bytesRead
        ) && bytesRead == size;
    }

    bool WriteBytes(uint64_t address, const void* data, size_t size) const {
        if (!m_process || !m_hasWriteAccess || address == 0 || !data || size == 0) {
            return false;
        }
        if (static_cast<uint64_t>(size) > (std::numeric_limits<uint64_t>::max)() - address) {
            return false;
        }
        if (!IsAddressValidForTarget(address) ||
            !IsAddressValidForTarget(address + static_cast<uint64_t>(size) - 1ULL)) {
            return false;
        }
        SIZE_T bytesWritten = 0;
        return WriteProcessMemory(
            m_process,
            reinterpret_cast<LPVOID>(static_cast<uintptr_t>(address)),
            data,
            size,
            &bytesWritten
        ) && bytesWritten == size;
    }

    template <typename T>
    bool ReadMemory(uint64_t address, T& outValue) const {
        static_assert(std::is_trivially_copyable_v<T>, "ReadMemory requires a trivially copyable type");
        return ReadBytes(address, &outValue, sizeof(T));
    }

    template <typename T>
    bool WriteMemory(uint64_t address, const T& value) const {
        static_assert(std::is_trivially_copyable_v<T>, "WriteMemory requires a trivially copyable type");
        return WriteBytes(address, &value, sizeof(T));
    }

    bool ReadPointer(uint64_t address, uint64_t& outPtr) const {
        if (m_pointerSize == 4) {
            uint32_t ptr32 = 0;
            if (!ReadMemory<uint32_t>(address, ptr32)) {
                return false;
            }
            outPtr = static_cast<uint64_t>(ptr32);
            return true;
        }
        uint64_t ptr64 = 0;
        if (!ReadMemory<uint64_t>(address, ptr64)) {
            return false;
        }
        outPtr = ptr64;
        return true;
    }

    // baseAddress icindeki pointer'i okuyup offsets zincirini takip ederek son pointer degerini dondurur.
    // offsets bos ise *(baseAddress) degerini dondurur.
    bool ReadPointerChainAddress(uint64_t baseAddress, const std::vector<uint64_t>& offsets, uint64_t& outPtr) const {
        uint64_t current = 0;
        if (!ReadPointer(baseAddress, current) || current == 0) {
            return false;
        }
        for (size_t i = 0; i < offsets.size(); ++i) {
            if (offsets[i] > (std::numeric_limits<uint64_t>::max)() - current) {
                return false;
            }
            if (!ReadPointer(current + offsets[i], current) || current == 0) {
                return false;
            }
        }
        outPtr = current;
        return true;
    }

    // Son ofseti dereference etmeden hedef alanin adresini (yazma/okuma icin) dondurur.
    // offsets bos ise dogrudan baseAddress dondurur.
    bool ResolveFinalAddress(uint64_t baseAddress, const std::vector<uint64_t>& offsets, uint64_t& outAddress) const {
        if (baseAddress == 0) {
            return false;
        }
        if (offsets.empty()) {
            if (!IsAddressValidForTarget(baseAddress)) {
                return false;
            }
            outAddress = baseAddress;
            return true;
        }

        uint64_t current = 0;
        if (!ReadPointer(baseAddress, current) || current == 0) {
            return false;
        }
        for (size_t i = 0; i + 1 < offsets.size(); ++i) {
            if (offsets[i] > (std::numeric_limits<uint64_t>::max)() - current) {
                return false;
            }
            if (!ReadPointer(current + offsets[i], current) || current == 0) {
                return false;
            }
        }
        if (offsets.back() > (std::numeric_limits<uint64_t>::max)() - current) {
            return false;
        }
        outAddress = current + offsets.back();
        return outAddress != 0 && IsAddressValidForTarget(outAddress);
    }

    template <typename T>
    bool ReadPointerChain(uint64_t baseAddress, const std::vector<uint64_t>& offsets, T& outValue) const {
        uint64_t finalAddr = 0;
        if (!ResolveFinalAddress(baseAddress, offsets, finalAddr)) {
            return false;
        }
        return ReadMemory<T>(finalAddr, outValue);
    }

    bool IsAddressValidForTarget(uint64_t address) const noexcept {
        if (!m_isTarget64Bit && address > 0xFFFFFFFFULL) {
            return false;
        }
        if constexpr (sizeof(uintptr_t) == 4) {
            if (address > 0xFFFFFFFFULL) {
                return false;
            }
        }
        return true;
    }

private:
    bool DetectTargetArchitecture() {
        SYSTEM_INFO sysInfo{};
        GetNativeSystemInfo(&sysInfo);

        const bool osIs64Bit =
            (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) ||
            (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64);

        if (osIs64Bit) {
            BOOL isWow64 = FALSE;
            if (!IsWow64Process(m_process, &isWow64)) {
                m_lastErrorCode = GetLastError();
                m_lastErrorMessage = "IsWow64Process basarisiz";
                return false;
            }
            m_isTarget64Bit = (isWow64 == FALSE);
        } else {
            m_isTarget64Bit = false;
        }

        m_pointerSize = m_isTarget64Bit ? 8 : 4;

        if constexpr (sizeof(void*) == 4) {
            if (m_isTarget64Bit) {
                m_lastErrorCode = ERROR_NOT_SUPPORTED;
                m_lastErrorMessage = "64-bit surec icin Bot'u x64 derleyin";
                return false;
            }
        }
        return true;
    }

    static DWORD GetProcessIdByName(const wchar_t* processName) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) {
            return 0;
        }

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        DWORD pid = 0;

        if (Process32FirstW(snap, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, processName) == 0) {
                    pid = entry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return pid;
    }

    static uint64_t GetModuleBaseAddress(DWORD pid, const wchar_t* moduleName, uint32_t& outSize, DWORD& outError) {
        outSize = 0;
        outError = 0;
        HANDLE snap = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 3; ++attempt) {
            snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
            if (snap != INVALID_HANDLE_VALUE) {
                break;
            }
            outError = GetLastError();
            if (outError != ERROR_BAD_LENGTH) {
                return 0;
            }
            Sleep(0);
        }
        if (snap == INVALID_HANDLE_VALUE) {
            return 0;
        }

        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        uint64_t baseAddr = 0;

        if (Module32FirstW(snap, &entry)) {
            if (!moduleName || moduleName[0] == L'\0') {
                baseAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(entry.modBaseAddr));
                outSize = entry.modBaseSize;
            } else {
                do {
                    if (_wcsicmp(entry.szModule, moduleName) == 0) {
                        baseAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(entry.modBaseAddr));
                        outSize = entry.modBaseSize;
                        break;
                    }
                } while (Module32NextW(snap, &entry));
            }
        } else {
            outError = GetLastError();
        }

        CloseHandle(snap);
        return baseAddr;
    }

    HANDLE m_process = nullptr;
    DWORD m_pid = 0;
    uint64_t m_moduleBase = 0;
    uint32_t m_moduleSize = 0;
    ModuleFingerprint m_fingerprint{};
    std::vector<ProcessModuleInfo> m_cachedModules;
    bool m_hasWriteAccess = false;
    bool m_isTarget64Bit = false;
    size_t m_pointerSize = 4;
    DWORD m_lastErrorCode = 0;
    std::string m_lastErrorMessage;
};
