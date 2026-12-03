#include "monitor_thread.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../common/config.h"
#include "../common/string_utils.h"
#include "logging/file_logger.h"
#include "mapping/adapter_layer.h"
#include "mapping/data_mapper.h"
#include "memory/memory_reader.h"
#include "memory/module_resolver.h"
#include "memory/pattern_scanner.h"
#include "memory/pointer_chain.h"
#include "transport/ipc_bridge.h"
#include "validation/live_validator.h"
#include "validation/retry_policy.h"

namespace gmb {
namespace {

HMODULE g_module = nullptr;

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

std::string ModuleDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(g_module, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) {
        return std::string();
    }
    const std::filesystem::path path(buffer);
    return WideToUtf8(path.parent_path().wstring());
}

std::string DefaultConfigPath() {
    std::error_code ec;
    const std::filesystem::path current = std::filesystem::current_path(ec);
    if (!ec) {
        const std::filesystem::path candidate = current / "config" / "offsets_default.json";
        if (std::filesystem::exists(candidate, ec)) {
            return WideToUtf8(candidate.wstring());
        }
    }
    const std::string module_directory = ModuleDirectory();
    if (!module_directory.empty()) {
        const std::filesystem::path candidate =
            std::filesystem::u8path(module_directory) / "config" / "offsets_default.json";
        if (std::filesystem::exists(candidate, ec)) {
            return WideToUtf8(candidate.wstring());
        }
    }
    return std::string();
}

bool ValidRules(const ValidationRules& rules) {
    return rules.min_max_hp >= 0 && rules.max_hp_limit >= rules.min_max_hp &&
           rules.min_max_sp >= 0 && rules.max_sp_limit >= rules.min_max_sp &&
           std::isfinite(rules.max_abs_coordinate) && rules.max_abs_coordinate > 0.0F &&
           rules.min_name_length <= rules.max_name_length &&
           rules.max_name_length <= kMaxNameLength - 1;
}

class Monitor {
public:
    bool Start() {
        std::lock_guard<std::mutex> lock(lifecycle_mutex_);
        if (running_.load()) {
            return true;
        }
        stop_requested_.store(false);
        HANDLE thread = CreateThread(nullptr, 0, &Monitor::ThreadEntry, this, 0, nullptr);
        if (thread == nullptr) {
            return false;
        }
        CloseHandle(thread);
        return true;
    }

    void RequestStop() {
        stop_requested_.store(true);
        active_.store(false);
        wake_.notify_all();
    }

    bool StopAndWait(DWORD timeout_ms) {
        RequestStop();
        const ULONGLONG start = GetTickCount64();
        while (running_.load()) {
            if (GetTickCount64() - start >= timeout_ms) {
                return false;
            }
            Sleep(5);
        }
        return true;
    }

    bool IsRunning() const {
        return running_.load();
    }

private:
    static DWORD WINAPI ThreadEntry(LPVOID parameter) {
        Monitor* self = static_cast<Monitor*>(parameter);
        self->Run();
        return 0;
    }

    void Run() {
        running_.store(true);
        telemetry_ = BridgeTelemetry{};
        telemetry_.process_id = GetCurrentProcessId();
        telemetry_.state = BridgeState::Starting;

        std::string error;
        const std::string config_path = DefaultConfigPath();
        if (!config_path.empty()) {
            LoadConfiguration(config_path, false);
        } else {
            config_ = DefaultConfig();
            config_loaded_ = true;
            error = "Varsayilan config bulunamadi; guvenli varsayilanlar kullaniliyor";
            const std::string log_path = ResolveLogPath(config_.log_path);
            logger_.Open(log_path, error);
            retry_.Configure(config_.runtime);
            active_.store(config_.runtime.autostart != 0);
        }

        if (!reader_.Open(GetCurrentProcessId())) {
            error = "Mevcut surec bellek okuyucu icin acilamadi, Win32 hata=" +
                    std::to_string(reader_.LastError());
            Log(LogLevel::Error, error);
            telemetry_.last_error = BridgeError::InternalError;
            CopyString(telemetry_.status_text, error);
            active_.store(false);
        }

        if (!ipc_.CreateServer(error)) {
            Log(LogLevel::Error, error);
            reader_.Close();
            logger_.Close();
            running_.store(false);
            return;
        }
        Log(LogLevel::Info, "GameMemoryBridge DLL izleme servisi baslatildi (x86)");
        Publish(BridgeState::Starting, BridgeError::None, "IPC hazir");

        while (!stop_requested_.load()) {
            ProcessCommands();
            if (stop_requested_.load()) break;

            const std::uint64_t now = NowMs();
            if (active_.load() && !emergency_.load()) {
                if (!module_ready_ || module_dirty_) {
                    ResolveModuleBase(now);
                }
                if (module_ready_ && retry_.CanAttempt(static_cast<std::int64_t>(now))) {
                    SampleOnce(now);
                }
            }

            if (now - last_heartbeat_ms_ >= 200) {
                telemetry_.heartbeat_ms = now;
                telemetry_.settings = config_.runtime;
                telemetry_.validation = config_.validation;
                ipc_.PublishTelemetry(telemetry_);
                last_heartbeat_ms_ = now;
            }

            std::unique_lock<std::mutex> lock(wake_mutex_);
            wake_.wait_for(lock, std::chrono::milliseconds(10), [this]() {
                return stop_requested_.load();
            });
        }

        active_.store(false);
        telemetry_.state = BridgeState::Stopped;
        telemetry_.creature.valid = 0;
        telemetry_.heartbeat_ms = NowMs();
        CopyString(telemetry_.status_text, "Izleme durduruldu");
        ipc_.PublishTelemetry(telemetry_);
        Log(LogLevel::Info, "GameMemoryBridge DLL izleme servisi durdu");
        ipc_.Close();
        reader_.Close();
        logger_.Close();
        running_.store(false);
    }

    std::string ResolveLogPath(const std::string& configured) const {
        std::filesystem::path path = std::filesystem::u8path(configured);
        if (path.is_absolute()) return WideToUtf8(path.wstring());
        const std::string module_directory = ModuleDirectory();
        if (!module_directory.empty()) {
            path = std::filesystem::u8path(module_directory) / path;
            return WideToUtf8(path.wstring());
        }
        return WideToUtf8(path.wstring());
    }

    bool LoadConfiguration(const std::string& path, bool preserve_activity) {
        BridgeConfig loaded{};
        std::string error;
        if (!LoadConfigFromFile(path, loaded, error)) {
            Log(LogLevel::Error, "Config yuklenemedi: " + error);
            return false;
        }
        const bool was_active = active_.load();
        config_ = std::move(loaded);
        config_path_ = path;
        config_loaded_ = true;
        retry_.Configure(config_.runtime);
        retry_.Reset(ChainSelection::Primary);
        module_ready_ = false;
        module_dirty_ = true;
        valid_streak_ = 0;
        emergency_.store(false);
        active_.store(preserve_activity ? was_active : (config_.runtime.autostart != 0));
        telemetry_.settings = config_.runtime;
        telemetry_.validation = config_.validation;
        telemetry_.last_error = BridgeError::None;

        const std::string log_path = ResolveLogPath(config_.log_path);
        if (!logger_.Open(log_path, error)) {
            Log(LogLevel::Error, error);
            return false;
        }
        Log(LogLevel::Info, "Config yuklendi: " + path);
        return true;
    }

    void ResolveModuleBase(std::uint64_t now) {
        module_ready_ = false;
        module_dirty_ = false;
        module_base_ = 0;
        telemetry_.module_base = 0;
        telemetry_.resolved_address = 0;

        ModuleInfo module{};
        std::string error;
        if (!resolver_.FindModule(GetCurrentProcessId(), config_.module.name, module, error)) {
            ApplyFailure(BridgeError::ModuleNotFound, error, now);
            return;
        }

        std::uintptr_t base = 0;
        if (!config_.module.pattern.empty()) {
            CompiledPattern pattern{};
            if (!PatternScanner::Compile(config_.module.pattern, pattern, error)) {
                ApplyFailure(BridgeError::ConfigError, error, now);
                return;
            }
            std::uintptr_t match = 0;
            if (!scanner_.FindInModule(reader_, module, pattern, match, error)) {
                ApplyFailure(BridgeError::PatternNotFound, error, now);
                return;
            }
            if (!MemoryReader::AddOffset(match, config_.module.pattern_offset, base)) {
                ApplyFailure(BridgeError::PointerInvalid, "Pattern adresi tasma uretti", now);
                return;
            }
            if (config_.module.dereference_pattern != 0) {
                if (!reader_.ReadPointer(base, base) || base == 0) {
                    ApplyFailure(BridgeError::PointerInvalid, "Pattern dereference gecersiz", now);
                    return;
                }
            }
        } else {
            if (!MemoryReader::AddOffset(module.base, config_.module.base_rva, base) || base == 0) {
                ApplyFailure(BridgeError::PointerInvalid, "Modul base + RVA gecersiz", now);
                return;
            }
        }

        module_info_ = module;
        module_base_ = base;
        module_ready_ = true;
        telemetry_.module_base = static_cast<std::uint32_t>(base);
        CopyString(telemetry_.module_name, module.name.empty() ? config_.module.name
                                                              : WideToUtf8(module.name));
        Log(LogLevel::Info, std::string("Modul tabani cozuldu: ") + telemetry_.module_name +
                                 " base=0x" + Hex32(static_cast<std::uint32_t>(base)));
        Publish(active_.load() ? BridgeState::Starting : BridgeState::Paused,
                BridgeError::None, "Modul tabani hazir");
    }

    void SampleOnce(std::uint64_t now) {
        if (!reader_.IsOpen() && !reader_.Open(GetCurrentProcessId())) {
            ApplyFailure(BridgeError::InternalError,
                         "Bellek okuyucu acilamadi, Win32 hata=" + std::to_string(reader_.LastError()),
                         now);
            return;
        }
        const PointerChainConfig& chain = retry_.CurrentChain() == ChainSelection::Fallback
                                              ? config_.fallback
                                              : config_.primary;
        if (chain.enabled == 0) {
            ApplyFailure(BridgeError::NotConfigured,
                         retry_.CurrentChain() == ChainSelection::Fallback
                             ? "Fallback zinciri yapilandirilmamis"
                             : "Ana pointer zinciri yapilandirilmamis",
                         now);
            return;
        }

        PointerChainResult chain_result{};
        std::string error;
        if (!chain_resolver_.Resolve(chain, module_base_, reader_, chain_result, error)) {
            ApplyFailure(BridgeError::PointerInvalid, error, now);
            return;
        }

        RawCreature raw{};
        if (!mapper_.ReadCreature(reader_, config_.creature, chain_result.final_address, raw, error)) {
            ApplyFailure(BridgeError::ReadFailed, error, now);
            return;
        }

        CreatureSnapshot snapshot = adapter_.Adapt(raw, telemetry_.sample_count + 1, now);
        const ValidationResult validation = validator_.Validate(snapshot, config_.validation);
        snapshot.valid = validation.valid ? 1u : 0u;
        telemetry_.resolved_address = static_cast<std::uint32_t>(chain_result.final_address);
        telemetry_.chain = retry_.CurrentChain();

        if (!validation.valid) {
            valid_streak_ = 0;
            telemetry_.creature = snapshot;
            telemetry_.validation_failures = validation.failure_mask;
            ApplyFailure(BridgeError::ValidationFailed, validation.reason, now);
            return;
        }

        ++valid_streak_;
        if (valid_streak_ < config_.runtime.required_valid_samples) {
            snapshot.valid = 0;
            telemetry_.creature = snapshot;
            const RetryDecision decision = retry_.OnSuccess(static_cast<std::int64_t>(now));
            telemetry_.retry_count = retry_.TotalRetries();
            telemetry_.consecutive_failures = retry_.ConsecutiveFailures();
            Publish(BridgeState::Retry, BridgeError::None, "Ardisik validasyon bekleniyor");
            (void)decision;
            return;
        }

        const RetryDecision decision = retry_.OnSuccess(static_cast<std::int64_t>(now));
        telemetry_.creature = snapshot;
        telemetry_.last_error = BridgeError::None;
        telemetry_.validation_failures = ValidationFailureNone;
        telemetry_.sample_count = snapshot.sample_id > 0xFFFFFFFFull
                                      ? 0xFFFFFFFFu
                                      : static_cast<std::uint32_t>(snapshot.sample_id);
        telemetry_.last_valid_timestamp_ms = now;
        telemetry_.retry_count = retry_.TotalRetries();
        telemetry_.consecutive_failures = 0;
        Publish(decision.state, BridgeError::None, "HP/SP/Pos/Name canli validasyondan gecti");
    }

    void ApplyFailure(BridgeError error, const std::string& reason, std::uint64_t now) {
        valid_streak_ = 0;
        const bool fallback_available = config_.fallback.enabled != 0;
        const RetryDecision decision = retry_.OnFailure(static_cast<std::int64_t>(now), fallback_available);
        telemetry_.chain = decision.chain;
        telemetry_.retry_count = retry_.TotalRetries();
        telemetry_.consecutive_failures = retry_.ConsecutiveFailures();
        telemetry_.creature.valid = 0;
        if (decision.switched_chain) {
            Log(LogLevel::Warning, "Ana zincir toparlanamadi; fallback zincire gecildi");
        }
        Publish(decision.state, error, reason);
        if (now - last_failure_log_ms_ >= 1000) {
            Log(LogLevel::Warning, std::string(BridgeErrorName(error)) + ": " + reason +
                                       " (retry=" + std::to_string(retry_.TotalRetries()) + ")");
            last_failure_log_ms_ = now;
        }
    }

    void Publish(BridgeState state, BridgeError error, const std::string& status) {
        telemetry_.state = state;
        telemetry_.last_error = error;
        telemetry_.heartbeat_ms = NowMs();
        telemetry_.settings = config_.runtime;
        telemetry_.validation = config_.validation;
        CopyString(telemetry_.status_text, status);
        ipc_.PublishTelemetry(telemetry_);
    }

    void Log(LogLevel level, const std::string& message) {
        logger_.Log(level, message);
        ipc_.AppendEvent(NowMs(), static_cast<std::uint32_t>(level), message);
    }

    static std::string Hex32(std::uint32_t value) {
        char buffer[16] = {};
        std::snprintf(buffer, sizeof(buffer), "%08X", value);
        return std::string(buffer);
    }

    bool HandleCommand(const SharedCommand& command, std::string& message) {
        switch (command.type) {
        case CommandType::Start:
            if (!config_loaded_) {
                message = "Config yuklu degil";
                return false;
            }
            emergency_.store(false);
            active_.store(true);
            telemetry_.creature.valid = 0;
            retry_.Reset(retry_.CurrentChain());
            module_dirty_ = true;
            Publish(BridgeState::Starting, BridgeError::None, "Baslat komutu alindi");
            message = "Izleme baslatildi";
            return true;
        case CommandType::Stop:
            active_.store(false);
            telemetry_.creature.valid = 0;
            Publish(BridgeState::Paused, BridgeError::None, "Durdur komutu alindi");
            message = "Izleme durduruldu; Devam Et ile surebilir";
            return true;
        case CommandType::Resume:
            if (emergency_.load()) {
                message = "Acil durdurma etkin; once Baslat kullanin";
                return false;
            }
            active_.store(true);
            Publish(BridgeState::Starting, BridgeError::None, "Devam et komutu alindi");
            message = "Izleme surduruluyor";
            return true;
        case CommandType::Rescan:
            module_dirty_ = true;
            module_ready_ = false;
            telemetry_.creature.valid = 0;
            retry_.Reset(retry_.CurrentChain());
            if (active_.load()) Publish(BridgeState::Starting, BridgeError::None, "Yeniden tarama istendi");
            message = "Modul, base ve pointer zinciri yeniden taranacak";
            return true;
        case CommandType::UseFallback:
            if (config_.fallback.enabled == 0) {
                message = "Fallback zinciri config icinde etkin degil";
                return false;
            }
            retry_.ForceChain(ChainSelection::Fallback);
            telemetry_.chain = ChainSelection::Fallback;
            module_dirty_ = true;
            Publish(active_.load() ? BridgeState::Fallback : BridgeState::Paused,
                    BridgeError::None, "Fallback zincir secildi");
            message = "Fallback zincire gecildi";
            return true;
        case CommandType::UsePrimary:
            if (config_.primary.enabled == 0) {
                message = "Ana zincir config icinde etkin degil";
                return false;
            }
            retry_.ForceChain(ChainSelection::Primary);
            telemetry_.chain = ChainSelection::Primary;
            module_dirty_ = true;
            Publish(active_.load() ? BridgeState::Starting : BridgeState::Paused,
                    BridgeError::None, "Ana zincir secildi");
            message = "Ana zincire gecildi";
            return true;
        case CommandType::SetPollInterval: {
            if (command.argument < 10 || command.argument > 60000) {
                message = "Polling araligi 10..60000 ms olmalidir";
                return false;
            }
            config_.runtime.poll_interval_ms = static_cast<std::uint32_t>(command.argument);
            retry_.Configure(config_.runtime);
            Publish(telemetry_.state, telemetry_.last_error, "Polling araligi guncellendi");
            message = "Polling araligi guncellendi";
            return true;
        }
        case CommandType::SetValidation:
            if (!ValidRules(command.validation)) {
                message = "Validasyon kurallari tutarsiz";
                return false;
            }
            config_.validation = command.validation;
            if (command.settings.required_valid_samples > 0 &&
                command.settings.required_valid_samples <= 100) {
                config_.runtime.required_valid_samples = command.settings.required_valid_samples;
            }
            retry_.Configure(config_.runtime);
            Publish(telemetry_.state, telemetry_.last_error, "Validasyon ayarlari guncellendi");
            message = "Validasyon ayarlari guncellendi";
            return true;
        case CommandType::LoadConfig: {
            const std::string path = command.text[0] == '\0' ? config_path_ : std::string(command.text);
            if (path.empty()) {
                message = "Yuklenecek config yolu bos";
                return false;
            }
            if (!LoadConfiguration(path, false)) {
                message = "Config yuklenemedi; onceki config korundu";
                return false;
            }
            message = "Config yuklendi";
            return true;
        }
        case CommandType::SaveConfig: {
            const std::string path = command.text[0] == '\0' ? config_path_ : std::string(command.text);
            if (path.empty()) {
                message = "Kaydedilecek config yolu bos";
                return false;
            }
            std::string error;
            if (!SaveConfigToFile(path, config_, error)) {
                message = error;
                return false;
            }
            message = "Config kaydedildi";
            return true;
        }
        case CommandType::ClearLog: {
            std::string error;
            if (!logger_.Clear(error)) {
                message = error;
                return false;
            }
            message = "Log temizlendi";
            return true;
        }
        case CommandType::SetLiveTail:
            config_.runtime.live_log_tail = command.argument != 0 ? 1u : 0u;
            Publish(telemetry_.state, telemetry_.last_error, "Canli log takibi guncellendi");
            message = config_.runtime.live_log_tail != 0 ? "Canli log takibi acik" : "Canli log takibi kapali";
            return true;
        case CommandType::EmergencyStop:
            active_.store(false);
            emergency_.store(true);
            telemetry_.creature.valid = 0;
            Publish(BridgeState::Stopped, BridgeError::None, "ACIL GUVENLI DURDURMA");
            Log(LogLevel::Warning, "Acil guvenli durdurma uygulandi");
            message = "Acil guvenli durdurma uygulandi";
            return true;
        case CommandType::Shutdown:
            active_.store(false);
            stop_requested_.store(true);
            wake_.notify_all();
            message = "DLL izleme dongusu kapaniyor";
            return true;
        case CommandType::Ping:
            message = "pong";
            return true;
        case CommandType::None:
        default:
            message = "Bilinmeyen komut";
            return false;
        }
    }

    void ProcessCommands() {
        SharedCommand command{};
        std::uint32_t sequence = 0;
        while (ipc_.PollCommand(command, sequence)) {
            std::string message;
            const bool ok = HandleCommand(command, message);
            ipc_.AcknowledgeCommand(sequence, ok ? 0u : 1u, message);
            if (stop_requested_.load()) break;
            command = SharedCommand{};
        }
    }

    std::mutex lifecycle_mutex_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> active_{false};
    std::atomic<bool> emergency_{false};
    std::mutex wake_mutex_;
    std::condition_variable wake_;

    BridgeConfig config_ = DefaultConfig();
    std::string config_path_;
    bool config_loaded_ = false;
    bool module_ready_ = false;
    bool module_dirty_ = true;
    std::uintptr_t module_base_ = 0;
    ModuleInfo module_info_{};
    BridgeTelemetry telemetry_{};
    std::uint64_t last_heartbeat_ms_ = 0;
    std::uint64_t last_failure_log_ms_ = 0;
    std::uint32_t valid_streak_ = 0;

    MemoryReader reader_;
    ModuleResolver resolver_;
    PatternScanner scanner_;
    PointerChainResolver chain_resolver_;
    DataMapper mapper_;
    AdapterLayer adapter_;
    LiveValidator validator_;
    RetryPolicy retry_;
    FileLogger logger_;
    IpcBridge ipc_;
};

Monitor g_monitor;

} // namespace

void SetBridgeModuleHandle(HMODULE module) {
    g_module = module;
}

bool StartMonitorThread() {
    return g_monitor.Start();
}

void RequestMonitorStop() {
    g_monitor.RequestStop();
}

bool StopMonitorAndWait(DWORD timeout_ms) {
    return g_monitor.StopAndWait(timeout_ms);
}

bool IsMonitorRunning() {
    return g_monitor.IsRunning();
}

} // namespace gmb