#include "config.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>
#include <utility>

#include "json.h"
#include "string_utils.h"

namespace gmb {
namespace {

using json::JsonValue;

bool ReadFile(const std::string& path, std::string& content, std::string& error) {
    const std::filesystem::path file_path = gmb::Utf8Path(path);
    std::ifstream stream(file_path, std::ios::binary);
    if (!stream) {
        error = "Dosya acilamadi: " + path;
        return false;
    }
    stream.seekg(0, std::ios::end);
    const std::streamoff length = stream.tellg();
    if (length < 0 || length > 4 * 1024 * 1024) {
        error = "Dosya boyutu gecersiz veya 4 MB sinirini asiyor: " + path;
        return false;
    }
    stream.seekg(0, std::ios::beg);
    content.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    if (!stream.good() && !stream.eof()) {
        error = "Dosya okunurken hata olustu: " + path;
        return false;
    }
    return true;
}

bool WriteFile(const std::string& path, const std::string& content, std::string& error) {
    const std::filesystem::path file_path = gmb::Utf8Path(path);
    std::ofstream stream(file_path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "Dosya yazilmak uzere acilamadi: " + path;
        return false;
    }
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    stream.flush();
    if (!stream) {
        error = "Dosya yazilirken hata olustu: " + path;
        return false;
    }
    return true;
}

const JsonValue* Child(const JsonValue& object, const char* key) {
    const JsonValue* value = object.Find(key);
    return value == nullptr ? nullptr : value;
}

bool ReadBool(const JsonValue& object, const char* key, std::uint32_t& destination) {
    const JsonValue* value = Child(object, key);
    if (value == nullptr) return true;
    if (value->IsBool()) {
        destination = value->AsBool() ? 1u : 0u;
        return true;
    }
    if (value->IsNumber()) {
        destination = value->AsNumber() != 0.0 ? 1u : 0u;
        return true;
    }
    return false;
}

bool ReadU32(const JsonValue& object, const char* key, std::uint32_t& destination) {
    const JsonValue* value = Child(object, key);
    if (value == nullptr) return true;
    if (value->IsString()) {
        return ParseU32(value->AsString(), destination);
    }
    if (value->IsNumber()) {
        const double number = value->AsNumber();
        if (!std::isfinite(number) || number < 0.0 || number > 4294967295.0 || std::floor(number) != number) {
            return false;
        }
        destination = static_cast<std::uint32_t>(number);
        return true;
    }
    return false;
}

bool ReadI32(const JsonValue& object, const char* key, std::int32_t& destination) {
    std::uint32_t raw = 0;
    const JsonValue* value = Child(object, key);
    if (value == nullptr) return true;
    if (value->IsString()) {
        std::string text = value->AsString();
        if (!text.empty() && text[0] == '-') {
            if (!ParseU32(text.substr(1), raw) || raw > 2147483648u) return false;
            destination = raw == 2147483648u ? std::numeric_limits<std::int32_t>::min()
                                              : -static_cast<std::int32_t>(raw);
            return true;
        }
    }
    if (!ReadU32(object, key, raw) || raw > 2147483647u) return false;
    destination = static_cast<std::int32_t>(raw);
    return true;
}

bool ReadFloat(const JsonValue& object, const char* key, float& destination) {
    const JsonValue* value = Child(object, key);
    if (value == nullptr) return true;
    if (!value->IsNumber()) return false;
    const double number = value->AsNumber();
    if (!std::isfinite(number) || number < -std::numeric_limits<float>::max() ||
        number > std::numeric_limits<float>::max()) {
        return false;
    }
    destination = static_cast<float>(number);
    return true;
}

bool ReadString(const JsonValue& object, const char* key, std::string& destination) {
    const JsonValue* value = Child(object, key);
    if (value == nullptr) return true;
    if (!value->IsString()) return false;
    destination = value->AsString();
    return true;
}

bool ParseValueType(const JsonValue& object, const char* key, ValueType& destination,
                    bool allow_ascii) {
    std::string text;
    if (!ReadString(object, key, text)) return false;
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    if (text == "int32") destination = ValueType::Int32;
    else if (text == "uint32") destination = ValueType::UInt32;
    else if (text == "float32" || text == "float") destination = ValueType::Float32;
    else if (text == "ascii" && allow_ascii) destination = ValueType::Ascii;
    else return false;
    return true;
}

const char* ValueTypeName(ValueType type) {
    switch (type) {
    case ValueType::Int32: return "int32";
    case ValueType::UInt32: return "uint32";
    case ValueType::Float32: return "float32";
    case ValueType::Ascii: return "ascii";
    default: return "int32";
    }
}

bool ParseModule(const JsonValue& root, ModuleConfig& module, std::string& error) {
    const JsonValue* value = Child(root, "module");
    if (value == nullptr) return true;
    if (!value->IsObject()) {
        error = "'module' nesne olmalidir";
        return false;
    }
    if (!ReadString(*value, "name", module.name) ||
        !ReadU32(*value, "base_rva", module.base_rva) ||
        !ReadString(*value, "pattern", module.pattern) ||
        !ReadU32(*value, "pattern_offset", module.pattern_offset) ||
        !ReadBool(*value, "dereference_pattern", module.dereference_pattern)) {
        error = "'module' alanlarindan biri gecersiz";
        return false;
    }
    if (module.name.empty() || module.name.size() >= 64) {
        error = "Modul adi 1..63 karakter olmalidir";
        return false;
    }
    if (module.pattern.size() > 512) {
        error = "Pattern 512 karakteri asamaz";
        return false;
    }
    return true;
}

bool ParseChain(const JsonValue& root, const char* key, PointerChainConfig& chain, std::string& error) {
    const JsonValue* value = Child(root, key);
    if (value == nullptr) return true;
    if (!value->IsObject()) {
        error = std::string("'") + key + "' nesne olmalidir";
        return false;
    }
    if (!ReadString(*value, "name", chain.name) ||
        !ReadBool(*value, "enabled", chain.enabled) ||
        !ReadU32(*value, "base_rva", chain.base_rva)) {
        error = std::string("'") + key + "' alanlari gecersiz";
        return false;
    }
    const JsonValue* offsets = Child(*value, "offsets");
    if (offsets != nullptr) {
        if (!offsets->IsArray() || offsets->AsArray().size() > 16) {
            error = std::string("'") + key + ".offsets' en fazla 16 elemanli dizi olmalidir";
            return false;
        }
        chain.offsets.clear();
        for (const JsonValue& item : offsets->AsArray()) {
            std::uint32_t offset = 0;
            if (item.IsString()) {
                if (!ParseU32(item.AsString(), offset)) {
                    error = "Offset metni gecersiz";
                    return false;
                }
            } else if (item.IsNumber()) {
                const double number = item.AsNumber();
                if (!std::isfinite(number) || number < 0.0 || number > 4294967295.0 ||
                    std::floor(number) != number) {
                    error = "Offset sayisi gecersiz";
                    return false;
                }
                offset = static_cast<std::uint32_t>(number);
            } else {
                error = "Offset yalnizca string veya sayi olabilir";
                return false;
            }
            chain.offsets.push_back(offset);
        }
    }
    return true;
}

bool ParseCreature(const JsonValue& root, CreatureOffsets& creature, std::string& error) {
    const JsonValue* value = Child(root, "creature");
    if (value == nullptr) return true;
    if (!value->IsObject()) {
        error = "'creature' nesne olmalidir";
        return false;
    }
    if (!ReadU32(*value, "hp", creature.hp) ||
        !ReadU32(*value, "max_hp", creature.max_hp) ||
        !ReadU32(*value, "sp", creature.sp) ||
        !ReadU32(*value, "max_sp", creature.max_sp) ||
        !ReadU32(*value, "position_x", creature.position_x) ||
        !ReadU32(*value, "position_y", creature.position_y) ||
        !ReadU32(*value, "position_z", creature.position_z) ||
        !ReadU32(*value, "name", creature.name) ||
        !ReadU32(*value, "name_capacity", creature.name_capacity) ||
        !ReadBool(*value, "has_sp", creature.has_sp) ||
        !ReadBool(*value, "has_position", creature.has_position) ||
        !ReadBool(*value, "has_name", creature.has_name) ||
        !ParseValueType(*value, "hp_type", creature.hp_type, true) ||
        !ParseValueType(*value, "sp_type", creature.sp_type, true) ||
        !ParseValueType(*value, "position_type", creature.position_type, false)) {
        error = "'creature' alanlarindan biri gecersiz";
        return false;
    }
    if (creature.name_capacity == 0 || creature.name_capacity > kMaxNameLength - 1) {
        error = "name_capacity 1..63 araliginda olmalidir";
        return false;
    }
    return true;
}

bool ParseValidation(const JsonValue& root, ValidationRules& rules, std::string& error) {
    const JsonValue* value = Child(root, "validation");
    if (value == nullptr) return true;
    if (!value->IsObject()) {
        error = "'validation' nesne olmalidir";
        return false;
    }
    if (!ReadI32(*value, "min_max_hp", rules.min_max_hp) ||
        !ReadI32(*value, "max_hp_limit", rules.max_hp_limit) ||
        !ReadI32(*value, "min_max_sp", rules.min_max_sp) ||
        !ReadI32(*value, "max_sp_limit", rules.max_sp_limit) ||
        !ReadFloat(*value, "max_abs_coordinate", rules.max_abs_coordinate) ||
        !ReadU32(*value, "min_name_length", rules.min_name_length) ||
        !ReadU32(*value, "max_name_length", rules.max_name_length) ||
        !ReadBool(*value, "allow_dead", rules.allow_dead) ||
        !ReadBool(*value, "allow_hp_above_max", rules.allow_hp_above_max) ||
        !ReadBool(*value, "require_sp", rules.require_sp) ||
        !ReadBool(*value, "require_name", rules.require_name) ||
        !ReadBool(*value, "require_z", rules.require_z)) {
        error = "'validation' alanlarindan biri gecersiz";
        return false;
    }
    if (rules.min_max_hp < 0 || rules.max_hp_limit < rules.min_max_hp ||
        rules.min_max_sp < 0 || rules.max_sp_limit < rules.min_max_sp ||
        !std::isfinite(rules.max_abs_coordinate) || rules.max_abs_coordinate <= 0.0F ||
        rules.min_name_length > rules.max_name_length || rules.max_name_length > kMaxNameLength - 1) {
        error = "'validation' sinir degerleri tutarsiz";
        return false;
    }
    return true;
}

bool ParseRuntime(const JsonValue& root, RuntimeSettings& runtime, std::string& error) {
    const JsonValue* value = Child(root, "runtime");
    if (value == nullptr) return true;
    if (!value->IsObject()) {
        error = "'runtime' nesne olmalidir";
        return false;
    }
    if (!ReadU32(*value, "poll_interval_ms", runtime.poll_interval_ms) ||
        !ReadU32(*value, "retry_base_delay_ms", runtime.retry_base_delay_ms) ||
        !ReadU32(*value, "retry_max_delay_ms", runtime.retry_max_delay_ms) ||
        !ReadU32(*value, "failures_before_fallback", runtime.failures_before_fallback) ||
        !ReadU32(*value, "max_retries_before_error", runtime.max_retries_before_error) ||
        !ReadU32(*value, "required_valid_samples", runtime.required_valid_samples) ||
        !ReadBool(*value, "live_log_tail", runtime.live_log_tail) ||
        !ReadBool(*value, "autostart", runtime.autostart)) {
        error = "'runtime' alanlarindan biri gecersiz";
        return false;
    }
    if (runtime.poll_interval_ms < 10 || runtime.poll_interval_ms > 60000 ||
        runtime.retry_base_delay_ms < 10 || runtime.retry_base_delay_ms > 60000 ||
        runtime.retry_max_delay_ms < runtime.retry_base_delay_ms || runtime.retry_max_delay_ms > 300000 ||
        runtime.failures_before_fallback == 0 || runtime.failures_before_fallback > 1000 ||
        runtime.max_retries_before_error == 0 || runtime.max_retries_before_error > 100000 ||
        runtime.required_valid_samples == 0 || runtime.required_valid_samples > 100) {
        error = "'runtime' sinir degerleri tutarsiz";
        return false;
    }
    return true;
}

JsonValue U32(std::uint32_t value) {
    return JsonValue::String([value]() {
        char buffer[16] = {};
        std::snprintf(buffer, sizeof(buffer), "0x%08X", value);
        return std::string(buffer);
    }());
}

JsonValue Number(std::uint32_t value) {
    return JsonValue::Number(static_cast<double>(value));
}

JsonValue NumberI(std::int32_t value) {
    return JsonValue::Number(static_cast<double>(value));
}

JsonValue Bool(std::uint32_t value) {
    return JsonValue::Boolean(value != 0);
}

JsonValue ChainJson(const PointerChainConfig& chain) {
    JsonValue value = JsonValue::ObjectValue();
    value.Set("name", JsonValue::String(chain.name));
    value.Set("enabled", Bool(chain.enabled));
    value.Set("base_rva", U32(chain.base_rva));
    JsonValue::Array offsets;
    for (const std::uint32_t offset : chain.offsets) {
        offsets.push_back(U32(offset));
    }
    value.Set("offsets", JsonValue::ArrayValue(std::move(offsets)));
    return value;
}

} // namespace

BridgeConfig DefaultConfig() {
    BridgeConfig config{};
    config.module.name = "metin2client.bin";
    config.module.base_rva = 0;
    config.module.pattern.clear();
    config.module.pattern_offset = 0;
    config.module.dereference_pattern = 0;

    config.primary.name = "primary";
    config.primary.enabled = 0;
    config.primary.base_rva = 0;
    config.primary.offsets.clear();

    config.fallback.name = "fallback";
    config.fallback.enabled = 0;
    config.fallback.base_rva = 0;
    config.fallback.offsets.clear();

    config.creature = CreatureOffsets{};
    config.validation = ValidationRules{};
    config.runtime = RuntimeSettings{};
    config.log_path = "GameMemoryBridge.log";
    return config;
}

bool ParseU32(const std::string& text, std::uint32_t& value) {
    if (text.empty()) return false;
    std::string trimmed;
    trimmed.reserve(text.size());
    for (const char ch : text) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') trimmed.push_back(ch);
    }
    if (trimmed.empty() || trimmed[0] == '-') return false;
    int base = 10;
    const char* begin = trimmed.c_str();
    if (trimmed.size() > 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
        base = 16;
        begin += 2;
        if (*begin == '\0') return false;
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(begin, &end, base);
    if (errno == ERANGE || end != begin + std::char_traits<char>::length(begin) ||
        parsed > 0xFFFFFFFFull) {
        return false;
    }
    value = static_cast<std::uint32_t>(parsed);
    return true;
}

bool LoadConfigFromFile(const std::string& path, BridgeConfig& config, std::string& error) {
    std::string content;
    if (!ReadFile(path, content, error)) return false;
    JsonValue root;
    if (!json::Parse(content, root, error)) {
        error = path + ": " + error;
        return false;
    }
    if (!root.IsObject()) {
        error = "Kok JSON degeri nesne olmalidir";
        return false;
    }

    BridgeConfig parsed = DefaultConfig();
    if (!ParseModule(root, parsed.module, error) ||
        !ParseChain(root, "primary_chain", parsed.primary, error) ||
        !ParseChain(root, "fallback_chain", parsed.fallback, error) ||
        !ParseCreature(root, parsed.creature, error) ||
        !ParseValidation(root, parsed.validation, error) ||
        !ParseRuntime(root, parsed.runtime, error) ||
        !ReadString(root, "log_path", parsed.log_path)) {
        if (error.empty()) error = "Yapilandirma alanlari gecersiz";
        return false;
    }
    if (parsed.log_path.empty() || parsed.log_path.size() > 260) {
        error = "log_path 1..260 karakter olmalidir";
        return false;
    }
    config = std::move(parsed);
    return true;
}

bool LoadValidationRulesFromFile(const std::string& path, ValidationRules& rules, std::string& error) {
    std::string content;
    if (!ReadFile(path, content, error)) return false;
    JsonValue root;
    if (!json::Parse(content, root, error)) {
        error = path + ": " + error;
        return false;
    }
    if (!root.IsObject()) {
        error = "Validasyon kok degeri nesne olmalidir";
        return false;
    }
    const JsonValue* validation = root.Find("validation");
    JsonValue wrapper = JsonValue::ObjectValue();
    wrapper.Set("validation", validation == nullptr ? root : *validation);
    ValidationRules parsed = rules;
    if (!ParseValidation(wrapper, parsed, error)) return false;
    rules = parsed;
    return true;
}

bool SaveConfigToFile(const std::string& path, const BridgeConfig& config, std::string& error) {
    JsonValue root = JsonValue::ObjectValue();

    JsonValue module = JsonValue::ObjectValue();
    module.Set("name", JsonValue::String(config.module.name));
    module.Set("base_rva", U32(config.module.base_rva));
    module.Set("pattern", JsonValue::String(config.module.pattern));
    module.Set("pattern_offset", U32(config.module.pattern_offset));
    module.Set("dereference_pattern", Bool(config.module.dereference_pattern));
    root.Set("module", std::move(module));

    root.Set("primary_chain", ChainJson(config.primary));
    root.Set("fallback_chain", ChainJson(config.fallback));

    JsonValue creature = JsonValue::ObjectValue();
    creature.Set("hp", U32(config.creature.hp));
    creature.Set("max_hp", U32(config.creature.max_hp));
    creature.Set("sp", U32(config.creature.sp));
    creature.Set("max_sp", U32(config.creature.max_sp));
    creature.Set("position_x", U32(config.creature.position_x));
    creature.Set("position_y", U32(config.creature.position_y));
    creature.Set("position_z", U32(config.creature.position_z));
    creature.Set("name", U32(config.creature.name));
    creature.Set("name_capacity", Number(config.creature.name_capacity));
    creature.Set("hp_type", JsonValue::String(ValueTypeName(config.creature.hp_type)));
    creature.Set("sp_type", JsonValue::String(ValueTypeName(config.creature.sp_type)));
    creature.Set("position_type", JsonValue::String(ValueTypeName(config.creature.position_type)));
    creature.Set("has_sp", Bool(config.creature.has_sp));
    creature.Set("has_position", Bool(config.creature.has_position));
    creature.Set("has_name", Bool(config.creature.has_name));
    root.Set("creature", std::move(creature));

    JsonValue validation = JsonValue::ObjectValue();
    validation.Set("min_max_hp", NumberI(config.validation.min_max_hp));
    validation.Set("max_hp_limit", NumberI(config.validation.max_hp_limit));
    validation.Set("min_max_sp", NumberI(config.validation.min_max_sp));
    validation.Set("max_sp_limit", NumberI(config.validation.max_sp_limit));
    validation.Set("max_abs_coordinate", JsonValue::Number(config.validation.max_abs_coordinate));
    validation.Set("min_name_length", Number(config.validation.min_name_length));
    validation.Set("max_name_length", Number(config.validation.max_name_length));
    validation.Set("allow_dead", Bool(config.validation.allow_dead));
    validation.Set("allow_hp_above_max", Bool(config.validation.allow_hp_above_max));
    validation.Set("require_sp", Bool(config.validation.require_sp));
    validation.Set("require_name", Bool(config.validation.require_name));
    validation.Set("require_z", Bool(config.validation.require_z));
    root.Set("validation", std::move(validation));

    JsonValue runtime = JsonValue::ObjectValue();
    runtime.Set("poll_interval_ms", Number(config.runtime.poll_interval_ms));
    runtime.Set("retry_base_delay_ms", Number(config.runtime.retry_base_delay_ms));
    runtime.Set("retry_max_delay_ms", Number(config.runtime.retry_max_delay_ms));
    runtime.Set("failures_before_fallback", Number(config.runtime.failures_before_fallback));
    runtime.Set("max_retries_before_error", Number(config.runtime.max_retries_before_error));
    runtime.Set("required_valid_samples", Number(config.runtime.required_valid_samples));
    runtime.Set("live_log_tail", Bool(config.runtime.live_log_tail));
    runtime.Set("autostart", Bool(config.runtime.autostart));
    root.Set("runtime", std::move(runtime));

    root.Set("log_path", JsonValue::String(config.log_path));
    return WriteFile(path, json::Serialize(root, true), error);
}

} // namespace gmb