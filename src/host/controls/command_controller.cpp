#include "command_controller.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "../../common/string_utils.h"

namespace gmb {
namespace {

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

bool ParseUint(const std::string& text, std::uint32_t& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(text.c_str(), &end, 10);
    if (end != text.c_str() + text.size()) return false;
    value = static_cast<std::uint32_t>(parsed);
    return true;
}

std::string AbsolutePath(const std::string& path) {
    if (path.empty()) return path;
    std::error_code ec;
    const std::filesystem::path absolute =
        std::filesystem::absolute(std::filesystem::u8path(path), ec);
    return ec ? path : gmb::WideToUtf8(absolute.wstring());
}

} // namespace

CommandController::CommandController(IpcBridge& ipc, StateStore& store)
    : ipc_(ipc), store_(store) {}

bool CommandController::Send(CommandType type, std::int32_t argument, const std::string& text,
                             std::string& message) {
    SharedCommand command{};
    command.type = type;
    command.argument = argument;
    command.settings = config_.runtime;
    command.validation = config_.validation;
    CopyString(command.text, text);

    std::string result;
    const bool ok = ipc_.SendCommand(command, 5000, result);
    message = result.empty() ? (ok ? "Komut uygulandi" : "Komut basarisiz") : result;
    store_.SetNotice(message);
    return ok;
}

bool CommandController::Start(std::string& message) {
    return Send(CommandType::Start, 0, std::string(), message);
}

bool CommandController::Stop(std::string& message) {
    return Send(CommandType::Stop, 0, std::string(), message);
}

bool CommandController::Resume(std::string& message) {
    return Send(CommandType::Resume, 0, std::string(), message);
}

bool CommandController::Rescan(std::string& message) {
    return Send(CommandType::Rescan, 0, std::string(), message);
}

bool CommandController::UseFallback(std::string& message) {
    return Send(CommandType::UseFallback, 0, std::string(), message);
}

bool CommandController::UsePrimary(std::string& message) {
    return Send(CommandType::UsePrimary, 0, std::string(), message);
}

bool CommandController::SetPollInterval(std::uint32_t interval_ms, std::string& message) {
    if (interval_ms < 10 || interval_ms > 60000) {
        message = "Polling araligi 10..60000 ms olmalidir";
        store_.SetNotice(message);
        return false;
    }
    if (!Send(CommandType::SetPollInterval, static_cast<std::int32_t>(interval_ms),
              std::string(), message)) {
        return false;
    }
    config_.runtime.poll_interval_ms = interval_ms;
    return true;
}

bool CommandController::SetRequiredValidSamples(std::uint32_t count, std::string& message) {
    if (count == 0 || count > 100) {
        message = "Ardisik validasyon sayisi 1..100 olmalidir";
        store_.SetNotice(message);
        return false;
    }
    config_.runtime.required_valid_samples = count;
    return Send(CommandType::SetValidation, static_cast<std::int32_t>(count),
                std::string(), message);
}

bool CommandController::SetValidationStrict(bool strict, std::string& message) {
    if (strict) {
        config_.validation.allow_hp_above_max = 0;
        config_.validation.require_name = 1;
        config_.validation.min_name_length = 1;
        config_.validation.max_name_length = 32;
        config_.runtime.required_valid_samples = 3;
    } else {
        config_.validation.allow_hp_above_max = 1;
        config_.validation.allow_dead = 1;
        config_.runtime.required_valid_samples = 1;
    }
    return Send(CommandType::SetValidation, 0, std::string(), message);
}

bool CommandController::LoadConfig(const std::string& path, std::string& message) {
    std::string selected = path;
    if (selected.empty()) {
        const HostState state = store_.Snapshot();
        selected = state.config_path;
    }
    if (selected.empty()) {
        message = "Config yolu belirtilmedi";
        store_.SetNotice(message);
        return false;
    }
    selected = AbsolutePath(selected);

    BridgeConfig parsed{};
    std::string error;
    if (!LoadConfigFromFile(selected, parsed, error)) {
        message = error;
        store_.SetNotice(message);
        return false;
    }
    if (!Send(CommandType::LoadConfig, 0, selected, message)) {
        return false;
    }
    config_ = std::move(parsed);
    live_tail_ = config_.runtime.live_log_tail != 0;
    store_.SetConfigPath(selected);
    return true;
}

bool CommandController::SaveConfig(const std::string& path, std::string& message) {
    std::string selected = path;
    if (selected.empty()) {
        const HostState state = store_.Snapshot();
        selected = state.config_path;
    }
    if (selected.empty()) {
        message = "Kayit yolu belirtilmedi";
        store_.SetNotice(message);
        return false;
    }
    selected = AbsolutePath(selected);
    if (!Send(CommandType::SaveConfig, 0, selected, message)) {
        return false;
    }
    store_.SetConfigPath(selected);
    return true;
}

bool CommandController::ClearLog(std::string& message) {
    const bool ok = Send(CommandType::ClearLog, 0, std::string(), message);
    if (ok) store_.ClearEvents();
    return ok;
}

bool CommandController::SetLiveTail(bool enabled, std::string& message) {
    if (!Send(CommandType::SetLiveTail, enabled ? 1 : 0, std::string(), message)) {
        return false;
    }
    live_tail_ = enabled;
    config_.runtime.live_log_tail = enabled ? 1u : 0u;
    return true;
}

bool CommandController::EmergencyStop(std::string& message) {
    return Send(CommandType::EmergencyStop, 0, std::string(), message);
}

bool CommandController::Shutdown(std::string& message) {
    return Send(CommandType::Shutdown, 0, std::string(), message);
}

bool CommandController::Ping(std::string& message) {
    return Send(CommandType::Ping, 0, std::string(), message);
}

bool CommandController::ExecuteLine(const std::string& line, std::string& message) {
    std::istringstream stream(line);
    std::vector<std::string> tokens;
    std::string token;
    while (stream >> token) tokens.push_back(token);
    if (tokens.empty()) {
        message = "Bos komut";
        return false;
    }

    const std::string command = Lower(tokens[0]);
    if (command == "start" || command == "baslat") return Start(message);
    if (command == "stop" || command == "durdur") return Stop(message);
    if (command == "resume" || command == "devam") return Resume(message);
    if (command == "rescan" || command == "refresh" || command == "yenile") return Rescan(message);
    if (command == "fallback") return UseFallback(message);
    if (command == "primary" || command == "ana") return UsePrimary(message);
    if (command == "emergency" || command == "acil") return EmergencyStop(message);
    if (command == "shutdown") return Shutdown(message);
    if (command == "ping") return Ping(message);
    if (command == "clearlog" || command == "temizle") return ClearLog(message);
    if (command == "load" || command == "yukle") {
        return LoadConfig(tokens.size() > 1 ? tokens[1] : std::string(), message);
    }
    if (command == "save" || command == "kaydet") {
        return SaveConfig(tokens.size() > 1 ? tokens[1] : std::string(), message);
    }
    if (command == "poll" || command == "polling") {
        std::uint32_t interval = 0;
        if (tokens.size() < 2 || !ParseUint(tokens[1], interval)) {
            message = "Kullanim: poll <10..60000>";
            return false;
        }
        return SetPollInterval(interval, message);
    }
    if (command == "validation" || command == "validasyon") {
        if (tokens.size() >= 3 && Lower(tokens[1]) == "samples") {
            std::uint32_t count = 0;
            if (!ParseUint(tokens[2], count)) {
                message = "Kullanim: validation samples <1..100>";
                return false;
            }
            return SetRequiredValidSamples(count, message);
        }
        if (tokens.size() >= 2 && Lower(tokens[1]) == "strict") {
            return SetValidationStrict(true, message);
        }
        if (tokens.size() >= 2 && (Lower(tokens[1]) == "relaxed" || Lower(tokens[1]) == "normal")) {
            return SetValidationStrict(false, message);
        }
        message = "Kullanim: validation samples <1..100> | validation strict | validation relaxed";
        return false;
    }
    if (command == "tail" || command == "canli") {
        if (tokens.size() < 2 || (Lower(tokens[1]) != "on" && Lower(tokens[1]) != "off" &&
                                  Lower(tokens[1]) != "ac" && Lower(tokens[1]) != "kapat")) {
            message = "Kullanim: tail on|off";
            return false;
        }
        const std::string value = Lower(tokens[1]);
        return SetLiveTail(value == "on" || value == "ac", message);
    }
    if (command == "help" || command == "yardim") {
        message = "start, stop, resume, rescan, fallback, primary, poll <ms>, "
                  "validation samples <n>|strict|relaxed, load [yol], save [yol], "
                  "clearlog, tail on|off, emergency, ping, quit";
        store_.SetNotice(message);
        return true;
    }

    message = "Bilinmeyen komut. 'help' yazin.";
    store_.SetNotice(message);
    return false;
}

} // namespace gmb