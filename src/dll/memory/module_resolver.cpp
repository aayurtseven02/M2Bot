#include "module_resolver.h"

#include <tlhelp32.h>

#include <cwchar>
#include <string>

#include "../../common/string_utils.h"

namespace gmb {
namespace {

bool EqualsInsensitive(const wchar_t* left, const wchar_t* right) {
    return left != nullptr && right != nullptr && _wcsicmp(left, right) == 0;
}

const wchar_t* FileNameOf(const wchar_t* path) {
    const wchar_t* slash = std::wcsrchr(path, L'\\');
    const wchar_t* forward = std::wcsrchr(path, L'/');
    const wchar_t* separator = slash;
    if (forward != nullptr && (separator == nullptr || forward > separator)) {
        separator = forward;
    }
    return separator == nullptr ? path : separator + 1;
}

} // namespace

bool ModuleResolver::FindModule(DWORD process_id, const std::string& module_name,
                                ModuleInfo& output, std::string& error) {
    output = ModuleInfo{};
    const std::wstring requested = Utf8ToWide(module_name);
    if (requested.empty() && !module_name.empty()) {
        last_error_ = ERROR_INVALID_NAME;
        error = "Modul adi UTF-8 olarak gecerli degil";
        return false;
    }

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, process_id);
    if (snapshot == INVALID_HANDLE_VALUE) {
        last_error_ = GetLastError();
        error = "Modul snapshot alinamadi, Win32 hata=" + std::to_string(last_error_);
        return false;
    }

    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            const bool name_matches = requested.empty() ||
                                      EqualsInsensitive(entry.szModule, requested.c_str()) ||
                                      EqualsInsensitive(entry.szExePath, requested.c_str()) ||
                                      EqualsInsensitive(FileNameOf(entry.szExePath), requested.c_str());
            if (name_matches) {
                output.base = reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
                output.size = static_cast<std::uint32_t>(entry.modBaseSize);
                output.name = entry.szModule;
                output.path = entry.szExePath;
                found = true;
                break;
            }
        } while (Module32NextW(snapshot, &entry));
    }

    if (!found) {
        last_error_ = GetLastError();
        if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_MOD_NOT_FOUND;
        error = "Modul bulunamadi: " + module_name;
    }
    CloseHandle(snapshot);
    return found;
}

} // namespace gmb