#include "ipc_bridge.h"

#include <intrin.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "../../common/string_utils.h"

namespace gmb {
namespace {

constexpr wchar_t kMappingName[] = L"Local\\GameMemoryBridgeSuite.Shared.v1";
constexpr int kReadAttempts = 64;

template <typename T>
bool StableRead(const volatile T* source, const volatile std::int32_t* sequence, T& destination) {
    for (int attempt = 0; attempt < kReadAttempts; ++attempt) {
        const std::int32_t before = *sequence;
        if ((before & 1) != 0) {
            YieldProcessor();
            continue;
        }
        MemoryBarrier();
        destination = *const_cast<const T*>(source);
        MemoryBarrier();
        const std::int32_t after = *sequence;
        if (before == after && (after & 1) == 0) {
            return true;
        }
        YieldProcessor();
    }
    return false;
}

} // namespace

static_assert(sizeof(LONG) == 4, "Win32 LONG dort bayt olmalidir");

IpcBridge::~IpcBridge() {
    Close();
}

volatile LONG* IpcBridge::SequencePointer(std::int32_t* value) {
    static_assert(sizeof(std::int32_t) == sizeof(LONG), "Sequence boyutu LONG ile ayni olmalidir");
    return reinterpret_cast<volatile LONG*>(value);
}

volatile LONG* IpcBridge::SequencePointer(std::uint32_t* value) {
    static_assert(sizeof(std::uint32_t) == sizeof(LONG), "Sequence boyutu LONG ile ayni olmalidir");
    return reinterpret_cast<volatile LONG*>(value);
}

bool IpcBridge::CreateServer(std::string& error) {
    Close();
    server_ = true;
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                  static_cast<DWORD>(sizeof(SharedBlock)), kMappingName);
    if (mapping_ == nullptr) {
        error = "Paylasimli bellek olusturulamadi, Win32 hata=" + std::to_string(GetLastError());
        return false;
    }
    const DWORD creation_error = GetLastError();
    view_ = static_cast<SharedBlock*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0,
                                                    sizeof(SharedBlock)));
    if (view_ == nullptr) {
        error = "Paylasimli bellek eslenemedi, Win32 hata=" + std::to_string(GetLastError());
        Close();
        return false;
    }
    if (creation_error == ERROR_ALREADY_EXISTS) {
        error = "Baska bir GameMemoryBridge ornegi zaten calisiyor";
        Close();
        return false;
    }

    SharedBlock initial{};
    initial.version = kSharedVersion;
    initial.struct_size = static_cast<std::uint32_t>(sizeof(SharedBlock));
    initial.telemetry.process_id = GetCurrentProcessId();
    *view_ = initial;
    MemoryBarrier();
    InterlockedExchange(SequencePointer(&view_->magic), static_cast<LONG>(kSharedMagic));
    return true;
}

bool IpcBridge::ConnectClient(std::string& error) {
    Close();
    server_ = false;
    mapping_ = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kMappingName);
    if (mapping_ == nullptr) {
        error = "GameMemoryBridge paylasimli bellegi bulunamadi";
        return false;
    }
    view_ = static_cast<SharedBlock*>(MapViewOfFile(mapping_, FILE_MAP_READ | FILE_MAP_WRITE,
                                                    0, 0, sizeof(SharedBlock)));
    if (view_ == nullptr) {
        error = "Paylasimli bellek istemcisi eslenemedi, Win32 hata=" + std::to_string(GetLastError());
        Close();
        return false;
    }
    if (view_->magic != kSharedMagic || view_->version != kSharedVersion ||
        view_->struct_size != sizeof(SharedBlock)) {
        error = "Paylasimli bellek surumu veya boyutu uyumsuz";
        Close();
        return false;
    }
    next_command_id_ = static_cast<std::uint32_t>(GetTickCount64());
    return true;
}

void IpcBridge::Close() {
    if (view_ != nullptr) {
        UnmapViewOfFile(view_);
        view_ = nullptr;
    }
    if (mapping_ != nullptr) {
        CloseHandle(mapping_);
        mapping_ = nullptr;
    }
    server_ = false;
}

bool IpcBridge::PublishTelemetry(const BridgeTelemetry& telemetry) {
    if (view_ == nullptr || !server_) return false;
    InterlockedIncrement(SequencePointer(&view_->sequence));
    MemoryBarrier();
    view_->telemetry = telemetry;
    MemoryBarrier();
    InterlockedIncrement(SequencePointer(&view_->sequence));
    return true;
}

bool IpcBridge::ReadTelemetry(BridgeTelemetry& telemetry) const {
    if (view_ == nullptr || view_->magic != kSharedMagic) return false;
    return StableRead(&view_->telemetry, &view_->sequence, telemetry);
}

bool IpcBridge::PollCommand(SharedCommand& command, std::uint32_t& sequence) const {
    if (view_ == nullptr || !server_) return false;
    const std::int32_t current = view_->command_sequence;
    const std::int32_t acknowledged = view_->command_ack_sequence;
    if (current == acknowledged) return false;

    MemoryBarrier();
    SharedCommand copy = view_->command;
    MemoryBarrier();
    if (copy.id == 0) return false;
    command = copy;
    sequence = static_cast<std::uint32_t>(current);
    return true;
}

bool IpcBridge::AcknowledgeCommand(std::uint32_t sequence, std::uint32_t result_code,
                                   const std::string& message) {
    if (view_ == nullptr || !server_) return false;
    view_->command.result_code = result_code;
    CopyString(view_->command.result_text, message);
    MemoryBarrier();
    InterlockedExchange(SequencePointer(&view_->command_ack_sequence),
                        static_cast<LONG>(sequence));
    return true;
}

bool IpcBridge::SendCommand(const SharedCommand& command, std::uint32_t timeout_ms,
                            std::string& message) {
    std::lock_guard<std::mutex> lock(command_mutex_);
    if (view_ == nullptr || server_) {
        message = "IPC bagli degil";
        return false;
    }

    const ULONGLONG start = GetTickCount64();
    while (view_->command_sequence != view_->command_ack_sequence) {
        if (GetTickCount64() - start >= timeout_ms) {
            message = "Onceki komut zaman asimina ugradi";
            return false;
        }
        Sleep(1);
    }

    SharedCommand outgoing = command;
    outgoing.id = ++next_command_id_;
    if (outgoing.id == 0) outgoing.id = ++next_command_id_;
    outgoing.result_code = 0;
    outgoing.result_text[0] = '\0';

    view_->command = outgoing;
    MemoryBarrier();
    const LONG sequence = InterlockedIncrement(SequencePointer(&view_->command_sequence));

    while (view_->command_ack_sequence != sequence) {
        if (GetTickCount64() - start >= timeout_ms) {
            message = "Komut DLL tarafindan zamaninda onaylanmadi";
            return false;
        }
        Sleep(1);
    }
    MemoryBarrier();
    message = view_->command.result_text;
    return view_->command.result_code == 0;
}

bool IpcBridge::AppendEvent(std::uint64_t timestamp_ms, std::uint32_t level,
                            const std::string& text) {
    if (view_ == nullptr || !server_) return false;
    const LONG index = InterlockedIncrement(SequencePointer(&view_->event_sequence)) - 1;
    SharedEventSlot& slot = view_->events[static_cast<std::uint32_t>(index) % kEventCapacity];

    InterlockedIncrement(SequencePointer(&slot.sequence));
    MemoryBarrier();
    slot.event = SharedEvent{};
    slot.event.sequence = static_cast<std::uint64_t>(index) + 1;
    slot.event.timestamp_ms = timestamp_ms;
    slot.event.level = level;
    CopyString(slot.event.text, text);
    MemoryBarrier();
    InterlockedIncrement(SequencePointer(&slot.sequence));
    return true;
}

bool IpcBridge::ReadEvents(std::uint64_t last_sequence,
                           std::vector<SharedEvent>& events) const {
    if (view_ == nullptr || view_->magic != kSharedMagic) return false;
    for (std::uint32_t i = 0; i < kEventCapacity; ++i) {
        const SharedEventSlot* slot = &view_->events[i];
        for (int attempt = 0; attempt < kReadAttempts; ++attempt) {
            const std::int32_t before = slot->sequence;
            if ((before & 1) != 0) {
                YieldProcessor();
                continue;
            }
            MemoryBarrier();
            SharedEvent copy = slot->event;
            MemoryBarrier();
            const std::int32_t after = slot->sequence;
            if (before == after && (after & 1) == 0) {
                if (copy.sequence > last_sequence && copy.text[0] != '\0') {
                    events.push_back(copy);
                }
                break;
            }
        }
    }
    std::sort(events.begin(), events.end(),
              [](const SharedEvent& left, const SharedEvent& right) {
                  return left.sequence < right.sequence;
              });
    return true;
}

} // namespace gmb