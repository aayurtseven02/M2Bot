#ifndef GMB_SHARED_SNAPSHOT_H
#define GMB_SHARED_SNAPSHOT_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace gmb {

inline constexpr std::uint32_t kSharedMagic = 0x474D4231; // "GMB1"
inline constexpr std::uint32_t kSharedVersion = 1;
inline constexpr std::uint32_t kEventCapacity = 32;
inline constexpr std::uint32_t kMaxNameLength = 64;
inline constexpr std::uint32_t kInvalidOffset = 0xFFFFFFFFu;

enum class BridgeState : std::uint32_t {
    Stopped = 0,
    Starting = 1,
    Running = 2,
    Paused = 3,
    Retry = 4,
    Fallback = 5,
    Error = 6
};

enum class ChainSelection : std::uint32_t {
    Primary = 0,
    Fallback = 1
};

enum class CommandType : std::uint32_t {
    None = 0,
    Start = 1,
    Stop = 2,
    Resume = 3,
    Rescan = 4,
    UseFallback = 5,
    UsePrimary = 6,
    SetPollInterval = 7,
    SetValidation = 8,
    LoadConfig = 9,
    SaveConfig = 10,
    ClearLog = 11,
    SetLiveTail = 12,
    EmergencyStop = 13,
    Shutdown = 14,
    Ping = 15
};

enum class BridgeError : std::uint32_t {
    None = 0,
    NotConfigured = 1,
    ModuleNotFound = 2,
    PatternNotFound = 3,
    PointerInvalid = 4,
    MemoryNotReadable = 5,
    ReadFailed = 6,
    ValidationFailed = 7,
    ConfigError = 8,
    IpcError = 9,
    InternalError = 10
};

enum ValidationFailure : std::uint32_t {
    ValidationFailureNone = 0,
    ValidationFailureHp = 1u << 0,
    ValidationFailureSp = 1u << 1,
    ValidationFailurePosition = 1u << 2,
    ValidationFailureName = 1u << 3,
    ValidationFailureStale = 1u << 4
};

struct CreatureSnapshot {
    std::int32_t hp = 0;
    std::int32_t max_hp = 0;
    std::int32_t sp = 0;
    std::int32_t max_sp = 0;
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    std::uint32_t valid = 0;
    std::uint64_t sample_id = 0;
    std::uint64_t timestamp_ms = 0;
    char name[kMaxNameLength] = {};
};

struct ValidationRules {
    std::int32_t min_max_hp = 1;
    std::int32_t max_hp_limit = 100000000;
    std::int32_t min_max_sp = 0;
    std::int32_t max_sp_limit = 100000000;
    float max_abs_coordinate = 1000000.0F;
    std::uint32_t min_name_length = 1;
    std::uint32_t max_name_length = 32;
    std::uint32_t allow_dead = 1;
    std::uint32_t allow_hp_above_max = 0;
    std::uint32_t require_sp = 0;
    std::uint32_t require_name = 1;
    std::uint32_t require_z = 0;
    std::uint32_t reserved = 0;
};

struct RuntimeSettings {
    std::uint32_t poll_interval_ms = 100;
    std::uint32_t retry_base_delay_ms = 100;
    std::uint32_t retry_max_delay_ms = 5000;
    std::uint32_t failures_before_fallback = 3;
    std::uint32_t max_retries_before_error = 12;
    std::uint32_t required_valid_samples = 1;
    std::uint32_t live_log_tail = 1;
    std::uint32_t autostart = 1;
};

struct BridgeTelemetry {
    BridgeState state = BridgeState::Stopped;
    BridgeError last_error = BridgeError::None;
    ChainSelection chain = ChainSelection::Primary;
    std::uint32_t process_id = 0;
    std::uint32_t module_base = 0;
    std::uint32_t resolved_address = 0;
    std::uint32_t retry_count = 0;
    std::uint32_t consecutive_failures = 0;
    std::uint32_t validation_failures = 0;
    std::uint32_t sample_count = 0;
    std::uint64_t heartbeat_ms = 0;
    std::uint64_t last_valid_timestamp_ms = 0;
    CreatureSnapshot creature{};
    RuntimeSettings settings{};
    ValidationRules validation{};
    char module_name[64] = {};
    char status_text[160] = {};
};

struct SharedCommand {
    std::uint32_t id = 0;
    CommandType type = CommandType::None;
    std::int32_t argument = 0;
    RuntimeSettings settings{};
    ValidationRules validation{};
    char text[260] = {};
    std::uint32_t result_code = 0;
    char result_text[160] = {};
};

struct SharedEvent {
    std::uint64_t sequence = 0;
    std::uint64_t timestamp_ms = 0;
    std::uint32_t level = 0;
    char text[192] = {};
};

struct SharedEventSlot {
    std::int32_t sequence = 0;
    SharedEvent event{};
};

// Bu blok yalnizca sabit genislikli, isaretci icermeyen alanlardan olusur.
// x86 surec ile x86 DLL ayni yerlesimi gorur; surum alani farkli derlemeleri ayirir.
struct SharedBlock {
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint32_t struct_size = 0;
    std::int32_t sequence = 0;
    BridgeTelemetry telemetry{};
    std::int32_t command_sequence = 0;
    std::int32_t command_ack_sequence = 0;
    SharedCommand command{};
    std::int32_t event_sequence = 0;
    SharedEventSlot events[kEventCapacity]{};
};

static_assert(sizeof(std::uint32_t) == 4, "uint32_t dort bayt olmalidir");
static_assert(sizeof(BridgeState) == 4, "BridgeState ABI boyutu 4 olmalidir");
static_assert(std::is_standard_layout<CreatureSnapshot>::value, "CreatureSnapshot standart yerlesim olmalidir");
static_assert(std::is_trivially_copyable<CreatureSnapshot>::value, "CreatureSnapshot kopyalanabilir olmalidir");
static_assert(std::is_trivially_copyable<BridgeTelemetry>::value, "BridgeTelemetry kopyalanabilir olmalidir");
static_assert(std::is_trivially_copyable<SharedBlock>::value, "SharedBlock kopyalanabilir olmalidir");

inline const char* BridgeStateName(BridgeState state) {
    switch (state) {
    case BridgeState::Stopped: return "DURDURULDU";
    case BridgeState::Starting: return "BASLATILIYOR";
    case BridgeState::Running: return "GECERLI";
    case BridgeState::Paused: return "DURAKLATILDI";
    case BridgeState::Retry: return "RETRY";
    case BridgeState::Fallback: return "FALLBACK";
    case BridgeState::Error: return "HATA";
    default: return "BILINMIYOR";
    }
}

inline const char* ChainSelectionName(ChainSelection chain) {
    return chain == ChainSelection::Fallback ? "FALLBACK" : "ANA ZINCIR";
}

inline const char* BridgeErrorName(BridgeError error) {
    switch (error) {
    case BridgeError::None: return "Yok";
    case BridgeError::NotConfigured: return "Yapilandirma gerekli";
    case BridgeError::ModuleNotFound: return "Modul bulunamadi";
    case BridgeError::PatternNotFound: return "Pattern bulunamadi";
    case BridgeError::PointerInvalid: return "Pointer gecersiz";
    case BridgeError::MemoryNotReadable: return "Bellek sayfasi okunabilir degil";
    case BridgeError::ReadFailed: return "Bellek okumasi basarisiz";
    case BridgeError::ValidationFailed: return "Canli validasyon basarisiz";
    case BridgeError::ConfigError: return "Yapilandirma hatasi";
    case BridgeError::IpcError: return "IPC hatasi";
    case BridgeError::InternalError: return "Ic hata";
    default: return "Bilinmeyen hata";
    }
}

} // namespace gmb

#endif