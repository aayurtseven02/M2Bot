#include "external_bridge.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <tlhelp32.h>

#include "../../common/string_utils.h"
#include "../../dll/mapping/ascii_value_parser.h"
#include "../../dll/memory/pattern_scanner.h"

namespace gmb::host {
namespace {

constexpr std::size_t kMaxAsciiCapacity = 256;
constexpr std::size_t kSpScanChunk = 256 * 1024;
constexpr std::size_t kSpScanOverlap = 64;
constexpr std::size_t kSpScanBudget = 384ull * 1024ull * 1024ull;
constexpr std::uint32_t kMaxEntityCount = 2048;

struct WindowSearch {
    DWORD pid = 0;
    HWND best = nullptr;
    LONG best_area = 0;
};

BOOL CALLBACK FindGameWindowProc(HWND hwnd, LPARAM parameter) {
    auto* search = reinterpret_cast<WindowSearch*>(parameter);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != search->pid || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) return TRUE;
    const LONG width = rect.right - rect.left;
    const LONG height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return TRUE;
    const LONG area = width * height;
    if (area > search->best_area) {
        search->best_area = area;
        search->best = hwnd;
    }
    return TRUE;
}

HWND FindMainWindow(DWORD pid) {
    WindowSearch search{};
    search.pid = pid;
    EnumWindows(&FindGameWindowProc, reinterpret_cast<LPARAM>(&search));
    return search.best;
}

bool ReadProcessName(DWORD pid, std::wstring& name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID == pid) {
                name = entry.szExeFile;
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

bool IsPrintableAscii(unsigned char ch) {
    return ch >= 0x20 && ch <= 0x7E;
}

bool IsX86Process(HANDLE process) {
    if (process == nullptr) return false;
    BOOL self_wow64 = FALSE;
    if (!IsWow64Process(GetCurrentProcess(), &self_wow64)) return false;
    if (!self_wow64) {
        // 32-bit Windows uzerinde yalnizca 32-bit surec calisir.
        return true;
    }
    BOOL target_wow64 = FALSE;
    if (!IsWow64Process(process, &target_wow64)) return false;
    return target_wow64 == TRUE;
}

bool AddOffset(std::uintptr_t base, std::uint32_t offset, std::uintptr_t& output) {
    return MemoryReader::AddOffset(base, offset, output);
}

} // namespace

std::uint64_t TickMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

std::string LocalTimeText() {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "%02u:%02u:%02u.%03u",
                  static_cast<unsigned int>(time.wHour),
                  static_cast<unsigned int>(time.wMinute),
                  static_cast<unsigned int>(time.wSecond),
                  static_cast<unsigned int>(time.wMilliseconds));
    return std::string(buffer);
}

std::string FormatAddress(std::uintptr_t address) {
    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "0x%08llX",
                  static_cast<unsigned long long>(address));
    return std::string(buffer);
}

ExternalMemoryBridge::ExternalMemoryBridge() = default;

ExternalMemoryBridge::~ExternalMemoryBridge() {
    RestoreAll();
}

void ExternalMemoryBridge::SetProfile(const HostMemoryProfile& profile) {
    const bool was_connected = IsConnected();
    if (was_connected) RestoreAll();
    profile_ = profile;
    sp_candidates_.clear();
    sp_address_ = 0;
    last_dynamic_sp_ = 0;
    sp_scan_cursor_ = 0x10000;
    hp_object_ = 0;
    hp_value_address_ = 0;
    position_base_ = 0;
    last_hp_resolve_ms_ = 0;
    last_position_resolve_ms_ = 0;
    last_sp_resolve_ms_ = 0;
    last_sp_scan_ms_ = 0;
}

std::vector<ProcessClient> ExternalMemoryBridge::FindClients() {
    std::vector<ProcessClient> clients;
    const std::wstring wanted = Utf8ToWide(profile_.process_name);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return clients;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID == 0) continue;
            if (!wanted.empty() && _wcsicmp(entry.szExeFile, wanted.c_str()) != 0) continue;
            ProcessClient client{};
            client.pid = static_cast<std::uint32_t>(entry.th32ProcessID);
            client.executable = WideToUtf8(entry.szExeFile);
            HWND hwnd = FindMainWindow(entry.th32ProcessID);
            if (hwnd != nullptr) {
                wchar_t title[160] = {};
                if (GetWindowTextW(hwnd, title, static_cast<int>(std::size(title))) > 0) {
                    client.character = WideToUtf8(title);
                }
            }
            clients.push_back(std::move(client));
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);

    std::sort(clients.begin(), clients.end(), [](const ProcessClient& left,
                                                 const ProcessClient& right) {
        return left.pid < right.pid;
    });
    return clients;
}

bool ExternalMemoryBridge::Connect(std::uint32_t pid, std::string& error) {
    if (pid == 0) {
        error = "Gecersiz PID";
        return false;
    }
    if (IsConnected() && pid_ == pid) return true;
    Disconnect();

    std::wstring executable;
    if (!ReadProcessName(static_cast<DWORD>(pid), executable) || executable.empty()) {
        error = "Surec bulunamadi veya kapandi";
        return false;
    }

    ModuleResolver resolver;
    std::string module_error;
    if (!resolver.FindModule(static_cast<DWORD>(pid), WideToUtf8(executable), module_, module_error)) {
        module_ = ModuleInfo{};
        if (!resolver.FindModule(static_cast<DWORD>(pid), profile_.process_name, module_, module_error)) {
            error = "Modul tabani cozulemedi: " + module_error;
            return false;
        }
    }

    write_access_ = reader_.OpenReadWrite(static_cast<DWORD>(pid));
    if (!write_access_ && !reader_.Open(static_cast<DWORD>(pid))) {
        error = "Surec acilamadi, Win32 hata=" + std::to_string(reader_.LastError()) +
                ". Yonetici olarak calistirmayi deneyin.";
        return false;
    }
    if (!IsX86Process(reader_.Handle())) {
        reader_.Close();
        error = "Hedef surec x86/Win32 degil veya mimarisi dogrulanamadi";
        return false;
    }

    pid_ = static_cast<DWORD>(pid);
    game_window_ = nullptr;
    hp_object_ = 0;
    hp_value_address_ = 0;
    position_base_ = 0;
    sp_address_ = 0;
    sp_candidates_.clear();
    sp_scan_cursor_ = 0x10000;
    last_hp_resolve_ms_ = 0;
    last_position_resolve_ms_ = 0;
    last_sp_resolve_ms_ = 0;
    last_sp_scan_ms_ = 0;
    last_entity_read_ms_ = 0;
    last_window_lookup_ms_ = 0;
    original_words_.clear();
    cached_entities_.clear();
    UpdateGameWindow();

    error = write_access_ ? "Baglanti kuruldu (okuma/yazma)"
                          : "Baglanti kuruldu (salt okunur; yazma ozellikleri kapali)";
    return true;
}

void ExternalMemoryBridge::Disconnect() {
    if (reader_.IsOpen()) RestoreAll();
    reader_.Close();
    pid_ = 0;
    write_access_ = false;
    game_window_ = nullptr;
    module_ = ModuleInfo{};
    hp_object_ = 0;
    hp_value_address_ = 0;
    position_base_ = 0;
    sp_address_ = 0;
    sp_candidates_.clear();
    sp_scan_cursor_ = 0x10000;
    cached_entities_.clear();
    original_words_.clear();
}

bool ExternalMemoryBridge::IsProcessAlive() const {
    if (!reader_.IsOpen() || reader_.Handle() == nullptr) return false;
    return WaitForSingleObject(reader_.Handle(), 0) == WAIT_TIMEOUT;
}

bool ExternalMemoryBridge::ResolveSpec(const PointerSpec& spec, std::uintptr_t& address) const {
    address = 0;
    if (!spec.enabled || module_.base == 0) return false;
    std::uintptr_t cursor = 0;
    if (!AddOffset(module_.base, spec.base_rva, cursor) || cursor == 0) return false;

    for (const std::uint32_t offset : spec.offsets) {
        std::uintptr_t pointer = 0;
        if (!reader_.ReadPointer(cursor, pointer) || pointer == 0) return false;
        std::uintptr_t next = 0;
        if (!AddOffset(pointer, offset, next) || next == 0) return false;
        if (!reader_.IsReadable(next, 1)) return false;
        cursor = next;
    }
    if (!reader_.IsReadable(cursor, 1)) return false;
    address = cursor;
    return true;
}

bool ExternalMemoryBridge::ReadAsciiPair(std::uintptr_t address, std::uint32_t capacity,
                                         std::int32_t& value,
                                         std::int32_t& maximum,
                                         bool& has_maximum) const {
    value = 0;
    maximum = 0;
    has_maximum = false;
    if (address == 0 || capacity == 0) return false;
    const std::size_t length = std::min<std::size_t>(capacity, kMaxAsciiCapacity);
    char buffer[kMaxAsciiCapacity + 1] = {};
    if (!reader_.ReadBytes(address, buffer, length)) return false;
    buffer[length] = '\0';

    std::size_t used = 0;
    while (used < length && buffer[used] != '\0') {
        if (!IsPrintableAscii(static_cast<unsigned char>(buffer[used]))) return false;
        ++used;
    }
    if (used == 0 || used >= length) return false;

    AsciiValue parsed{};
    if (!ParseAsciiValue(buffer, used, parsed)) return false;
    if (parsed.value < 0 || parsed.maximum < 0) return false;
    value = parsed.value;
    maximum = parsed.maximum;
    has_maximum = parsed.has_maximum;
    return true;
}

bool ExternalMemoryBridge::ReadValue(std::uintptr_t address, ValueType type,
                                     std::uint32_t ascii_capacity,
                                     std::int32_t& value,
                                     std::int32_t& maximum,
                                     bool& has_maximum) const {
    value = 0;
    maximum = 0;
    has_maximum = false;
    if (type == ValueType::Ascii) {
        return ReadAsciiPair(address, ascii_capacity, value, maximum, has_maximum);
    }
    if (type == ValueType::Int32) {
        std::int32_t raw = 0;
        if (!reader_.Read(address, raw)) return false;
        value = raw;
        return true;
    }
    if (type == ValueType::UInt32) {
        std::uint32_t raw = 0;
        if (!reader_.Read(address, raw) || raw > 0x7FFFFFFFu) return false;
        value = static_cast<std::int32_t>(raw);
        return true;
    }
    float raw = 0.0F;
    if (!reader_.Read(address, raw) || !std::isfinite(raw)) return false;
    if (raw < static_cast<float>(std::numeric_limits<std::int32_t>::min()) ||
        raw > static_cast<float>(std::numeric_limits<std::int32_t>::max())) {
        return false;
    }
    value = static_cast<std::int32_t>(raw);
    return true;
}

bool ExternalMemoryBridge::ReadBoundedName(std::uintptr_t address, std::uint32_t capacity,
                                           std::string& name) const {
    name.clear();
    if (address == 0 || capacity == 0) return false;
    const std::size_t length = std::min<std::size_t>(capacity, 96);
    char buffer[97] = {};
    if (!reader_.ReadBytes(address, buffer, length)) return false;
    buffer[length] = '\0';

    std::size_t used = 0;
    while (used < length && buffer[used] != '\0') {
        const unsigned char ch = static_cast<unsigned char>(buffer[used]);
        if (!IsPrintableAscii(ch)) return false;
        ++used;
    }
    while (used > 0 && buffer[used - 1] == ' ') --used;
    if (used == 0 || used >= length) return false;
    name.assign(buffer, used);
    return true;
}

bool ExternalMemoryBridge::ResolveHp(std::uint64_t now_ms) {
    if (hp_object_ != 0 && hp_value_address_ != 0) return true;
    if (last_hp_resolve_ms_ != 0 && now_ms - last_hp_resolve_ms_ < 500) return false;
    last_hp_resolve_ms_ = now_ms;

    std::uintptr_t object = 0;
    if (!ResolveSpec(profile_.hp_chain, object)) {
        hp_object_ = 0;
        hp_value_address_ = 0;
        return false;
    }
    std::uintptr_t value_address = 0;
    if (!AddOffset(object, profile_.hp_offset, value_address)) return false;

    std::int32_t hp = 0;
    std::int32_t maximum = 0;
    bool has_maximum = false;
    if (!ReadValue(value_address, profile_.hp_type, profile_.hp_ascii_capacity,
                   hp, maximum, has_maximum)) {
        hp_object_ = 0;
        hp_value_address_ = 0;
        return false;
    }
    if (hp < 0 || (has_maximum && (maximum < 0 || hp > maximum))) {
        hp_object_ = 0;
        hp_value_address_ = 0;
        return false;
    }

    hp_object_ = object;
    hp_value_address_ = value_address;
    return true;
}

bool ExternalMemoryBridge::ResolvePosition(std::uint64_t now_ms) {
    if (position_base_ != 0) return true;
    if (last_position_resolve_ms_ != 0 && now_ms - last_position_resolve_ms_ < 750) return false;
    last_position_resolve_ms_ = now_ms;

    std::uintptr_t base = 0;
    if (!ResolveSpec(profile_.position_chain, base)) {
        position_base_ = 0;
        return false;
    }
    std::uintptr_t x_address = 0;
    std::uintptr_t y_address = 0;
    if (!AddOffset(base, profile_.position_x_offset, x_address) ||
        !AddOffset(base, profile_.position_y_offset, y_address)) {
        position_base_ = 0;
        return false;
    }
    float x = 0.0F;
    float y = 0.0F;
    if (!reader_.Read(x_address, x) || !reader_.Read(y_address, y) ||
        !std::isfinite(x) || !std::isfinite(y) ||
        std::fabs(x) > 1000000.0F || std::fabs(y) > 1000000.0F) {
        position_base_ = 0;
        return false;
    }
    position_base_ = base;
    return true;
}

bool ExternalMemoryBridge::ValidateSpAddress(std::uintptr_t address,
                                             std::int32_t& current,
                                             std::int32_t& maximum) const {
    current = 0;
    maximum = 0;
    if (address == 0 || address == hp_value_address_) return false;
    bool has_maximum = false;
    if (!ReadAsciiPair(address, profile_.sp_ascii_capacity, current, maximum, has_maximum)) {
        return false;
    }
    if (!has_maximum || maximum <= 0 || current < 0 || current > maximum) return false;
    if (maximum > 100000000) return false;
    return true;
}

bool ExternalMemoryBridge::ResolveAobSp() {
    if (profile_.sp_aob.empty() || module_.base == 0) return false;
    CompiledPattern pattern{};
    std::string error;
    if (!PatternScanner::Compile(profile_.sp_aob, pattern, error)) return false;

    std::uintptr_t match = 0;
    PatternScanner scanner;
    if (!scanner.FindInModule(reader_, module_, pattern, match, error)) return false;

    std::uintptr_t operand = 0;
    if (!AddOffset(match, profile_.sp_aob_offset, operand)) return false;
    std::uintptr_t base = 0;
    if (profile_.sp_aob_relative) {
        std::int32_t displacement = 0;
        if (!reader_.Read(operand, displacement)) return false;
        std::uintptr_t next = 0;
        if (!AddOffset(operand, static_cast<std::uint32_t>(sizeof(displacement)), next)) {
            return false;
        }
        if (displacement >= 0) {
            if (!AddOffset(next, static_cast<std::uint32_t>(displacement), base)) return false;
        } else {
            const std::uint32_t magnitude = static_cast<std::uint32_t>(-(static_cast<std::int64_t>(displacement)));
            if (next < magnitude) return false;
            base = next - magnitude;
        }
    } else {
        std::uint32_t absolute = 0;
        if (!reader_.Read(operand, absolute) || absolute == 0) return false;
        base = static_cast<std::uintptr_t>(absolute);
    }

    std::uintptr_t offset_candidate = 0;
    std::int32_t current = 0;
    std::int32_t maximum = 0;
    if (ValidateSpAddress(base, current, maximum)) {
        sp_address_ = base;
        last_dynamic_sp_ = base;
        return true;
    }
    if (AddOffset(base, profile_.sp_offset, offset_candidate) &&
        ValidateSpAddress(offset_candidate, current, maximum)) {
        sp_address_ = offset_candidate;
        last_dynamic_sp_ = offset_candidate;
        return true;
    }
    return false;
}

void ExternalMemoryBridge::ScanSpCandidates(std::uint64_t now_ms) {
    last_sp_scan_ms_ = now_ms;

    std::int32_t hp_current = 0;
    std::int32_t hp_maximum = 0;
    bool hp_has_maximum = false;
    if (hp_value_address_ != 0) {
        ReadAsciiPair(hp_value_address_, profile_.hp_ascii_capacity,
                      hp_current, hp_maximum, hp_has_maximum);
    }

    std::vector<SpCandidate> found;
    std::size_t budget = kSpScanBudget;
    std::uintptr_t current = sp_scan_cursor_;
    if (current < 0x10000 || current >= 0x7FFE0000u) current = 0x10000;
    while (current < 0x7FFE0000u && budget > 0 && found.size() < 96) {
        MEMORY_BASIC_INFORMATION information{};
        if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(current),
                           &information, sizeof(information)) != sizeof(information)) {
            break;
        }
        const std::uintptr_t region_base =
            reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        if (information.RegionSize > std::numeric_limits<std::size_t>::max()) break;
        const std::size_t region_size = static_cast<std::size_t>(information.RegionSize);
        if (region_size == 0 || region_base > std::numeric_limits<std::uintptr_t>::max() - region_size) {
            break;
        }
        const std::uintptr_t region_end = region_base + region_size;
        if (region_end <= current) break;

        const bool writable_heap =
            information.State == MEM_COMMIT &&
            information.Type == MEM_PRIVATE &&
            MemoryReader::IsWritableProtection(information.Protect);
        if (writable_heap && region_size >= 4096 && region_size <= 64u * 1024u * 1024u &&
            current >= region_base && current < region_end) {
            const std::size_t available = std::min<std::size_t>(region_end - current, budget);
            std::size_t offset = 0;
            while (offset < available && found.size() < 96) {
                const std::size_t wanted = std::min(kSpScanChunk + kSpScanOverlap,
                                                    available - offset);
                std::vector<std::uint8_t> buffer(wanted);
                const std::uintptr_t read_address = current + offset;
                if (reader_.ReadBytes(read_address, buffer.data(), buffer.size())) {
                    const std::size_t limit = std::min(kSpScanChunk, available - offset);
                    for (std::size_t i = 0; i < limit && found.size() < 96;) {
                        if (buffer[i] < '0' || buffer[i] > '9') {
                            ++i;
                            continue;
                        }
                        const std::size_t start = i;
                        std::uint32_t first = 0;
                        std::size_t digits = 0;
                        while (i < wanted && buffer[i] >= '0' && buffer[i] <= '9' && digits < 10) {
                            first = first * 10u + static_cast<std::uint32_t>(buffer[i] - '0');
                            ++i;
                            ++digits;
                        }
                        while (i < wanted && buffer[i] == ' ') ++i;
                        if (i >= wanted || buffer[i] != '/') {
                            i = start + 1;
                            continue;
                        }
                        ++i;
                        while (i < wanted && buffer[i] == ' ') ++i;
                        std::uint32_t second = 0;
                        digits = 0;
                        while (i < wanted && buffer[i] >= '0' && buffer[i] <= '9' && digits < 10) {
                            second = second * 10u + static_cast<std::uint32_t>(buffer[i] - '0');
                            ++i;
                            ++digits;
                        }
                        if (digits == 0 || (i < wanted && buffer[i] != '\0' && buffer[i] != ' ' &&
                                            buffer[i] != '\r' && buffer[i] != '\n')) {
                            i = start + 1;
                            continue;
                        }
                        if (second == 0 || second > 100000000u || first > second) {
                            i = start + 1;
                            continue;
                        }

                        SpCandidate candidate{};
                        candidate.address = read_address + start;
                        candidate.current = static_cast<std::int32_t>(first);
                        candidate.maximum = static_cast<std::int32_t>(second);
                        candidate.hits = 1;
                        candidate.last_seen_ms = now_ms;
                        candidate.score = 1;
                        if (candidate.address == hp_value_address_) {
                            i = start + 1;
                            continue;
                        }
                        if (!hp_has_maximum || second != static_cast<std::uint32_t>(hp_maximum)) {
                            candidate.score += 4;
                        }
                        if (second < static_cast<std::uint32_t>(hp_maximum)) candidate.score += 2;
                        if (first < second) candidate.score += 1;
                        if (candidate.address == last_dynamic_sp_) candidate.score += 8;
                        found.push_back(candidate);
                        i = start + 1;
                    }
                }
                if (available <= kSpScanChunk) break;
                offset += kSpScanChunk;
            }
            budget -= std::min(budget, available);
        }
        current = region_end;
    }
    sp_scan_cursor_ = current < 0x7FFE0000u ? current : 0x10000;

    for (const SpCandidate& candidate : found) {
        auto existing = std::find_if(sp_candidates_.begin(), sp_candidates_.end(),
                                     [&](const SpCandidate& item) {
                                         return item.address == candidate.address;
                                     });
        if (existing != sp_candidates_.end()) {
            existing->hits = std::min(existing->hits + 1, 1000);
            existing->current = candidate.current;
            existing->maximum = candidate.maximum;
            existing->score = std::max(existing->score, candidate.score) + 1;
            existing->last_seen_ms = now_ms;
        } else {
            sp_candidates_.push_back(candidate);
        }
    }

    sp_candidates_.erase(
        std::remove_if(sp_candidates_.begin(), sp_candidates_.end(),
                       [&](const SpCandidate& candidate) {
                           return now_ms - candidate.last_seen_ms > 30000;
                       }),
        sp_candidates_.end());
    std::sort(sp_candidates_.begin(), sp_candidates_.end(),
              [](const SpCandidate& left, const SpCandidate& right) {
                  if (left.score != right.score) return left.score > right.score;
                  return left.hits > right.hits;
              });
    if (sp_candidates_.size() > 128) sp_candidates_.resize(128);
}

bool ExternalMemoryBridge::ResolveSp(std::uint64_t now_ms) {
    if (sp_address_ != 0) {
        std::int32_t current = 0;
        std::int32_t maximum = 0;
        if (ValidateSpAddress(sp_address_, current, maximum)) return true;
        sp_address_ = 0;
    }
    if (last_sp_resolve_ms_ != 0 && now_ms - last_sp_resolve_ms_ < 400) return false;
    last_sp_resolve_ms_ = now_ms;

    if (profile_.sp_chain.enabled) {
        std::uintptr_t base = 0;
        if (ResolveSpec(profile_.sp_chain, base)) {
            std::int32_t current = 0;
            std::int32_t maximum = 0;
            std::uintptr_t offset_candidate = 0;
            if (AddOffset(base, profile_.sp_offset, offset_candidate) &&
                ValidateSpAddress(offset_candidate, current, maximum)) {
                sp_address_ = offset_candidate;
                last_dynamic_sp_ = offset_candidate;
                return true;
            }
            if (ValidateSpAddress(base, current, maximum)) {
                sp_address_ = base;
                last_dynamic_sp_ = base;
                return true;
            }
        }
    }

    if (hp_object_ != 0) {
        std::uintptr_t candidate = 0;
        if (AddOffset(hp_object_, profile_.sp_offset, candidate)) {
            std::int32_t current = 0;
            std::int32_t maximum = 0;
            if (ValidateSpAddress(candidate, current, maximum)) {
                sp_address_ = candidate;
                last_dynamic_sp_ = candidate;
                return true;
            }
        }
    }

    if (!profile_.sp_aob.empty() && now_ms - last_sp_scan_ms_ >= 5000 && ResolveAobSp()) {
        return true;
    }

    if (!profile_.sp_dynamic_scan) return false;
    if (now_ms - last_sp_scan_ms_ >= 4000 || sp_candidates_.empty()) {
        ScanSpCandidates(now_ms);
    }
    for (const SpCandidate& candidate : sp_candidates_) {
        std::int32_t current = 0;
        std::int32_t maximum = 0;
        if (ValidateSpAddress(candidate.address, current, maximum)) {
            sp_address_ = candidate.address;
            last_dynamic_sp_ = candidate.address;
            return true;
        }
    }
    return false;
}

void ExternalMemoryBridge::ReadEntities(GameFrame& frame) {
    frame.entities.clear();
    if (!profile_.entities.enabled || profile_.entities.count == 0 ||
        profile_.entities.stride == 0) {
        return;
    }
    const std::uint32_t count = std::min(profile_.entities.count, kMaxEntityCount);
    std::uintptr_t list_base = 0;
    if (!ResolveSpec(profile_.entities.list_chain, list_base)) return;

    for (std::uint32_t i = 0; i < count && frame.entities.size() < 512; ++i) {
        const std::uint64_t offset64 = static_cast<std::uint64_t>(i) *
                                      static_cast<std::uint64_t>(profile_.entities.stride);
        if (offset64 > 0xFFFFFFFFull) break;
        std::uintptr_t slot = 0;
        if (!AddOffset(list_base, static_cast<std::uint32_t>(offset64), slot)) break;
        if (!AddOffset(slot, profile_.entities.slot_offset, slot)) break;

        std::uintptr_t entity_address = 0;
        if (profile_.entities.stride <= 8) {
            std::uint32_t pointer = 0;
            if (!reader_.Read(slot, pointer) || pointer == 0) continue;
            entity_address = static_cast<std::uintptr_t>(pointer);
        } else {
            entity_address = slot;
        }
        if (entity_address == 0 || !reader_.IsReadable(entity_address, 4)) continue;

        float x = 0.0F;
        float y = 0.0F;
        std::uintptr_t x_address = 0;
        std::uintptr_t y_address = 0;
        if (!AddOffset(entity_address, profile_.entities.x_offset, x_address) ||
            !AddOffset(entity_address, profile_.entities.y_offset, y_address) ||
            !reader_.Read(x_address, x) || !reader_.Read(y_address, y) ||
            !std::isfinite(x) || !std::isfinite(y) ||
            std::fabs(x) > 1000000.0F || std::fabs(y) > 1000000.0F) {
            continue;
        }
        if (x == 0.0F && y == 0.0F) continue;

        Entity entity{};
        entity.address = entity_address;
        entity.x_offset = profile_.entities.x_offset;
        entity.y_offset = profile_.entities.y_offset;
        entity.x = x;
        entity.y = y;
        entity.distance = Distance2D(frame.player.x, frame.player.y, x, y);

        std::uint32_t type = 0;
        std::uintptr_t type_address = 0;
        if (AddOffset(entity_address, profile_.entities.type_offset, type_address)) {
            reader_.Read(type_address, type);
        }
        if (type == profile_.entities.metin_type) entity.kind = EntityKind::Metin;
        else if (type == profile_.entities.boss_type) entity.kind = EntityKind::Boss;
        else if (type == profile_.entities.npc_type) entity.kind = EntityKind::Npc;
        else if (type == profile_.entities.player_type) entity.kind = EntityKind::Player;
        else if (type == profile_.entities.monster_type) entity.kind = EntityKind::Monster;
        else entity.kind = EntityKind::Unknown;

        std::uint32_t vid = 0;
        std::uintptr_t vid_address = 0;
        if (AddOffset(entity_address, profile_.entities.vid_offset, vid_address)) {
            reader_.Read(vid_address, vid);
        }
        entity.id = vid != 0 ? vid : static_cast<std::uint64_t>(entity_address);

        std::uintptr_t name_address = 0;
        if (AddOffset(entity_address, profile_.entities.name_offset, name_address)) {
            ReadBoundedName(name_address, profile_.entities.name_capacity, entity.name);
        }
        if (entity.name.empty()) {
            entity.name = std::string(EntityKindName(entity.kind)) + " #" +
                          std::to_string(static_cast<unsigned long long>(entity.id));
        }

        std::uintptr_t hp_address = 0;
        std::uintptr_t max_hp_address = 0;
        std::uint32_t hp = 0;
        std::uint32_t max_hp = 0;
        if (AddOffset(entity_address, profile_.entities.hp_offset, hp_address)) {
            reader_.Read(hp_address, hp);
        }
        if (AddOffset(entity_address, profile_.entities.max_hp_offset, max_hp_address)) {
            reader_.Read(max_hp_address, max_hp);
        }
        entity.hp = hp <= 0x7FFFFFFFu ? static_cast<std::int32_t>(hp) : 0;
        entity.max_hp = max_hp <= 0x7FFFFFFFu ? static_cast<std::int32_t>(max_hp) : 0;
        frame.entities.push_back(std::move(entity));
    }
}

void ExternalMemoryBridge::UpdateIdentity(PlayerFrame& player) {
    if (!profile_.identity.has_name && !profile_.identity.has_level &&
        !profile_.identity.has_job) {
        if (player.name.empty() && game_window_ != nullptr) {
            wchar_t title[128] = {};
            if (GetWindowTextW(game_window_, title, static_cast<int>(std::size(title))) > 0) {
                const std::string candidate = WideToUtf8(title);
                if (!candidate.empty() && candidate != "Metin2" &&
                    candidate.find("metin2client") == std::string::npos) {
                    player.name = candidate;
                }
            }
        }
        return;
    }
    if (hp_object_ == 0) return;

    if (profile_.identity.has_name) {
        std::uintptr_t address = 0;
        std::string name;
        if (AddOffset(hp_object_, profile_.identity.name_offset, address) &&
            ReadBoundedName(address, profile_.identity.name_capacity, name)) {
            player.name = name;
        }
    }
    if (profile_.identity.has_level) {
        std::uintptr_t address = 0;
        std::uint32_t level = 0;
        if (AddOffset(hp_object_, profile_.identity.level_offset, address) &&
            reader_.Read(address, level) && level <= 255) {
            player.level = level;
        }
    }
    if (profile_.identity.has_job) {
        std::uintptr_t address = 0;
        std::uint32_t job = 0;
        if (AddOffset(hp_object_, profile_.identity.job_offset, address) &&
            reader_.Read(address, job) && job <= 1000) {
            player.job = "Meslek #" + std::to_string(job);
        }
    }
    player.identity_valid = !player.name.empty() || player.level != 0;
}

void ExternalMemoryBridge::UpdateGameWindow() {
    if (pid_ == 0) {
        game_window_ = nullptr;
        return;
    }
    if (game_window_ != nullptr && IsWindow(game_window_)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(game_window_, &pid);
        if (pid == pid_) return;
    }
    game_window_ = FindMainWindow(pid_);
}

bool ExternalMemoryBridge::Poll(GameFrame& frame) {
    if (!IsConnected() || !IsProcessAlive()) return false;
    const std::uint64_t now = TickMs();
    frame.connected = true;
    frame.reconnecting = false;
    frame.pid = pid_;
    frame.selected_pid = pid_;
    frame.module_base = static_cast<std::uint32_t>(module_.base);
    frame.module_name = WideToUtf8(module_.name);
    frame.read_write = write_access_;
    frame.tick_ms = now;
    frame.connection_text = write_access_ ? "Bagli (R/W)" : "Bagli (salt okunur)";

    if (now - last_window_lookup_ms_ >= 500) {
        last_window_lookup_ms_ = now;
        UpdateGameWindow();
    }

    PlayerFrame player = frame.player;
    player.write_access = write_access_;
    player.valid = false;

    if (ResolveHp(now)) {
        std::int32_t hp = 0;
        std::int32_t maximum = 0;
        bool has_maximum = false;
        if (ReadValue(hp_value_address_, profile_.hp_type, profile_.hp_ascii_capacity,
                      hp, maximum, has_maximum)) {
            if (profile_.hp_type != ValueType::Ascii && !has_maximum) {
                std::uintptr_t max_address = 0;
                std::int32_t max_value = 0;
                if (AddOffset(hp_object_, profile_.hp_max_offset, max_address) &&
                    ReadValue(max_address, profile_.hp_type, profile_.hp_ascii_capacity,
                              max_value, maximum, has_maximum)) {
                    maximum = max_value;
                    has_maximum = true;
                }
            }
            if (!has_maximum) maximum = hp;
            if (maximum >= hp && hp >= 0) {
                player.hp = hp;
                player.max_hp = maximum;
                player.hp_valid = true;
                player.valid = true;
                player.hp_address = hp_value_address_;
            }
        }
        if (!player.hp_valid) {
            hp_object_ = 0;
            hp_value_address_ = 0;
        }
    } else {
        player.hp_valid = false;
    }

    if (ResolvePosition(now)) {
        std::uintptr_t x_address = 0;
        std::uintptr_t y_address = 0;
        float x = 0.0F;
        float y = 0.0F;
        if (AddOffset(position_base_, profile_.position_x_offset, x_address) &&
            AddOffset(position_base_, profile_.position_y_offset, y_address) &&
            reader_.Read(x_address, x) && reader_.Read(y_address, y) &&
            std::isfinite(x) && std::isfinite(y) &&
            std::fabs(x) <= 1000000.0F && std::fabs(y) <= 1000000.0F) {
            player.x = x;
            player.y = y;
            player.position_valid = true;
            player.valid = true;
            player.position_address = position_base_;
            if (profile_.position_z_offset != 0) {
                std::uintptr_t z_address = 0;
                float z = 0.0F;
                if (AddOffset(position_base_, profile_.position_z_offset, z_address) &&
                    reader_.Read(z_address, z) && std::isfinite(z)) {
                    player.z = z;
                }
            }
        } else {
            position_base_ = 0;
            player.position_valid = false;
        }
    } else {
        player.position_valid = false;
    }

    if (ResolveSp(now)) {
        std::int32_t sp = 0;
        std::int32_t maximum = 0;
        bool has_maximum = false;
        if (ReadValue(sp_address_, profile_.sp_type, profile_.sp_ascii_capacity,
                      sp, maximum, has_maximum)) {
            if (profile_.sp_type != ValueType::Ascii && !has_maximum) {
                std::uintptr_t max_address = 0;
                std::int32_t max_value = 0;
                const std::uintptr_t sp_base = hp_object_ != 0 ? hp_object_ : sp_address_;
                if (AddOffset(sp_base, profile_.sp_max_offset, max_address) &&
                    ReadValue(max_address, profile_.sp_type, profile_.sp_ascii_capacity,
                              max_value, maximum, has_maximum)) {
                    maximum = max_value;
                    has_maximum = true;
                }
            }
            if (!has_maximum) maximum = sp;
            if (maximum >= sp && sp >= 0) {
                player.sp = sp;
                player.max_sp = maximum;
                player.sp_valid = true;
                player.sp_address = sp_address_;
                frame.sp_status = profile_.sp_dynamic_scan
                                      ? "SP dinamik cozuldu: " + FormatAddress(sp_address_)
                                      : "SP bagli: " + FormatAddress(sp_address_);
            }
        } else {
            sp_address_ = 0;
            player.sp_valid = false;
            frame.sp_status = "SP okunamadi; uygulama acik kalacak ve yeniden denenecek";
        }
    } else {
        player.sp_valid = false;
        frame.sp_status = profile_.sp_dynamic_scan
                              ? "SP dinamik taraniyor (HP/konum etkilenmez)"
                              : "SP yapilandirilmadi";
    }

    UpdateIdentity(player);
    frame.player = player;
    if (player.valid) frame.last_success_ms = now;

    if (now - last_entity_read_ms_ >= 100) {
        last_entity_read_ms_ = now;
        ReadEntities(frame);
        cached_entities_ = frame.entities;
    } else {
        frame.entities = cached_entities_;
    }
    return player.valid;
}

bool ExternalMemoryBridge::WriteUInt32(std::uintptr_t address, std::uint32_t value,
                                       std::string& message) {
    if (!write_access_) {
        message = "Salt okunur baglanti: yazma icin uygulamayi Yonetici calistirin";
        return false;
    }
    if (address == 0 || !reader_.WriteBytes(address, &value, sizeof(value))) {
        message = "Bellek yazma basarisiz, Win32 hata=" + std::to_string(reader_.LastError());
        return false;
    }
    return true;
}

bool ExternalMemoryBridge::WritePosition(float x, float y, std::string& message) {
    if (!profile_.position_writable) {
        message = "Konum yazma profilde kapali";
        return false;
    }
    if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 1000000.0F ||
        std::fabs(y) > 1000000.0F) {
        message = "Işınlanma koordinati gecersiz";
        return false;
    }
    if (!write_access_) {
        message = "Salt okunur baglanti: isinlanma icin Yonetici gerekli";
        return false;
    }
    if (position_base_ == 0 && !ResolvePosition(TickMs())) {
        message = "Konum pointer zinciri henuz cozulemedi";
        return false;
    }
    std::uintptr_t x_address = 0;
    std::uintptr_t y_address = 0;
    if (!AddOffset(position_base_, profile_.position_x_offset, x_address) ||
        !AddOffset(position_base_, profile_.position_y_offset, y_address)) {
        message = "Konum adresi x86 sinirini asti";
        return false;
    }
    std::string first;
    std::string second;
    const bool x_ok = WriteUInt32(x_address, [&]() {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &x, sizeof(bits));
        return bits;
    }(), first);
    const bool y_ok = WriteUInt32(y_address, [&]() {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &y, sizeof(bits));
        return bits;
    }(), second);
    if (!x_ok || !y_ok) {
        message = !first.empty() ? first : second;
        return false;
    }
    message = "Isinlanma yazildi";
    return true;
}

bool ExternalMemoryBridge::ResolveValueAddress(const PointerSpec& chain,
                                               std::uint32_t offset,
                                               std::uintptr_t fallback_base,
                                               std::uintptr_t& address) const {
    address = 0;
    std::uintptr_t base = 0;
    if (chain.enabled) {
        if (!ResolveSpec(chain, base)) return false;
    } else {
        if (fallback_base == 0) return false;
        base = fallback_base;
    }
    return AddOffset(base, offset, address);
}

bool ExternalMemoryBridge::SaveOriginal(std::uintptr_t address) {
    if (original_words_.find(address) != original_words_.end()) return true;
    std::uint32_t value = 0;
    if (!reader_.Read(address, value)) return false;
    original_words_.emplace(address, value);
    return true;
}

bool ExternalMemoryBridge::RestoreOriginal(std::uintptr_t address) {
    const auto it = original_words_.find(address);
    if (it == original_words_.end()) return true;
    std::string ignored;
    const bool ok = WriteUInt32(address, it->second, ignored);
    original_words_.erase(it);
    return ok;
}

bool ExternalMemoryBridge::WriteTypedValue(std::uintptr_t address, ValueType type,
                                           float value, std::string& message) {
    if (!std::isfinite(value)) {
        message = "Yazilacak deger sonlu degil";
        return false;
    }
    if (type == ValueType::Float32) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return WriteUInt32(address, bits, message);
    }
    if (value < 0.0F) {
        message = "Negatif deger bu alan icin desteklenmiyor";
        return false;
    }
    const std::uint32_t integer = static_cast<std::uint32_t>(value);
    return WriteUInt32(address, integer, message);
}

bool ExternalMemoryBridge::SetMovementSpeed(bool enabled, float value,
                                            std::string& message) {
    if (!profile_.movement_speed.configured) {
        message = "Hareket hizi ofseti config/host_profile.json icinde tanimli degil";
        return false;
    }
    std::uintptr_t address = 0;
    if (!ResolveValueAddress(profile_.movement_speed.chain,
                             profile_.movement_speed.value_offset,
                             hp_object_, address) || address == 0) {
        message = "Hareket hizi adresi henuz cozulemedi";
        return false;
    }
    if (!enabled) return RestoreOriginal(address);
    if (!SaveOriginal(address)) {
        message = "Hareket hizi orijinal degeri okunamadi";
        return false;
    }
    return WriteTypedValue(address, profile_.movement_speed.value_type, value, message);
}

bool ExternalMemoryBridge::SetAttackSpeed(bool enabled, float value,
                                          std::string& message) {
    if (!profile_.attack_speed.configured) {
        message = "Vurus hizi ofseti config/host_profile.json icinde tanimli degil";
        return false;
    }
    std::uintptr_t address = 0;
    if (!ResolveValueAddress(profile_.attack_speed.chain,
                             profile_.attack_speed.value_offset,
                             hp_object_, address) || address == 0) {
        message = "Vurus hizi adresi henuz cozulemedi";
        return false;
    }
    if (!enabled) return RestoreOriginal(address);
    if (!SaveOriginal(address)) {
        message = "Vurus hizi orijinal degeri okunamadi";
        return false;
    }
    return WriteTypedValue(address, profile_.attack_speed.value_type, value, message);
}

bool ExternalMemoryBridge::SetWallhack(bool enabled, std::string& message) {
    if (!profile_.wallhack.configured) {
        message = "Wallhack ofseti config/host_profile.json icinde tanimli degil";
        return false;
    }
    std::uintptr_t address = 0;
    if (!ResolveValueAddress(profile_.wallhack.chain,
                             profile_.wallhack.value_offset,
                             hp_object_, address) || address == 0) {
        message = "Wallhack adresi henuz cozulemedi";
        return false;
    }
    if (!enabled) return WriteUInt32(address, profile_.wallhack.off_value, message);
    if (!SaveOriginal(address)) {
        message = "Wallhack orijinal degeri okunamadi";
        return false;
    }
    return WriteUInt32(address, profile_.wallhack.on_value, message);
}

bool ExternalMemoryBridge::SetNoKnockback(bool enabled, std::string& message) {
    if (!profile_.no_knockback.configured) {
        message = "No-knockback ofseti config/host_profile.json icinde tanimli degil";
        return false;
    }
    std::uintptr_t address = 0;
    if (!ResolveValueAddress(profile_.no_knockback.chain,
                             profile_.no_knockback.value_offset,
                             hp_object_, address) || address == 0) {
        message = "No-knockback adresi henuz cozulemedi";
        return false;
    }
    if (!enabled) return WriteUInt32(address, profile_.no_knockback.off_value, message);
    if (!SaveOriginal(address)) {
        message = "No-knockback orijinal degeri okunamadi";
        return false;
    }
    return WriteUInt32(address, profile_.no_knockback.on_value, message);
}

bool ExternalMemoryBridge::PullEntity(const Entity& entity, float target_x, float target_y,
                                      std::string& message) {
    if (!write_access_) {
        message = "Cekme icin yazma erisimi gerekli";
        return false;
    }
    if (entity.address == 0) {
        message = "Varlik adresi gecersiz";
        return false;
    }
    std::uintptr_t x_address = 0;
    std::uintptr_t y_address = 0;
    if (!AddOffset(entity.address, entity.x_offset, x_address) ||
        !AddOffset(entity.address, entity.y_offset, y_address)) {
        message = "Varlik koordinat adresi tasmasi";
        return false;
    }
    std::string first;
    std::string second;
    std::uint32_t x_bits = 0;
    std::uint32_t y_bits = 0;
    std::memcpy(&x_bits, &target_x, sizeof(x_bits));
    std::memcpy(&y_bits, &target_y, sizeof(y_bits));
    const bool x_ok = WriteUInt32(x_address, x_bits, first);
    const bool y_ok = WriteUInt32(y_address, y_bits, second);
    if (!x_ok || !y_ok) {
        message = !first.empty() ? first : second;
        return false;
    }
    return true;
}


std::string ExternalMemoryBridge::DetectMapName() {
    if (!IsConnected() || !IsProcessAlive()) return std::string();

    struct MapSignature {
        const char* token;
        const char* key;
    };
    static constexpr MapSignature kSignatures[] = {
        {"metin2_map_a1", "shinsoo_1"},
        {"metin2_map_a3", "shinsoo_2"},
        {"metin2_map_b1", "chunjo_1"},
        {"metin2_map_b3", "chunjo_2"},
        {"metin2_map_c1", "jinno_1"},
        {"metin2_map_c3", "jinno_2"},
        {"map_n_threeway", "ork_vadisi"},
        {"metin2_map_n_desert_01", "yongbi_colu"},
        {"map_n_snowm_01", "sohan_dagi"},
        {"metin2_map_n_flame_01", "doyyumhwan"},
        {"metin2_map_spiderdungeon_02", "orumcek_2"},
        {"metin2_map_spiderdungeon", "orumcek_1"},
        {"metin2_map_deviltower1", "seytan_kulesi"},
        {"metin2_map_trent02", "kizil_orman"},
        {"metin2_map_trent", "hayalet_orman"},
        {"metin2_map_skipia_dungeon_02", "surgun_2"},
        {"metin2_map_skipia_dungeon_01", "surgun_1"},
        {"metin2_map_dawnmist_dungeon_01", "buyulu_orman"}
    };
    constexpr std::size_t kSignatureCount = sizeof(kSignatures) / sizeof(kSignatures[0]);
    int hits[kSignatureCount] = {};

    std::size_t budget = 256ull * 1024ull * 1024ull;
    std::uintptr_t current = 0x10000;
    while (current < 0x7FFE0000u && budget > 0) {
        MEMORY_BASIC_INFORMATION information{};
        if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(current),
                           &information, sizeof(information)) != sizeof(information)) {
            break;
        }
        if (information.RegionSize > std::numeric_limits<std::size_t>::max()) break;
        const std::uintptr_t base =
            reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        const std::size_t size = static_cast<std::size_t>(information.RegionSize);
        if (size == 0 || base > std::numeric_limits<std::uintptr_t>::max() - size) break;
        const std::uintptr_t end = base + size;
        if (end <= current) break;

        if (information.State == MEM_COMMIT &&
            MemoryReader::IsReadableProtection(information.Protect) &&
            size >= 4096 && size <= 64u * 1024u * 1024u &&
            current >= base && current < end) {
            const std::size_t available = std::min<std::size_t>(end - current, budget);
            constexpr std::size_t kChunk = 1024 * 1024;
            constexpr std::size_t kOverlap = 64;
            std::size_t offset = 0;
            while (offset < available) {
                const std::size_t wanted = std::min(kChunk + kOverlap, available - offset);
                std::vector<std::uint8_t> buffer(wanted);
                if (reader_.ReadBytes(current + offset, buffer.data(), buffer.size())) {
                    const std::string_view view(
                        reinterpret_cast<const char*>(buffer.data()), buffer.size());
                    for (std::size_t i = 0; i < kSignatureCount; ++i) {
                        const std::string_view token(kSignatures[i].token);
                        std::size_t position = 0;
                        while ((position = view.find(token, position)) != std::string_view::npos) {
                            const std::size_t after = position + token.size();
                            if (after < view.size() &&
                                (view[after] == '/' || view[after] == '\\')) {
                                ++hits[i];
                            }
                            position = after;
                        }
                    }
                }
                if (available <= kChunk) break;
                offset += kChunk;
            }
            budget -= std::min(budget, available);
        }
        current = end;
    }

    std::size_t best = 0;
    for (std::size_t i = 1; i < kSignatureCount; ++i) {
        if (hits[i] > hits[best]) best = i;
    }
    return hits[best] > 0 ? std::string(kSignatures[best].key) : std::string();
}

void ExternalMemoryBridge::RestoreAll() {
    if (!reader_.IsOpen()) {
        original_words_.clear();
        return;
    }
    for (const auto& entry : original_words_) {
        std::string ignored;
        WriteUInt32(entry.first, entry.second, ignored);
    }
    original_words_.clear();
}

} // namespace gmb::host
