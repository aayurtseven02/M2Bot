# GameMemoryBridge Suite — Tam Kaynak Kodu

```text
GameMemoryBridge Suite
├── CMakeLists.txt
├── scripts/build_x86.bat
├── config/
│   ├── offsets_default.json
│   └── validation_rules.json
├── src/
│   ├── common/                 # JSON, config, UTF-8 yardimcilari
│   ├── dll/                    # DllMain, monitor, memory, validation, mapping,
│   │                           # logging ve IPC
│   └── host/                   # injector, state/logic, kontroller, UI, saglik
├── tests/simulation_tests.cpp
└── docs/runbook.md

```


## `CMakeLists.txt`

````cmake
cmake_minimum_required(VERSION 3.20)

project(GameMemoryBridgeSuite VERSION 1.0.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "GameMemoryBridge Suite yalnizca Windows/Win32 uzerinde derlenir.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "GameMemoryBridge Suite kesinlikle x86 (Win32) gerektirir. CMake'i -A Win32 ile yapilandirin.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GMB_OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${GMB_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${GMB_OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

foreach(CONFIG_TYPE Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${CONFIG_TYPE}" CONFIG_UPPER)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${GMB_OUTPUT_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${GMB_OUTPUT_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${CMAKE_BINARY_DIR}/lib")
endforeach()

function(gmb_apply_compiler_settings target)
    target_compile_features(${target} PUBLIC cxx_std_17)
    target_compile_definitions(${target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
        GMB_X86_ONLY=1)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(gmb_common STATIC
    src/common/config.cpp
    src/dll/validation/live_validator.cpp
    src/dll/validation/retry_policy.cpp
)
target_include_directories(gmb_common PUBLIC "${CMAKE_SOURCE_DIR}/src")
gmb_apply_compiler_settings(gmb_common)

add_library(gmb_windows_core STATIC
    src/dll/logging/file_logger.cpp
    src/dll/mapping/adapter_layer.cpp
    src/dll/mapping/data_mapper.cpp
    src/dll/memory/memory_reader.cpp
    src/dll/memory/module_resolver.cpp
    src/dll/memory/pattern_scanner.cpp
    src/dll/memory/pointer_chain.cpp
    src/dll/transport/ipc_bridge.cpp
)
target_include_directories(gmb_windows_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(gmb_windows_core PUBLIC gmb_common Psapi)
gmb_apply_compiler_settings(gmb_windows_core)

add_library(GameMemoryBridge SHARED
    src/dll/dllmain.cpp
    src/dll/monitor_thread.cpp
)
set_target_properties(GameMemoryBridge PROPERTIES
    PREFIX ""
    OUTPUT_NAME "GameMemoryBridge"
    SUFFIX ".dll")
target_link_libraries(GameMemoryBridge PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(GameMemoryBridge)

add_executable(GameMemoryBridgeHost
    src/host/main.cpp
    src/host/controls/command_controller.cpp
    src/host/core/injector.cpp
    src/host/core/logic_engine.cpp
    src/host/core/state_store.cpp
    src/host/diagnostics/health_monitor.cpp
    src/host/ui/dashboard_ui.cpp
)
target_link_libraries(GameMemoryBridgeHost PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(GameMemoryBridgeHost)

add_custom_command(TARGET GameMemoryBridgeHost POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/config"
            "$<TARGET_FILE_DIR:GameMemoryBridgeHost>/config"
    COMMENT "Config dosyalari calisma dizinine kopyalaniyor")

enable_testing()
add_executable(simulation_tests
    tests/simulation_tests.cpp
)
target_link_libraries(simulation_tests PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(simulation_tests)
add_test(NAME game_memory_bridge_simulation
    COMMAND simulation_tests "${CMAKE_SOURCE_DIR}/config/offsets_default.json")
set_tests_properties(game_memory_bridge_simulation PROPERTIES
    WORKING_DIRECTORY "${GMB_OUTPUT_DIR}")
````


## `scripts/build_x86.bat`

````bat
@echo off
setlocal EnableExtensions

cd /d "%~dp0\.."
if errorlevel 1 (
    echo [HATA] Depo kok dizinine gecilemedi.
    exit /b 1
)

where cmake >nul 2>&1
if errorlevel 1 (
    echo [HATA] cmake PATH icinde bulunamadi. CMake 3.20+ ve Visual Studio 2022 C++ tools gerekli.
    exit /b 1
)

set "BUILD_DIR=%CD%\build\x86"
set "GMB_GENERATOR=Visual Studio 17 2022"
if defined GMB_CMAKE_GENERATOR set "GMB_GENERATOR=%GMB_CMAKE_GENERATOR%"
cmake -S "%CD%" -B "%BUILD_DIR%" -G "%GMB_GENERATOR%" -A Win32
if errorlevel 1 (
    echo [HATA] CMake yapilandirmasi basarisiz. Win32/x86 hedefini ve MSVC v143 araclarini kontrol edin.
    exit /b 1
)

cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 (
    echo [HATA] Derleme basarisiz.
    exit /b 1
)

ctest --test-dir "%BUILD_DIR%" -C Release --output-on-failure
if errorlevel 1 (
    echo [HATA] Simulasyon testleri basarisiz.
    exit /b 1
)

echo.
echo [OK] GameMemoryBridge Suite x86 derlendi ve test edildi.
echo [OK] Calistirma dosyalari: "%BUILD_DIR%\bin"
echo [OK] Ornek: "%BUILD_DIR%\bin\GameMemoryBridgeHost.exe" --pid 1234 --autostart
exit /b 0
````


## `config/offsets_default.json`

````json
{
  "module": {
    "name": "metin2client.bin",
    "base_rva": "0x00000000",
    "pattern": "",
    "pattern_offset": "0x00000000",
    "dereference_pattern": false
  },
  "primary_chain": {
    "name": "primary",
    "enabled": true,
    "base_rva": "0x7772D4",
    "offsets": [
      "0x730"
    ]
  },
  "fallback_chain": {
    "name": "fallback",
    "enabled": true,
    "base_rva": "0x2DD34C",
    "offsets": [
      "0x00000000"
    ]
  },
  "creature": {
    "hp": "0x55",
    "max_hp": "0x00000004",
    "sp": "0x98",
    "max_sp": "0x0000000C",
    "position_x": "0x5CC",
    "position_y": "0x5D0",
    "position_z": "0x00000018",
    "name": "0x00000020",
    "name_capacity": 32,
    "hp_type": "ascii",
    "sp_type": "ascii",
    "position_type": "float32",
    "has_sp": true,
    "has_position": true,
    "has_name": false
  },
  "validation": {
    "min_max_hp": 0,
    "max_hp_limit": 2000000000,
    "min_max_sp": 0,
    "max_sp_limit": 2000000000,
    "max_abs_coordinate": 1000000.0,
    "min_name_length": 1,
    "max_name_length": 32,
    "allow_dead": true,
    "allow_hp_above_max": true,
    "require_sp": false,
    "require_name": false,
    "require_z": false
  },
  "runtime": {
    "poll_interval_ms": 100,
    "retry_base_delay_ms": 100,
    "retry_max_delay_ms": 5000,
    "failures_before_fallback": 3,
    "max_retries_before_error": 12,
    "required_valid_samples": 1,
    "live_log_tail": true,
    "autostart": true
  },
  "log_path": "GameMemoryBridge.log"
}

````


## `config/validation_rules.json`

````json
{
  "validation": {
    "min_max_hp": 0,
    "max_hp_limit": 2000000000,
    "min_max_sp": 0,
    "max_sp_limit": 2000000000,
    "max_abs_coordinate": 1000000.0,
    "min_name_length": 1,
    "max_name_length": 32,
    "allow_dead": true,
    "allow_hp_above_max": true,
    "require_sp": false,
    "require_name": false,
    "require_z": false
  }
}

````


## `src/common/config.h`

````cpp
#ifndef GMB_CONFIG_H
#define GMB_CONFIG_H

#include <cstdint>
#include <string>
#include <vector>

#include "../dll/mapping/raw_structs.h"
#include "../dll/transport/shared_snapshot.h"

namespace gmb {

struct ModuleConfig {
    std::string name = "metin2client.bin";
    std::uint32_t base_rva = 0;
    std::string pattern;
    std::uint32_t pattern_offset = 0;
    std::uint32_t dereference_pattern = 0;
};

struct PointerChainConfig {
    std::string name = "primary";
    std::uint32_t enabled = 0;
    std::uint32_t base_rva = 0;
    std::vector<std::uint32_t> offsets;
};

struct BridgeConfig {
    ModuleConfig module{};
    PointerChainConfig primary{};
    PointerChainConfig fallback{};
    CreatureOffsets creature{};
    ValidationRules validation{};
    RuntimeSettings runtime{};
    std::string log_path = "GameMemoryBridge.log";
};

BridgeConfig DefaultConfig();
bool ParseU32(const std::string& text, std::uint32_t& value);
bool LoadConfigFromFile(const std::string& path, BridgeConfig& config, std::string& error);
bool LoadValidationRulesFromFile(const std::string& path, ValidationRules& rules, std::string& error);
bool SaveConfigToFile(const std::string& path, const BridgeConfig& config, std::string& error);

} // namespace gmb

#endif
````


## `src/common/json.h`

````cpp
#ifndef GMB_JSON_H
#define GMB_JSON_H

#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace gmb::json {

class JsonValue {
public:
    enum class Type { Null, Boolean, Number, String, Array, Object };
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;

    JsonValue() : type_(Type::Null), boolean_(false), number_(0.0) {}
    static JsonValue Boolean(bool value) {
        JsonValue result;
        result.type_ = Type::Boolean;
        result.boolean_ = value;
        return result;
    }
    static JsonValue Number(double value) {
        JsonValue result;
        result.type_ = Type::Number;
        result.number_ = value;
        return result;
    }
    static JsonValue String(std::string value) {
        JsonValue result;
        result.type_ = Type::String;
        result.string_ = std::move(value);
        return result;
    }
    static JsonValue ArrayValue(Array value) {
        JsonValue result;
        result.type_ = Type::Array;
        result.array_ = std::move(value);
        return result;
    }
    static JsonValue ObjectValue(Object value = {}) {
        JsonValue result;
        result.type_ = Type::Object;
        result.object_ = std::move(value);
        return result;
    }

    Type type() const { return type_; }
    bool IsNull() const { return type_ == Type::Null; }
    bool IsBool() const { return type_ == Type::Boolean; }
    bool IsNumber() const { return type_ == Type::Number; }
    bool IsString() const { return type_ == Type::String; }
    bool IsArray() const { return type_ == Type::Array; }
    bool IsObject() const { return type_ == Type::Object; }
    bool AsBool(bool fallback = false) const { return IsBool() ? boolean_ : fallback; }
    double AsNumber(double fallback = 0.0) const { return IsNumber() ? number_ : fallback; }
    const std::string& AsString() const { return string_; }
    const Array& AsArray() const { return array_; }
    const Object& AsObject() const { return object_; }

    const JsonValue* Find(const std::string& key) const {
        if (!IsObject()) {
            return nullptr;
        }
        for (const auto& entry : object_) {
            if (entry.first == key) {
                return &entry.second;
            }
        }
        return nullptr;
    }

    JsonValue* Find(const std::string& key) {
        if (!IsObject()) {
            return nullptr;
        }
        for (auto& entry : object_) {
            if (entry.first == key) {
                return &entry.second;
            }
        }
        return nullptr;
    }

    void Set(const std::string& key, JsonValue value) {
        if (!IsObject()) {
            type_ = Type::Object;
            object_.clear();
        }
        if (JsonValue* existing = Find(key)) {
            *existing = std::move(value);
            return;
        }
        object_.emplace_back(key, std::move(value));
    }

private:
    Type type_;
    bool boolean_;
    double number_;
    std::string string_;
    Array array_;
    Object object_;
};

namespace detail {

inline void AppendUtf8(std::string& output, unsigned int codepoint) {
    if (codepoint <= 0x7F) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

inline std::string Escape(const std::string& input) {
    std::string output;
    output.reserve(input.size() + 8);
    for (const unsigned char ch : input) {
        switch (ch) {
        case '"': output += "\\\""; break;
        case '\\': output += "\\\\"; break;
        case '\b': output += "\\b"; break;
        case '\f': output += "\\f"; break;
        case '\n': output += "\\n"; break;
        case '\r': output += "\\r"; break;
        case '\t': output += "\\t"; break;
        default:
            if (ch < 0x20) {
                const char* digits = "0123456789abcdef";
                output += "\\u00";
                output.push_back(digits[(ch >> 4) & 0x0F]);
                output.push_back(digits[ch & 0x0F]);
            } else {
                output.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    return output;
}

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {}

    bool Parse(JsonValue& output, std::string& error) {
        SkipWhitespace();
        if (!ParseValue(output, 0)) {
            error = Error();
            return false;
        }
        SkipWhitespace();
        if (position_ != text_.size()) {
            error = Error("Deger sonrasi beklenmeyen karakter");
            return false;
        }
        return true;
    }

private:
    bool ParseValue(JsonValue& output, unsigned int depth) {
        if (depth > 64) {
            return Fail("JSON derinlik siniri asildi");
        }
        if (position_ >= text_.size()) {
            return Fail("Beklenmeyen dosya sonu");
        }
        const char ch = text_[position_];
        if (ch == 'n') return ParseLiteral("null", JsonValue(), output);
        if (ch == 't') return ParseLiteral("true", JsonValue::Boolean(true), output);
        if (ch == 'f') return ParseLiteral("false", JsonValue::Boolean(false), output);
        if (ch == '"') {
            std::string value;
            if (!ParseString(value)) return false;
            output = JsonValue::String(std::move(value));
            return true;
        }
        if (ch == '[') return ParseArray(output, depth + 1);
        if (ch == '{') return ParseObject(output, depth + 1);
        if (ch == '-' || (ch >= '0' && ch <= '9')) return ParseNumber(output);
        return Fail("Gecersiz JSON degeri");
    }

    bool ParseLiteral(const char* literal, JsonValue value, JsonValue& output) {
        const std::string token(literal);
        if (text_.compare(position_, token.size(), token) != 0) {
            return Fail("Gecersiz JSON sabiti");
        }
        position_ += token.size();
        output = std::move(value);
        return true;
    }

    bool ParseString(std::string& output) {
        if (text_[position_] != '"') return Fail("String bekleniyordu");
        ++position_;
        output.clear();
        while (position_ < text_.size()) {
            const unsigned char ch = static_cast<unsigned char>(text_[position_++]);
            if (ch == '"') return true;
            if (ch < 0x20) return Fail("String icinde kontrol karakteri");
            if (ch != '\\') {
                output.push_back(static_cast<char>(ch));
                continue;
            }
            if (position_ >= text_.size()) return Fail("Yarim kacis dizisi");
            const char escaped = text_[position_++];
            switch (escaped) {
            case '"': output.push_back('"'); break;
            case '\\': output.push_back('\\'); break;
            case '/': output.push_back('/'); break;
            case 'b': output.push_back('\b'); break;
            case 'f': output.push_back('\f'); break;
            case 'n': output.push_back('\n'); break;
            case 'r': output.push_back('\r'); break;
            case 't': output.push_back('\t'); break;
            case 'u': {
                unsigned int codepoint = 0;
                if (!ParseHex4(codepoint)) return false;
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (position_ + 2 > text_.size() || text_[position_] != '\\' || text_[position_ + 1] != 'u') {
                        return Fail("Eksik dusuk surrogate");
                    }
                    position_ += 2;
                    unsigned int low = 0;
                    if (!ParseHex4(low) || low < 0xDC00 || low > 0xDFFF) {
                        return Fail("Gecersiz dusuk surrogate");
                    }
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
                    return Fail("Eslesmeyen dusuk surrogate");
                }
                AppendUtf8(output, codepoint);
                break;
            }
            default: return Fail("Bilinmeyen kacis dizisi");
            }
        }
        return Fail("Kapatilmamis string");
    }

    bool ParseHex4(unsigned int& value) {
        if (position_ + 4 > text_.size()) return Fail("Kisa unicode kacisi");
        value = 0;
        for (int i = 0; i < 4; ++i) {
            const char ch = text_[position_++];
            value <<= 4;
            if (ch >= '0' && ch <= '9') value |= static_cast<unsigned int>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') value |= static_cast<unsigned int>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') value |= static_cast<unsigned int>(ch - 'A' + 10);
            else return Fail("Gecersiz unicode kacisi");
        }
        return true;
    }

    bool ParseNumber(JsonValue& output) {
        const std::size_t start = position_;
        if (text_[position_] == '-') ++position_;
        if (position_ >= text_.size()) return Fail("Gecersiz sayi");
        if (text_[position_] == '0') {
            ++position_;
        } else {
            if (text_[position_] < '1' || text_[position_] > '9') return Fail("Gecersiz sayi govdesi");
            while (position_ < text_.size() && text_[position_] >= '0' && text_[position_] <= '9') ++position_;
        }
        if (position_ < text_.size() && text_[position_] == '.') {
            ++position_;
            if (position_ >= text_.size() || text_[position_] < '0' || text_[position_] > '9') {
                return Fail("Ondalik kisim bos");
            }
            while (position_ < text_.size() && text_[position_] >= '0' && text_[position_] <= '9') ++position_;
        }
        if (position_ < text_.size() && (text_[position_] == 'e' || text_[position_] == 'E')) {
            ++position_;
            if (position_ < text_.size() && (text_[position_] == '+' || text_[position_] == '-')) ++position_;
            if (position_ >= text_.size() || text_[position_] < '0' || text_[position_] > '9') {
                return Fail("Ustel kisim bos");
            }
            while (position_ < text_.size() && text_[position_] >= '0' && text_[position_] <= '9') ++position_;
        }
        const std::string token = text_.substr(start, position_ - start);
        errno = 0;
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (errno == ERANGE || end != token.c_str() + token.size() || !std::isfinite(value)) {
            return Fail("Sayi araligi gecersiz");
        }
        output = JsonValue::Number(value);
        return true;
    }

    bool ParseArray(JsonValue& output, unsigned int depth) {
        ++position_;
        JsonValue::Array values;
        SkipWhitespace();
        if (position_ < text_.size() && text_[position_] == ']') {
            ++position_;
            output = JsonValue::ArrayValue(std::move(values));
            return true;
        }
        while (position_ < text_.size()) {
            SkipWhitespace();
            JsonValue value;
            if (!ParseValue(value, depth)) return false;
            values.push_back(std::move(value));
            SkipWhitespace();
            if (position_ >= text_.size()) return Fail("Dizi kapatilmamis");
            const char separator = text_[position_++];
            if (separator == ']') {
                output = JsonValue::ArrayValue(std::move(values));
                return true;
            }
            if (separator != ',') return Fail("Dizide ',' bekleniyordu");
        }
        return Fail("Dizi kapatilmamis");
    }

    bool ParseObject(JsonValue& output, unsigned int depth) {
        ++position_;
        JsonValue::Object values;
        SkipWhitespace();
        if (position_ < text_.size() && text_[position_] == '}') {
            ++position_;
            output = JsonValue::ObjectValue(std::move(values));
            return true;
        }
        while (position_ < text_.size()) {
            SkipWhitespace();
            if (position_ >= text_.size() || text_[position_] != '"') return Fail("Nesne anahtari bekleniyordu");
            std::string key;
            if (!ParseString(key)) return false;
            SkipWhitespace();
            if (position_ >= text_.size() || text_[position_] != ':') return Fail("Anahtardan sonra ':' bekleniyordu");
            ++position_;
            SkipWhitespace();
            JsonValue value;
            if (!ParseValue(value, depth)) return false;
            values.emplace_back(std::move(key), std::move(value));
            SkipWhitespace();
            if (position_ >= text_.size()) return Fail("Nesne kapatilmamis");
            const char separator = text_[position_++];
            if (separator == '}') {
                output = JsonValue::ObjectValue(std::move(values));
                return true;
            }
            if (separator != ',') return Fail("Nesnede ',' bekleniyordu");
        }
        return Fail("Nesne kapatilmamis");
    }

    void SkipWhitespace() {
        while (position_ < text_.size()) {
            const char ch = text_[position_];
            if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') break;
            ++position_;
        }
    }

    bool Fail(const char* message) {
        message_ = message;
        return false;
    }

    std::string Error() const {
        return Error(message_.empty() ? "JSON ayrisma hatasi" : message_.c_str());
    }

    std::string Error(const char* message) const {
        std::size_t line = 1;
        std::size_t column = 1;
        for (std::size_t i = 0; i < position_ && i < text_.size(); ++i) {
            if (text_[i] == '\n') {
                ++line;
                column = 1;
            } else {
                ++column;
            }
        }
        std::ostringstream stream;
        stream << message << " (satir " << line << ", sutun " << column << ")";
        return stream.str();
    }

    const std::string& text_;
    std::size_t position_ = 0;
    std::string message_;
};

inline void SerializeValue(const JsonValue& value, std::string& output, bool pretty, unsigned int depth) {
    const std::string indent(static_cast<std::size_t>(depth) * 2, ' ');
    const std::string child_indent(static_cast<std::size_t>(depth + 1) * 2, ' ');
    switch (value.type()) {
    case JsonValue::Type::Null:
        output += "null";
        break;
    case JsonValue::Type::Boolean:
        output += value.AsBool() ? "true" : "false";
        break;
    case JsonValue::Type::Number: {
        std::ostringstream stream;
        stream.imbue(std::locale::classic());
        stream << std::setprecision(17) << value.AsNumber();
        output += stream.str();
        break;
    }
    case JsonValue::Type::String:
        output.push_back('"');
        output += Escape(value.AsString());
        output.push_back('"');
        break;
    case JsonValue::Type::Array: {
        output.push_back('[');
        const auto& values = value.AsArray();
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (pretty) output += values.size() > 1 ? "\n" + child_indent : "";
            SerializeValue(values[i], output, pretty, depth + 1);
            if (i + 1 < values.size()) output.push_back(',');
        }
        if (pretty && !values.empty()) output += "\n" + indent;
        output.push_back(']');
        break;
    }
    case JsonValue::Type::Object: {
        output.push_back('{');
        const auto& values = value.AsObject();
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (pretty) output += "\n" + child_indent;
            output.push_back('"');
            output += Escape(values[i].first);
            output += pretty ? "\": " : "\":";
            SerializeValue(values[i].second, output, pretty, depth + 1);
            if (i + 1 < values.size()) output.push_back(',');
        }
        if (pretty && !values.empty()) output += "\n" + indent;
        output.push_back('}');
        break;
    }
    }
}

} // namespace detail

inline bool Parse(const std::string& text, JsonValue& output, std::string& error) {
    detail::Parser parser(text);
    return parser.Parse(output, error);
}

inline std::string Serialize(const JsonValue& value, bool pretty = true) {
    std::string output;
    detail::SerializeValue(value, output, pretty, 0);
    if (pretty) output.push_back('\n');
    return output;
}

} // namespace gmb::json

#endif
````


## `src/common/string_utils.h`

````cpp
#ifndef GMB_STRING_UTILS_H
#define GMB_STRING_UTILS_H

#include <cstddef>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gmb {

inline std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) return std::wstring();
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                             text.data(), static_cast<int>(text.size()),
                                             nullptr, 0);
    if (required <= 0) return std::wstring();
    std::wstring output(static_cast<std::size_t>(required), L'\0');
    const int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                            text.data(), static_cast<int>(text.size()),
                                            output.data(), required);
    if (written != required) return std::wstring();
    return output;
}

inline std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int required = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                             static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
    if (required <= 0) return std::string();
    std::string output(static_cast<std::size_t>(required), '\0');
    const int written = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                            static_cast<int>(text.size()),
                                            output.data(), required, nullptr, nullptr);
    if (written != required) return std::string();
    return output;
}

template <std::size_t N>
inline void CopyString(char (&destination)[N], const std::string& source) {
    static_assert(N > 0, "Hedef dizi bos olamaz");
    const std::size_t count = source.size() < (N - 1) ? source.size() : (N - 1);
    for (std::size_t i = 0; i < count; ++i) {
        destination[i] = source[i];
    }
    destination[count] = '\0';
}

} // namespace gmb

#endif
````


## `src/common/config.cpp`

````cpp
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

namespace gmb {
namespace {

using json::JsonValue;

bool ReadFile(const std::string& path, std::string& content, std::string& error) {
    const std::filesystem::path file_path = std::filesystem::u8path(path);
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
    const std::filesystem::path file_path = std::filesystem::u8path(path);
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
````


## `src/dll/dllmain.cpp`

````cpp
#include <windows.h>

#include "monitor_thread.h"

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Start(LPVOID) {
    return gmb::StartMonitorThread() ? 0u : 1u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Stop(LPVOID) {
    // Bu export DllMain disindan cagrilir; kontrollu unload senaryosunda
    // monitor threadinin bitmesini sinirli sure bekler.
    return gmb::StopMonitorAndWait(2000) ? 0u : 1u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_IsRunning(LPVOID) {
    return gmb::IsMonitorRunning() ? 1u : 0u;
}

extern "C" __declspec(dllexport) DWORD WINAPI GameMemoryBridge_Version(LPVOID) {
    return 0x00010000u;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(module);
        gmb::SetBridgeModuleHandle(module);
        // DllMain yalnizca thread olusturur; dosya, bekleme veya tarama yapmaz.
        if (!gmb::StartMonitorThread()) {
            return FALSE;
        }
        break;
    case DLL_PROCESS_DETACH:
        // Bekleme yapilmaz. Monitor kisa bekleme dilimlerinde dur bayragini
        // kontrol eder; kontrollu kapanis IPC Shutdown komutuyla yapilir.
        gmb::RequestMonitorStop();
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    default:
        break;
    }
    return TRUE;
}
````


## `src/dll/monitor_thread.h`

````cpp
#ifndef GMB_MONITOR_THREAD_H
#define GMB_MONITOR_THREAD_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gmb {

void SetBridgeModuleHandle(HMODULE module);
bool StartMonitorThread();
void RequestMonitorStop();
bool StopMonitorAndWait(DWORD timeout_ms);
bool IsMonitorRunning();

} // namespace gmb

#endif
````


## `src/dll/monitor_thread.cpp`

````cpp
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
````


## `src/dll/memory/module_resolver.h`

````cpp
#ifndef GMB_MODULE_RESOLVER_H
#define GMB_MODULE_RESOLVER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>

namespace gmb {

struct ModuleInfo {
    std::uintptr_t base = 0;
    std::uint32_t size = 0;
    std::wstring name;
    std::wstring path;
};

class ModuleResolver {
public:
    bool FindModule(DWORD process_id, const std::string& module_name,
                    ModuleInfo& output, std::string& error);
    DWORD LastError() const { return last_error_; }

private:
    DWORD last_error_ = ERROR_SUCCESS;
};

} // namespace gmb

#endif
````


## `src/dll/memory/module_resolver.cpp`

````cpp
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
````


## `src/dll/memory/pattern_scanner.h`

````cpp
#ifndef GMB_PATTERN_SCANNER_H
#define GMB_PATTERN_SCANNER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "memory_reader.h"
#include "module_resolver.h"

namespace gmb {

struct CompiledPattern {
    std::vector<std::uint8_t> bytes;
    std::vector<bool> wildcards;
};

class PatternScanner {
public:
    static bool Compile(const std::string& text, CompiledPattern& pattern, std::string& error);
    bool FindInModule(MemoryReader& reader, const ModuleInfo& module,
                      const CompiledPattern& pattern,
                      std::uintptr_t& match, std::string& error) const;

private:
    static bool MatchAt(const std::vector<std::uint8_t>& buffer, std::size_t offset,
                        const CompiledPattern& pattern);
};

} // namespace gmb

#endif
````


## `src/dll/memory/pattern_scanner.cpp`

````cpp
#include "pattern_scanner.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace gmb {
namespace {

constexpr std::size_t kScanChunkSize = 64 * 1024;

int HexValue(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

} // namespace

bool PatternScanner::Compile(const std::string& text, CompiledPattern& pattern, std::string& error) {
    pattern = CompiledPattern{};
    std::size_t position = 0;
    while (position < text.size()) {
        while (position < text.size() &&
               std::isspace(static_cast<unsigned char>(text[position])) != 0) {
            ++position;
        }
        if (position >= text.size()) break;

        const std::size_t start = position;
        while (position < text.size() &&
               std::isspace(static_cast<unsigned char>(text[position])) == 0) {
            ++position;
        }
        const std::string token = text.substr(start, position - start);
        if (token == "?" || token == "??") {
            pattern.bytes.push_back(0);
            pattern.wildcards.push_back(true);
            continue;
        }
        if (token.size() != 2) {
            error = "Pattern tokeni iki hex hane veya wildcard olmalidir: " + token;
            return false;
        }
        const int high = HexValue(token[0]);
        const int low = HexValue(token[1]);
        if (high < 0 || low < 0) {
            error = "Pattern tokeni gecersiz: " + token;
            return false;
        }
        pattern.bytes.push_back(static_cast<std::uint8_t>((high << 4) | low));
        pattern.wildcards.push_back(false);
    }
    if (pattern.bytes.empty()) {
        error = "Pattern bos olamaz";
        return false;
    }
    if (pattern.bytes.size() > kScanChunkSize) {
        error = "Pattern tarama blogundan buyuk";
        return false;
    }
    return true;
}

bool PatternScanner::MatchAt(const std::vector<std::uint8_t>& buffer, std::size_t offset,
                             const CompiledPattern& pattern) {
    if (offset > buffer.size() || pattern.bytes.size() > buffer.size() - offset) {
        return false;
    }
    for (std::size_t i = 0; i < pattern.bytes.size(); ++i) {
        if (!pattern.wildcards[i] && buffer[offset + i] != pattern.bytes[i]) {
            return false;
        }
    }
    return true;
}

bool PatternScanner::FindInModule(MemoryReader& reader, const ModuleInfo& module,
                                  const CompiledPattern& pattern,
                                  std::uintptr_t& match, std::string& error) const {
    match = 0;
    if (module.base == 0 || module.size == 0 || pattern.bytes.empty() ||
        pattern.bytes.size() != pattern.wildcards.size()) {
        error = "Pattern tarama parametreleri gecersiz";
        return false;
    }

    const std::uintptr_t module_end = module.base + static_cast<std::uintptr_t>(module.size);
    if (module_end < module.base) {
        error = "Modul adres araligi tasma uretiyor";
        return false;
    }

    std::uintptr_t current = module.base;
    while (current < module_end) {
        MEMORY_BASIC_INFORMATION information{};
        if (VirtualQueryEx(reader.Handle(), reinterpret_cast<LPCVOID>(current),
                           &information, sizeof(information)) != sizeof(information)) {
            error = "VirtualQueryEx pattern taramasinda basarisiz";
            return false;
        }

        const std::uintptr_t region_base = reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        const std::uintptr_t region_end = region_base + static_cast<std::uintptr_t>(information.RegionSize);
        if (region_end < region_base) {
            error = "Bellek bolgesi adres tasmasi uretti";
            return false;
        }
        if (region_end <= current) {
            error = "Bellek bolgesi ilerlemiyor";
            return false;
        }
        const std::uintptr_t readable_end = std::min(region_end, module_end);
        if (information.State == MEM_COMMIT &&
            MemoryReader::IsReadableProtection(information.Protect) &&
            current >= region_base && current < readable_end) {
            const std::size_t region_size = static_cast<std::size_t>(readable_end - current);
            const std::size_t overlap = pattern.bytes.size() - 1;
            std::size_t region_offset = 0;
            while (region_offset < region_size) {
                const std::size_t remaining = region_size - region_offset;
                const std::size_t wanted = std::min(kScanChunkSize + overlap, remaining);
                std::vector<std::uint8_t> buffer(wanted);
                const std::uintptr_t read_address = current + static_cast<std::uintptr_t>(region_offset);
                if (reader.ReadBytes(read_address, buffer.data(), buffer.size())) {
                    const std::size_t search_limit = std::min(kScanChunkSize, remaining);
                    const std::size_t last_start = wanted >= pattern.bytes.size()
                                                       ? wanted - pattern.bytes.size()
                                                       : 0;
                    const std::size_t limit = std::min(search_limit, last_start + 1);
                    for (std::size_t i = 0; i < limit; ++i) {
                        if (MatchAt(buffer, i, pattern)) {
                            match = read_address + static_cast<std::uintptr_t>(i);
                            return true;
                        }
                    }
                }
                if (remaining <= kScanChunkSize) break;
                region_offset += kScanChunkSize;
            }
        }

        if (readable_end <= current) break;
        current = readable_end;
    }

    error = "Pattern modul icinde bulunamadi";
    return false;
}

} // namespace gmb
````


## `src/dll/memory/memory_reader.h`

````cpp
#ifndef GMB_MEMORY_READER_H
#define GMB_MEMORY_READER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace gmb {

class MemoryReader {
public:
    MemoryReader() = default;
    ~MemoryReader();

    MemoryReader(const MemoryReader&) = delete;
    MemoryReader& operator=(const MemoryReader&) = delete;

    bool Open(DWORD process_id);
    void Close();
    bool IsOpen() const { return process_ != nullptr; }
    HANDLE Handle() const { return process_; }
    DWORD LastError() const { return last_error_; }

    bool IsReadable(std::uintptr_t address, std::size_t size) const;
    bool ReadBytes(std::uintptr_t address, void* output, std::size_t size) const;
    bool ReadPointer(std::uintptr_t address, std::uintptr_t& pointer) const;

    template <typename T>
    bool Read(std::uintptr_t address, T& output) const {
        static_assert(std::is_trivially_copyable<T>::value, "T yalnizca ham veri olabilir");
        return ReadBytes(address, &output, sizeof(T));
    }

    static bool IsReadableProtection(DWORD protection);
    static bool AddOffset(std::uintptr_t base, std::uint32_t offset, std::uintptr_t& result);

private:
    HANDLE process_ = nullptr;
    mutable DWORD last_error_ = ERROR_SUCCESS;
};

} // namespace gmb

#endif
````


## `src/dll/memory/memory_reader.cpp`

````cpp
#include "memory_reader.h"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace gmb {

static_assert(sizeof(void*) == 4, "GameMemoryBridge yalnizca x86 (Win32) hedefler");
static_assert(sizeof(std::uintptr_t) == 4, "uintptr_t dort bayt olmalidir");
static_assert(sizeof(DWORD) == 4, "DWORD dort bayt olmalidir");

MemoryReader::~MemoryReader() {
    Close();
}

bool MemoryReader::Open(DWORD process_id) {
    Close();
    if (process_id == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    process_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, process_id);
    if (process_ == nullptr) {
        last_error_ = GetLastError();
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

void MemoryReader::Close() {
    if (process_ != nullptr) {
        CloseHandle(process_);
        process_ = nullptr;
    }
}

bool MemoryReader::IsReadableProtection(DWORD protection) {
    if ((protection & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    switch (protection & 0xFFu) {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool MemoryReader::AddOffset(std::uintptr_t base, std::uint32_t offset, std::uintptr_t& result) {
    const std::uintptr_t value = static_cast<std::uintptr_t>(offset);
    if (base > std::numeric_limits<std::uintptr_t>::max() - value) {
        return false;
    }
    result = base + value;
    return result >= base;
}

bool MemoryReader::IsReadable(std::uintptr_t address, std::size_t size) const {
    if (process_ == nullptr || address == 0 || size == 0) {
        last_error_ = address == 0 ? ERROR_INVALID_ADDRESS : ERROR_INVALID_PARAMETER;
        return false;
    }
    if (size > std::numeric_limits<std::size_t>::max() - address) {
        last_error_ = ERROR_ARITHMETIC_OVERFLOW;
        return false;
    }

    std::uintptr_t current = address;
    std::size_t remaining = size;
    while (remaining > 0) {
        MEMORY_BASIC_INFORMATION information{};
        const SIZE_T queried = VirtualQueryEx(process_, reinterpret_cast<LPCVOID>(current),
                                              &information, sizeof(information));
        if (queried != sizeof(information)) {
            last_error_ = GetLastError();
            if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        if (information.State != MEM_COMMIT ||
            !IsReadableProtection(information.Protect)) {
            last_error_ = ERROR_NOACCESS;
            return false;
        }

        const std::uintptr_t region_base = reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        if (current < region_base || information.RegionSize > std::numeric_limits<std::size_t>::max()) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t region_offset = static_cast<std::size_t>(current - region_base);
        if (region_offset >= information.RegionSize) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t available = static_cast<std::size_t>(information.RegionSize) - region_offset;
        const std::size_t step = std::min(remaining, available);
        current += step;
        remaining -= step;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::ReadBytes(std::uintptr_t address, void* output, std::size_t size) const {
    if (output == nullptr || size == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    if (!IsReadable(address, size)) {
        return false;
    }

    SIZE_T bytes_read = 0;
    const BOOL ok = ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(address),
                                      output, static_cast<SIZE_T>(size), &bytes_read);
    if (!ok || bytes_read != static_cast<SIZE_T>(size)) {
        last_error_ = GetLastError();
        if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_PARTIAL_COPY;
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::ReadPointer(std::uintptr_t address, std::uintptr_t& pointer) const {
    std::uint32_t value = 0;
    if (!Read(address, value)) {
        return false;
    }
    if (value == 0) {
        last_error_ = ERROR_INVALID_ADDRESS;
        return false;
    }
    pointer = static_cast<std::uintptr_t>(value);
    return true;
}

} // namespace gmb
````


## `src/dll/memory/pointer_chain.h`

````cpp
#ifndef GMB_POINTER_CHAIN_H
#define GMB_POINTER_CHAIN_H

#include <cstdint>
#include <string>
#include <vector>

#include "../../common/config.h"
#include "memory_reader.h"

namespace gmb {

struct PointerStep {
    std::uintptr_t pointer_address = 0;
    std::uintptr_t pointer_value = 0;
    std::uintptr_t next_address = 0;
    std::uint32_t offset = 0;
};

struct PointerChainResult {
    std::uintptr_t base_address = 0;
    std::uintptr_t final_address = 0;
    std::vector<PointerStep> steps;
};

class PointerChainResolver {
public:
    bool Resolve(const PointerChainConfig& definition, std::uintptr_t module_base,
                 MemoryReader& reader, PointerChainResult& result,
                 std::string& error) const;

    static bool ComputeAddress(std::uintptr_t base, std::uint32_t offset,
                               std::uintptr_t& result);
};

} // namespace gmb

#endif
````


## `src/dll/memory/pointer_chain.cpp`

````cpp
#include "pointer_chain.h"

#include <cstdint>
#include <string>
#include <vector>

namespace gmb {

bool PointerChainResolver::ComputeAddress(std::uintptr_t base, std::uint32_t offset,
                                          std::uintptr_t& result) {
    return MemoryReader::AddOffset(base, offset, result);
}

bool PointerChainResolver::Resolve(const PointerChainConfig& definition,
                                   std::uintptr_t module_base,
                                   MemoryReader& reader,
                                   PointerChainResult& result,
                                   std::string& error) const {
    result = PointerChainResult{};
    if (definition.enabled == 0) {
        error = "Pointer zinciri yapilandirilmamis";
        return false;
    }
    if (module_base == 0) {
        error = "Modul base adresi sifir";
        return false;
    }

    std::uintptr_t cursor = 0;
    if (!ComputeAddress(module_base, definition.base_rva, cursor) || cursor == 0) {
        error = "Base RVA adres toplami x86 sinirini asti";
        return false;
    }
    result.base_address = cursor;

    if (definition.offsets.empty()) {
        if (!reader.IsReadable(cursor, 1)) {
            error = "Zincir son adresi okunabilir bir sayfada degil";
            return false;
        }
        result.final_address = cursor;
        return true;
    }

    for (std::size_t i = 0; i < definition.offsets.size(); ++i) {
        PointerStep step{};
        step.offset = definition.offsets[i];
        step.pointer_address = cursor;

        if (!reader.IsReadable(cursor, sizeof(std::uint32_t))) {
            error = "Pointer adresi okunabilir dort bayt icermiyor, adim=" + std::to_string(i);
            return false;
        }
        if (!reader.ReadPointer(cursor, step.pointer_value)) {
            error = "Pointer dereference basarisiz veya sifir, adim=" + std::to_string(i);
            return false;
        }
        if (!ComputeAddress(step.pointer_value, step.offset, step.next_address) ||
            step.next_address == 0) {
            error = "Pointer + offset tasmasi, adim=" + std::to_string(i);
            return false;
        }
        if (!reader.IsReadable(step.next_address, 1)) {
            error = "Pointer hedef sayfasi okunabilir degil, adim=" + std::to_string(i);
            return false;
        }

        result.steps.push_back(step);
        cursor = step.next_address;
    }

    result.final_address = cursor;
    return true;
}

} // namespace gmb
````


## `src/dll/validation/live_validator.h`

````cpp
#ifndef GMB_LIVE_VALIDATOR_H
#define GMB_LIVE_VALIDATOR_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "../transport/shared_snapshot.h"

namespace gmb {

struct ValidationResult {
    bool valid = false;
    std::uint32_t failure_mask = ValidationFailureNone;
    std::string reason;
};

class LiveValidator {
public:
    ValidationResult Validate(const CreatureSnapshot& snapshot, const ValidationRules& rules) const;
    static bool IsFinite(float value);
    static std::size_t BoundedNameLength(const char* name, std::size_t capacity);
};

class ValidationTracker {
public:
    void Reset();
    ValidationResult Update(const CreatureSnapshot& snapshot, const ValidationRules& rules);
    std::uint32_t ValidStreak() const { return valid_streak_; }
    std::uint32_t InvalidStreak() const { return invalid_streak_; }

private:
    LiveValidator validator_{};
    std::uint32_t valid_streak_ = 0;
    std::uint32_t invalid_streak_ = 0;
};

} // namespace gmb

#endif
````


## `src/dll/validation/live_validator.cpp`

````cpp
#include "live_validator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace gmb {
namespace {

void AddFailure(ValidationResult& result, std::uint32_t flag, const char* reason) {
    if ((result.failure_mask & flag) == 0) {
        if (!result.reason.empty()) result.reason += "; ";
        result.reason += reason;
    }
    result.failure_mask |= flag;
}

} // namespace

bool LiveValidator::IsFinite(float value) {
    return std::isfinite(value);
}

std::size_t LiveValidator::BoundedNameLength(const char* name, std::size_t capacity) {
    if (name == nullptr) return 0;
    std::size_t length = 0;
    while (length < capacity && name[length] != '\0') {
        ++length;
    }
    return length;
}

ValidationResult LiveValidator::Validate(const CreatureSnapshot& snapshot,
                                         const ValidationRules& rules) const {
    ValidationResult result{};

    if (snapshot.max_hp < rules.min_max_hp || snapshot.max_hp > rules.max_hp_limit) {
        AddFailure(result, ValidationFailureHp, "max_hp sinir disi");
    }
    if (snapshot.hp < 0) {
        AddFailure(result, ValidationFailureHp, "hp negatif");
    }
    if (snapshot.hp == 0 && rules.allow_dead == 0) {
        AddFailure(result, ValidationFailureHp, "olu karakter kabul edilmiyor");
    }
    if (rules.allow_hp_above_max == 0 && snapshot.hp > snapshot.max_hp) {
        AddFailure(result, ValidationFailureHp, "hp max_hp degerini asiyor");
    }

    if (rules.require_sp != 0) {
        if (snapshot.max_sp < rules.min_max_sp || snapshot.max_sp > rules.max_sp_limit) {
            AddFailure(result, ValidationFailureSp, "max_sp sinir disi");
        }
        if (snapshot.sp < 0 || snapshot.sp > snapshot.max_sp) {
            AddFailure(result, ValidationFailureSp, "sp aralik disi");
        }
    }

    if (!IsFinite(snapshot.x) || !IsFinite(snapshot.y) ||
        std::fabs(snapshot.x) > rules.max_abs_coordinate ||
        std::fabs(snapshot.y) > rules.max_abs_coordinate) {
        AddFailure(result, ValidationFailurePosition, "X/Y konumu gecersiz");
    }
    if (rules.require_z != 0 &&
        (!IsFinite(snapshot.z) || std::fabs(snapshot.z) > rules.max_abs_coordinate)) {
        AddFailure(result, ValidationFailurePosition, "Z konumu gecersiz");
    }

    const std::size_t name_length = BoundedNameLength(snapshot.name, kMaxNameLength);
    if (rules.require_name != 0) {
        if (name_length < rules.min_name_length || name_length > rules.max_name_length) {
            AddFailure(result, ValidationFailureName, "isim uzunlugu gecersiz");
        }
        for (std::size_t i = 0; i < name_length; ++i) {
            const unsigned char ch = static_cast<unsigned char>(snapshot.name[i]);
            if (ch < 0x20 || ch == 0x7F) {
                AddFailure(result, ValidationFailureName, "isim kontrol karakteri iceriyor");
                break;
            }
        }
    }

    result.valid = result.failure_mask == ValidationFailureNone;
    if (result.valid) {
        result.reason = "OK";
    }
    return result;
}

void ValidationTracker::Reset() {
    valid_streak_ = 0;
    invalid_streak_ = 0;
}

ValidationResult ValidationTracker::Update(const CreatureSnapshot& snapshot,
                                           const ValidationRules& rules) {
    ValidationResult result = validator_.Validate(snapshot, rules);
    if (result.valid) {
        ++valid_streak_;
        invalid_streak_ = 0;
    } else {
        ++invalid_streak_;
        valid_streak_ = 0;
    }
    return result;
}

} // namespace gmb
````


## `src/dll/validation/retry_policy.h`

````cpp
#ifndef GMB_RETRY_POLICY_H
#define GMB_RETRY_POLICY_H

#include <cstdint>

#include "../transport/shared_snapshot.h"

namespace gmb {

struct RetryDecision {
    BridgeState state = BridgeState::Retry;
    ChainSelection chain = ChainSelection::Primary;
    std::uint32_t delay_ms = 0;
    bool switched_chain = false;
};

class RetryPolicy {
public:
    void Configure(const RuntimeSettings& settings);
    void Reset(ChainSelection chain = ChainSelection::Primary);
    void ForceChain(ChainSelection chain);

    bool CanAttempt(std::int64_t now_ms) const;
    RetryDecision OnSuccess(std::int64_t now_ms);
    RetryDecision OnFailure(std::int64_t now_ms, bool fallback_available);

    ChainSelection CurrentChain() const { return chain_; }
    std::uint32_t ConsecutiveFailures() const { return consecutive_failures_; }
    std::uint32_t TotalRetries() const { return total_retries_; }
    std::int64_t NextAttemptMs() const { return next_attempt_ms_; }

private:
    std::uint32_t ComputeDelay() const;

    RuntimeSettings settings_{};
    ChainSelection chain_ = ChainSelection::Primary;
    std::uint32_t consecutive_failures_ = 0;
    std::uint32_t total_retries_ = 0;
    std::int64_t next_attempt_ms_ = 0;
};

} // namespace gmb

#endif
````


## `src/dll/validation/retry_policy.cpp`

````cpp
#include "retry_policy.h"

#include <algorithm>
#include <cstdint>

namespace gmb {

void RetryPolicy::Configure(const RuntimeSettings& settings) {
    settings_ = settings;
    if (settings_.retry_base_delay_ms == 0) settings_.retry_base_delay_ms = 100;
    if (settings_.retry_max_delay_ms < settings_.retry_base_delay_ms) {
        settings_.retry_max_delay_ms = settings_.retry_base_delay_ms;
    }
    if (settings_.failures_before_fallback == 0) settings_.failures_before_fallback = 3;
}

void RetryPolicy::Reset(ChainSelection chain) {
    chain_ = chain;
    consecutive_failures_ = 0;
    total_retries_ = 0;
    next_attempt_ms_ = 0;
}

void RetryPolicy::ForceChain(ChainSelection chain) {
    chain_ = chain;
    consecutive_failures_ = 0;
    next_attempt_ms_ = 0;
}

bool RetryPolicy::CanAttempt(std::int64_t now_ms) const {
    return now_ms >= next_attempt_ms_;
}

RetryDecision RetryPolicy::OnSuccess(std::int64_t now_ms) {
    consecutive_failures_ = 0;
    next_attempt_ms_ = now_ms + static_cast<std::int64_t>(settings_.poll_interval_ms);
    RetryDecision decision{};
    decision.chain = chain_;
    decision.state = chain_ == ChainSelection::Fallback ? BridgeState::Fallback : BridgeState::Running;
    decision.delay_ms = settings_.poll_interval_ms;
    return decision;
}

RetryDecision RetryPolicy::OnFailure(std::int64_t now_ms, bool fallback_available) {
    ++consecutive_failures_;
    ++total_retries_;

    RetryDecision decision{};
    decision.chain = chain_;
    decision.switched_chain = false;

    if (chain_ == ChainSelection::Primary && fallback_available &&
        consecutive_failures_ >= settings_.failures_before_fallback) {
        chain_ = ChainSelection::Fallback;
        decision.chain = chain_;
        decision.switched_chain = true;
        consecutive_failures_ = 0;
        next_attempt_ms_ = now_ms;
        decision.delay_ms = 0;
        decision.state = BridgeState::Fallback;
        return decision;
    }

    const std::uint32_t delay = ComputeDelay();
    next_attempt_ms_ = now_ms + static_cast<std::int64_t>(delay);
    decision.delay_ms = delay;
    decision.state = consecutive_failures_ >= settings_.max_retries_before_error
                         ? BridgeState::Error
                         : (chain_ == ChainSelection::Fallback ? BridgeState::Fallback : BridgeState::Retry);
    return decision;
}

std::uint32_t RetryPolicy::ComputeDelay() const {
    const std::uint32_t base = std::max<std::uint32_t>(settings_.retry_base_delay_ms, 10);
    const std::uint32_t maximum = std::max(settings_.retry_max_delay_ms, base);
    const std::uint32_t exponent = std::min<std::uint32_t>(
        consecutive_failures_ == 0 ? 0 : consecutive_failures_ - 1, 10);
    std::uint64_t delay = static_cast<std::uint64_t>(base) << exponent;
    if (delay > maximum) delay = maximum;

    // Ayni anda birden fazla kopru retry yaparsa kilitlenmeyi azaltan,
    // tekrarlanabilir kucuk bir geri besleme sapmasi.
    const std::uint32_t jitter_percent = (consecutive_failures_ % 3u) * 5u;
    delay += (delay * jitter_percent) / 100u;
    if (delay > maximum) delay = maximum;
    return static_cast<std::uint32_t>(delay);
}

} // namespace gmb
````


## `src/dll/mapping/raw_structs.h`

````cpp
#ifndef GMB_RAW_STRUCTS_H
#define GMB_RAW_STRUCTS_H

#include <cstdint>
#include <type_traits>

#include "../transport/shared_snapshot.h"

namespace gmb {

enum class ValueType : std::uint32_t {
    Int32 = 0,
    UInt32 = 1,
    Float32 = 2,
    Ascii = 3
};

// Tum alanlar config/offsets_default.json icinden okunur. Buradaki degerler
// yalnizca guvenli varsayilandir; canli surece ait adres veya RVA icermez.
struct CreatureOffsets {
    std::uint32_t hp = 0x00;
    std::uint32_t max_hp = 0x04;
    std::uint32_t sp = 0x08;
    std::uint32_t max_sp = 0x0C;
    std::uint32_t position_x = 0x10;
    std::uint32_t position_y = 0x14;
    std::uint32_t position_z = 0x18;
    std::uint32_t name = 0x20;
    std::uint32_t name_capacity = 32;
    ValueType hp_type = ValueType::Int32;
    ValueType sp_type = ValueType::Int32;
    ValueType position_type = ValueType::Float32;
    std::uint32_t has_sp = 1;
    std::uint32_t has_position = 1;
    std::uint32_t has_name = 1;
};

struct RawCreature {
    std::int32_t hp = 0;
    std::int32_t max_hp = 0;
    std::int32_t sp = 0;
    std::int32_t max_sp = 0;
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    char name[kMaxNameLength] = {};
};

static_assert(sizeof(CreatureOffsets) == 60, "CreatureOffsets beklenmeyen ABI boyutuna sahip");
static_assert(std::is_standard_layout<CreatureOffsets>::value, "CreatureOffsets standart yerlesim olmalidir");
static_assert(std::is_trivially_copyable<RawCreature>::value, "RawCreature kopyalanabilir olmalidir");

} // namespace gmb

#endif
````


## `src/dll/mapping/ascii_value_parser.h`

````cpp
#ifndef GMB_ASCII_VALUE_PARSER_H
#define GMB_ASCII_VALUE_PARSER_H

#include <cstddef>
#include <cstdint>

namespace gmb {

// Tek bir ASCII sayi alaninin guvenli ayrisma sonucu.
// "3337"        -> value=3337, maximum=3337, has_maximum=false
// "3337/3337"   -> value=3337, maximum=3337, has_maximum=true
// "3337 / 3337" -> value=3337, maximum=3337, has_maximum=true
struct AsciiValue {
    std::int32_t value = 0;
    std::int32_t maximum = 0;
    bool has_maximum = false;
};

namespace ascii_detail {

inline bool IsDigit(char ch) {
    return ch >= '0' && ch <= '9';
}

inline bool IsSpace(char ch) {
    return ch == ' ' || ch == '\t';
}

inline void SkipSpaces(const char* text, std::size_t length, std::size_t& position) {
    while (position < length && IsSpace(text[position])) {
        ++position;
    }
}

inline bool ParseNumber(const char* text, std::size_t length, std::size_t& position,
                        std::int32_t& output) {
    SkipSpaces(text, length, position);
    if (position >= length || !IsDigit(text[position])) {
        return false;
    }

    std::uint32_t value = 0;
    while (position < length && IsDigit(text[position])) {
        const std::uint32_t digit = static_cast<std::uint32_t>(text[position] - '0');
        if (value > (2147483647u - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
        ++position;
    }
    output = static_cast<std::int32_t>(value);
    return true;
}

} // namespace ascii_detail

// Uzunluk NUL terminatoru icermez. Yalnizca su bicimler kabul edilir:
//   sayi
//   sayi / sayi
//   sayi sayi
// Sayilarin onunde/arkasinda bosluk veya sekme bulunabilir. Baska her
// karakter, tasma, bos metin ve eksik ikinci sayi gecersizdir.
inline bool ParseAsciiValue(const char* text, std::size_t length, AsciiValue& output) {
    output = AsciiValue{};
    if (text == nullptr || length == 0) {
        return false;
    }

    std::size_t position = 0;
    std::int32_t current = 0;
    if (!ascii_detail::ParseNumber(text, length, position, current)) {
        return false;
    }

    output.value = current;
    // Tek sayili metinlerde maksimum bilinmez. Current degerini guvenli bir
    // alt sinir olarak kullanmak, validation'in bunu "hp > max_hp" diye
    // elemesini onler; has_maximum false kalir.
    output.maximum = current;

    const std::size_t first_end = position;
    ascii_detail::SkipSpaces(text, length, position);
    if (position == length) {
        return true;
    }

    if (text[position] == '/') {
        ++position;
    } else if (position == first_end) {
        // Ilk sayidan sonra ayirici yok.
        return false;
    }
    // Buraya yalnizca '/' veya en az bir bosluk ayiricisi ile gelinir.

    std::int32_t maximum = 0;
    if (!ascii_detail::ParseNumber(text, length, position, maximum)) {
        return false;
    }
    ascii_detail::SkipSpaces(text, length, position);
    if (position != length) {
        return false;
    }

    output.maximum = maximum;
    output.has_maximum = true;
    return true;
}

} // namespace gmb

#endif
````


## `src/dll/mapping/data_mapper.h`

````cpp
#ifndef GMB_DATA_MAPPER_H
#define GMB_DATA_MAPPER_H

#include <cstdint>
#include <string>

#include "../memory/memory_reader.h"
#include "raw_structs.h"

namespace gmb {

class DataMapper {
public:
    bool ReadCreature(MemoryReader& reader, const CreatureOffsets& offsets,
                      std::uintptr_t final_address, RawCreature& output,
                      std::string& error) const;

    static bool ReadInt32Value(MemoryReader& reader, std::uintptr_t address,
                               ValueType type, std::int32_t& output);
    static bool ReadFloatValue(MemoryReader& reader, std::uintptr_t address,
                               ValueType type, float& output);
    static bool ReadAsciiValue(MemoryReader& reader, std::uintptr_t address,
                               std::int32_t& current, std::int32_t& maximum,
                               std::string& error);
};

} // namespace gmb

#endif
````


## `src/dll/mapping/data_mapper.cpp`

````cpp
#include "data_mapper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "ascii_value_parser.h"

namespace gmb {
namespace {

constexpr std::size_t kAsciiReadCapacity = 32;

bool FieldAddress(std::uintptr_t base, std::uint32_t offset, std::size_t size,
                  std::uintptr_t& address) {
    if (!MemoryReader::AddOffset(base, offset, address) || address == 0) {
        return false;
    }
    if (size > std::numeric_limits<std::uintptr_t>::max() - address) {
        return false;
    }
    return true;
}

bool ReadNameBytes(MemoryReader& reader, std::uintptr_t address, std::size_t capacity,
                   char (&output)[kMaxNameLength]) {
    std::array<unsigned char, kMaxNameLength> buffer{};
    const std::size_t read_size = std::min<std::size_t>(capacity, kMaxNameLength - 1);
    if (!reader.ReadBytes(address, buffer.data(), read_size)) {
        return false;
    }
    std::size_t length = 0;
    while (length < read_size && buffer[length] != 0) {
        output[length] = static_cast<char>(buffer[length]);
        ++length;
    }
    output[length] = '\0';
    return true;
}

} // namespace

bool DataMapper::ReadInt32Value(MemoryReader& reader, std::uintptr_t address,
                                ValueType type, std::int32_t& output) {
    switch (type) {
    case ValueType::Int32: {
        std::int32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = value;
        return true;
    }
    case ValueType::UInt32: {
        std::uint32_t value = 0;
        if (!reader.Read(address, value) || value > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
            return false;
        }
        output = static_cast<std::int32_t>(value);
        return true;
    }
    case ValueType::Float32: {
        float value = 0.0F;
        if (!reader.Read(address, value) || !std::isfinite(value) ||
            value < -2147483648.0F || value >= 2147483648.0F) {
            return false;
        }
        output = static_cast<std::int32_t>(value);
        return true;
    }
    case ValueType::Ascii: {
        std::int32_t maximum = 0;
        std::string error;
        return ReadAsciiValue(reader, address, output, maximum, error);
    }
    default:
        return false;
    }
}

bool DataMapper::ReadFloatValue(MemoryReader& reader, std::uintptr_t address,
                                ValueType type, float& output) {
    switch (type) {
    case ValueType::Int32: {
        std::int32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = static_cast<float>(value);
        return true;
    }
    case ValueType::UInt32: {
        std::uint32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = static_cast<float>(value);
        return true;
    }
    case ValueType::Float32: {
        float value = 0.0F;
        if (!reader.Read(address, value) || !std::isfinite(value)) return false;
        output = value;
        return true;
    }
    default:
        return false;
    }
}

bool DataMapper::ReadAsciiValue(MemoryReader& reader, std::uintptr_t address,
                                std::int32_t& current, std::int32_t& maximum,
                                std::string& error) {
    if (address == 0) {
        error = "ASCII deger adresi sifir";
        return false;
    }

    char buffer[kAsciiReadCapacity] = {};
    std::size_t length = 0;
    bool terminated = false;

    // Her bayt MemoryReader tarafindan ayri ayri VirtualQueryEx ve tam-boyut
    // ReadProcessMemory dogrulamasindan gecer. Boylece okunamayan bir sayfaya
    // veya 32 bayt sinirinin disina asla tasma yapilmaz.
    for (; length < kAsciiReadCapacity; ++length) {
        std::uintptr_t cursor = 0;
        if (!MemoryReader::AddOffset(address, static_cast<std::uint32_t>(length), cursor)) {
            error = "ASCII deger adresi x86 sinirini asti";
            return false;
        }

        unsigned char byte = 0;
        if (!reader.Read(cursor, byte)) {
            error = "ASCII deger bellekten okunamadi";
            return false;
        }
        if (byte == 0) {
            terminated = true;
            break;
        }
        if (byte < 0x20 || byte > 0x7E) {
            error = "ASCII deger gecersiz/okunamayan karakter iceriyor";
            return false;
        }
        buffer[length] = static_cast<char>(byte);
    }

    if (!terminated) {
        error = "ASCII deger 32 bayt icinde NUL ile sonlanmiyor";
        return false;
    }

    AsciiValue parsed{};
    if (!ParseAsciiValue(buffer, length, parsed)) {
        error = "ASCII deger sayiya cevrilemedi";
        return false;
    }

    current = parsed.value;
    maximum = parsed.maximum;
    return true;
}

bool DataMapper::ReadCreature(MemoryReader& reader, const CreatureOffsets& offsets,
                              std::uintptr_t final_address, RawCreature& output,
                              std::string& error) const {
    output = RawCreature{};
    if (final_address == 0) {
        error = "Final adres sifir";
        return false;
    }

    std::uintptr_t address = 0;
    if (offsets.hp_type == ValueType::Ascii) {
        // ASCII kipinde max_hp ayni metindeki '/' sonrasindan gelir;
        // CreatureOffsets::max_hp bu kipte kullanilmaz.
        if (!FieldAddress(final_address, offsets.hp, 1, address)) {
            error = "ASCII HP adresi gecersiz";
            return false;
        }
        if (!ReadAsciiValue(reader, address, output.hp, output.max_hp, error)) {
            return false;
        }
    } else {
        if (!FieldAddress(final_address, offsets.hp, sizeof(std::int32_t), address) ||
            !ReadInt32Value(reader, address, offsets.hp_type, output.hp)) {
            error = "HP alani okunamadi";
            return false;
        }
        if (!FieldAddress(final_address, offsets.max_hp, sizeof(std::int32_t), address) ||
            !ReadInt32Value(reader, address, offsets.hp_type, output.max_hp)) {
            error = "MaxHP alani okunamadi";
            return false;
        }
    }

    if (offsets.has_sp != 0) {
        if (offsets.sp_type == ValueType::Ascii) {
            // ASCII kipinde max_sp ayni metindeki '/' sonrasindan gelir;
            // CreatureOffsets::max_sp bu kipte kullanilmaz.
            if (!FieldAddress(final_address, offsets.sp, 1, address)) {
                error = "ASCII SP adresi gecersiz";
                return false;
            }
            if (!ReadAsciiValue(reader, address, output.sp, output.max_sp, error)) {
                return false;
            }
        } else {
            if (!FieldAddress(final_address, offsets.sp, sizeof(std::int32_t), address) ||
                !ReadInt32Value(reader, address, offsets.sp_type, output.sp) ||
                !FieldAddress(final_address, offsets.max_sp, sizeof(std::int32_t), address) ||
                !ReadInt32Value(reader, address, offsets.sp_type, output.max_sp)) {
                error = "SP alanlari okunamadi";
                return false;
            }
        }
    }

    if (offsets.has_position != 0) {
        if (!FieldAddress(final_address, offsets.position_x, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.x) ||
            !FieldAddress(final_address, offsets.position_y, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.y) ||
            !FieldAddress(final_address, offsets.position_z, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.z)) {
            error = "Konum alanlari okunamadi";
            return false;
        }
    }

    if (offsets.has_name != 0) {
        if (offsets.name_capacity == 0 || offsets.name_capacity > kMaxNameLength - 1 ||
            !FieldAddress(final_address, offsets.name, offsets.name_capacity, address) ||
            !ReadNameBytes(reader, address, offsets.name_capacity, output.name)) {
            error = "Isim alani okunamadi";
            return false;
        }
    }
    return true;
}

} // namespace gmb
````


## `src/dll/mapping/adapter_layer.h`

````cpp
#ifndef GMB_ADAPTER_LAYER_H
#define GMB_ADAPTER_LAYER_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "raw_structs.h"

namespace gmb {

class AdapterLayer {
public:
    CreatureSnapshot Adapt(const RawCreature& raw, std::uint64_t sample_id,
                           std::uint64_t timestamp_ms) const;
    static std::string SanitizeName(const char* raw, std::size_t capacity);
};

} // namespace gmb

#endif
````


## `src/dll/mapping/adapter_layer.cpp`

````cpp
#include "adapter_layer.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace gmb {

std::string AdapterLayer::SanitizeName(const char* raw, std::size_t capacity) {
    if (raw == nullptr || capacity == 0) return std::string();
    std::string output;
    output.reserve(std::min<std::size_t>(capacity, 32));
    for (std::size_t i = 0; i < capacity && raw[i] != '\0'; ++i) {
        const unsigned char ch = static_cast<unsigned char>(raw[i]);
        if (ch < 0x20 || ch == 0x7F) {
            break;
        }
        output.push_back(static_cast<char>(ch));
    }
    const std::string::size_type first = output.find_first_not_of(' ');
    if (first == std::string::npos) return std::string();
    const std::string::size_type last = output.find_last_not_of(' ');
    return output.substr(first, last - first + 1);
}

CreatureSnapshot AdapterLayer::Adapt(const RawCreature& raw, std::uint64_t sample_id,
                                     std::uint64_t timestamp_ms) const {
    CreatureSnapshot snapshot{};
    snapshot.hp = raw.hp;
    snapshot.max_hp = raw.max_hp;
    snapshot.sp = raw.sp;
    snapshot.max_sp = raw.max_sp;
    snapshot.x = raw.x;
    snapshot.y = raw.y;
    snapshot.z = raw.z;
    snapshot.sample_id = sample_id;
    snapshot.timestamp_ms = timestamp_ms;
    snapshot.valid = 0;

    const std::string name = SanitizeName(raw.name, kMaxNameLength);
    const std::size_t count = std::min<std::size_t>(name.size(), kMaxNameLength - 1);
    for (std::size_t i = 0; i < count; ++i) {
        snapshot.name[i] = name[i];
    }
    snapshot.name[count] = '\0';
    return snapshot;
}

} // namespace gmb
````


## `src/dll/logging/file_logger.h`

````cpp
#ifndef GMB_FILE_LOGGER_H
#define GMB_FILE_LOGGER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace gmb {

enum class LogLevel : std::uint32_t {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3
};

class FileLogger {
public:
    FileLogger() = default;
    ~FileLogger();

    FileLogger(const FileLogger&) = delete;
    FileLogger& operator=(const FileLogger&) = delete;

    bool Open(const std::string& path, std::string& error);
    void Close();
    bool Clear(std::string& error);
    bool IsOpen() const;
    std::string Path() const;

    void Log(LogLevel level, const std::string& message);
    void Debug(const std::string& message) { Log(LogLevel::Debug, message); }
    void Info(const std::string& message) { Log(LogLevel::Info, message); }
    void Warning(const std::string& message) { Log(LogLevel::Warning, message); }
    void Error(const std::string& message) { Log(LogLevel::Error, message); }

private:
    mutable std::mutex mutex_;
    std::FILE* file_ = nullptr;
    std::string path_;
};

} // namespace gmb

#endif
````


## `src/dll/logging/file_logger.cpp`

````cpp
#include "file_logger.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

namespace gmb {
namespace {

const char* LevelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warning: return "WARN";
    case LogLevel::Error: return "ERROR";
    default: return "LOG";
    }
}

} // namespace

FileLogger::~FileLogger() {
    Close();
}

bool FileLogger::Open(const std::string& path, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    path_ = path;
    std::error_code ec;
    const std::filesystem::path file_path(path);
    const std::filesystem::path parent = file_path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "Log klasoru olusturulamadi: " + parent.string();
            return false;
        }
    }
    if (fopen_s(&file_, path.c_str(), "ab") != 0 || file_ == nullptr) {
        error = "Log dosyasi acilamadi: " + path;
        file_ = nullptr;
        return false;
    }
    return true;
}

void FileLogger::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        std::fflush(file_);
        std::fclose(file_);
        file_ = nullptr;
    }
}

bool FileLogger::Clear(std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (path_.empty()) {
        error = "Log yolu tanimli degil";
        return false;
    }
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    if (fopen_s(&file_, path_.c_str(), "wb") != 0 || file_ == nullptr) {
        error = "Log dosyasi temizlenemedi: " + path_;
        file_ = nullptr;
        return false;
    }
    std::fflush(file_);
    return true;
}

bool FileLogger::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return file_ != nullptr;
}

std::string FileLogger::Path() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return path_;
}

void FileLogger::Log(LogLevel level, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ == nullptr) return;

    SYSTEMTIME time{};
    GetLocalTime(&time);
    char timestamp[64] = {};
    std::snprintf(timestamp, sizeof(timestamp),
                  "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  static_cast<unsigned int>(time.wYear),
                  static_cast<unsigned int>(time.wMonth),
                  static_cast<unsigned int>(time.wDay),
                  static_cast<unsigned int>(time.wHour),
                  static_cast<unsigned int>(time.wMinute),
                  static_cast<unsigned int>(time.wSecond),
                  static_cast<unsigned int>(time.wMilliseconds));

    char line[1024] = {};
    std::snprintf(line, sizeof(line), "[%s] [%-5s] %s\n",
                  timestamp, LevelName(level), message.c_str());
    std::fputs(line, file_);
    std::fflush(file_);
}

} // namespace gmb
````


## `src/dll/transport/shared_snapshot.h`

````cpp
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
````


## `src/dll/transport/ipc_bridge.h`

````cpp
#ifndef GMB_IPC_BRIDGE_H
#define GMB_IPC_BRIDGE_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "shared_snapshot.h"

namespace gmb {

class IpcBridge {
public:
    IpcBridge() = default;
    ~IpcBridge();

    IpcBridge(const IpcBridge&) = delete;
    IpcBridge& operator=(const IpcBridge&) = delete;

    bool CreateServer(std::string& error);
    bool ConnectClient(std::string& error);
    void Close();
    bool IsConnected() const { return view_ != nullptr; }

    bool PublishTelemetry(const BridgeTelemetry& telemetry);
    bool ReadTelemetry(BridgeTelemetry& telemetry) const;

    bool PollCommand(SharedCommand& command, std::uint32_t& sequence) const;
    bool AcknowledgeCommand(std::uint32_t sequence, std::uint32_t result_code,
                            const std::string& message);

    bool SendCommand(const SharedCommand& command, std::uint32_t timeout_ms,
                     std::string& message);

    bool AppendEvent(std::uint64_t timestamp_ms, std::uint32_t level,
                     const std::string& text);
    bool ReadEvents(std::uint64_t last_sequence,
                    std::vector<SharedEvent>& events) const;

private:
    static volatile LONG* SequencePointer(std::int32_t* value);
    static volatile LONG* SequencePointer(std::uint32_t* value);

    HANDLE mapping_ = nullptr;
    SharedBlock* view_ = nullptr;
    bool server_ = false;
    std::uint32_t next_command_id_ = 0;
    mutable std::mutex command_mutex_;
};

} // namespace gmb

#endif
````


## `src/dll/transport/ipc_bridge.cpp`

````cpp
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
````


## `src/host/main.cpp`

````cpp
#include <windows.h>
#include <conio.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "../common/string_utils.h"
#include "controls/command_controller.h"
#include "core/injector.h"
#include "core/logic_engine.h"
#include "core/state_store.h"
#include "diagnostics/health_monitor.h"
#include "ui/dashboard_ui.h"

namespace {

std::atomic<bool> g_console_stop{false};

BOOL WINAPI ConsoleHandler(DWORD control_type) {
    switch (control_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        g_console_stop.store(true);
        return TRUE;
    default:
        return FALSE;
    }
}

struct Options {
    DWORD pid = 0;
    bool no_inject = false;
    bool autostart = false;
    bool help = false;
    std::wstring dll_path;
    std::wstring config_path;
};

void PrintUsage() {
    std::wcout
        << L"GameMemoryBridgeHost.exe [--pid <PID>] [--dll <GameMemoryBridge.dll>]\n"
        << L"                        [--config <offsets_default.json>] [--no-inject]\n"
        << L"                        [--autostart]\n\n"
        << L"--pid         Hedef x86 surec kimligi. Belirtilmezse mevcut IPC'ye baglanir.\n"
        << L"--dll         Enjekte edilecek x86 DLL. Varsayilan: host yanindaki DLL.\n"
        << L"--config      DLL'e yukletilecek JSON config.\n"
        << L"--no-inject   PID verilse bile enjeksiyon yapma; yalnizca IPC'ye baglan.\n"
        << L"--autostart   IPC baglaninca Baslat komutu gonder.\n";
}

bool ParseOptions(int argc, wchar_t** argv, Options& options, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring argument = argv[i];
        auto next_value = [&](std::wstring& value) -> bool {
            if (i + 1 >= argc) return false;
            value = argv[++i];
            return true;
        };
        if (argument == L"--help" || argument == L"-h" || argument == L"/?") {
            options.help = true;
        } else if (argument == L"--pid") {
            std::wstring value;
            if (!next_value(value)) {
                error = "--pid deger bekliyor";
                return false;
            }
            wchar_t* end = nullptr;
            const unsigned long parsed = std::wcstoul(value.c_str(), &end, 10);
            if (end != value.c_str() + value.size() || parsed == 0) {
                error = "--pid gecersiz";
                return false;
            }
            options.pid = static_cast<DWORD>(parsed);
        } else if (argument == L"--dll") {
            if (!next_value(options.dll_path)) {
                error = "--dll yol bekliyor";
                return false;
            }
        } else if (argument == L"--config") {
            if (!next_value(options.config_path)) {
                error = "--config yol bekliyor";
                return false;
            }
        } else if (argument == L"--no-inject") {
            options.no_inject = true;
        } else if (argument == L"--autostart") {
            options.autostart = true;
        } else {
            error = "Bilinmeyen arguman: " + gmb::WideToUtf8(argument);
            return false;
        }
    }
    return true;
}

std::wstring HostDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return std::wstring();
    return std::filesystem::path(buffer).parent_path().wstring();
}

std::wstring FullPath(const std::wstring& path) {
    if (path.empty()) return path;
    const DWORD required = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (required == 0) return path;
    std::wstring output(required, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), required, output.data(), nullptr);
    if (written == 0 || written >= required) return path;
    output.resize(written);
    return output;
}

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

bool IsQuitWord(const std::string& line) {
    std::string value;
    for (const unsigned char ch : line) {
        if (std::isspace(ch) == 0) value.push_back(static_cast<char>(std::tolower(ch)));
    }
    return value == "q" || value == "quit" || value == "exit" || value == "cikis";
}

void HandleFunctionKey(int key, gmb::CommandController& controller,
                       gmb::StateStore& store) {
    std::string message;
    switch (key) {
    case 59: controller.Start(message); break;                 // F1
    case 60: controller.Stop(message); break;                  // F2
    case 61: controller.Resume(message); break;                // F3
    case 62: controller.Rescan(message); break;                // F4
    case 63: controller.UseFallback(message); break;           // F5
    case 64: controller.UsePrimary(message); break;            // F6
    case 65: {                                                 // F7
        const std::uint32_t current = controller.PollInterval();
        const std::uint32_t next = current > 60 ? current - 50 : 10;
        controller.SetPollInterval(next, message);
        break;
    }
    case 66: {                                                 // F8
        const std::uint32_t current = controller.PollInterval();
        const std::uint32_t next = std::min<std::uint32_t>(current + 50, 60000);
        controller.SetPollInterval(next, message);
        break;
    }
    case 67: {                                                 // F9
        const gmb::HostState state = store.Snapshot();
        const std::uint32_t current = state.telemetry.settings.required_valid_samples;
        const std::uint32_t next = current == 1 ? 3 : (current == 3 ? 5 : 1);
        controller.SetRequiredValidSamples(next, message);
        break;
    }
    case 68: controller.EmergencyStop(message); break;          // F10
    case 133: controller.LoadConfig(std::string(), message); break; // F11
    case 134: controller.SaveConfig(std::string(), message); break; // F12
    default: break;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    Options options{};
    std::string option_error;
    if (!ParseOptions(argc, argv, options, option_error)) {
        std::cerr << "Arguman hatasi: " << option_error << "\n";
        PrintUsage();
        return 2;
    }
    if (options.help) {
        PrintUsage();
        return 0;
    }

    const std::wstring host_directory = HostDirectory();
    if (options.dll_path.empty() && !host_directory.empty()) {
        options.dll_path = (std::filesystem::path(host_directory) / L"GameMemoryBridge.dll").wstring();
    }
    if (options.config_path.empty() && !host_directory.empty()) {
        const std::filesystem::path candidate =
            std::filesystem::path(host_directory) / L"config" / L"offsets_default.json";
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec)) {
            options.config_path = candidate.wstring();
        }
    }

    if (options.pid != 0 && !options.no_inject) {
        const std::wstring full_dll = FullPath(options.dll_path);
        std::string error;
        std::wcout << L"x86 DLL yukleniyor: " << full_dll << L"\n";
        if (!gmb::InjectLibrary(options.pid, full_dll, error)) {
            std::cerr << "Enjeksiyon basarisiz: " << error << "\n";
            return 3;
        }
        std::wcout << L"DLL yukleme istegi tamamlandi.\n";
    }

    SetConsoleCtrlHandler(&ConsoleHandler, TRUE);

    gmb::IpcBridge ipc;
    gmb::StateStore store;
    gmb::CommandController controller(ipc, store);
    gmb::LogicEngine logic;
    gmb::HealthMonitor health(store, options.pid);
    gmb::DashboardUi ui;

    const std::string config_path_utf8 = gmb::WideToUtf8(options.config_path);
    if (!config_path_utf8.empty()) {
        store.SetConfigPath(config_path_utf8);
    }
    if (!ui.Initialize()) {
        std::cerr << "Konsol arayuzu baslatilamadi.\n";
        return 4;
    }
    health.Start();

    bool connected = false;
    bool config_sent = false;
    bool start_sent = false;
    bool quit = false;
    int read_failures = 0;
    std::uint64_t next_connect_ms = 0;
    std::uint64_t next_render_ms = 0;
    std::string input_line;
    std::string message;

    while (!quit && !g_console_stop.load()) {
        const std::uint64_t now = NowMs();

        if (!connected && now >= next_connect_ms) {
            std::string error;
            if (ipc.ConnectClient(error)) {
                connected = true;
                read_failures = 0;
                store.SetConnected(true);
                if (!config_path_utf8.empty() && !config_sent) {
                    controller.LoadConfig(config_path_utf8, message);
                    config_sent = true;
                }
                if (options.autostart && !start_sent) {
                    controller.Start(message);
                    start_sent = true;
                }
            } else {
                store.SetConnected(false);
                next_connect_ms = now + 500;
            }
        }

        if (connected) {
            gmb::BridgeTelemetry telemetry{};
            if (ipc.ReadTelemetry(telemetry)) {
                store.UpdateTelemetry(telemetry);
                read_failures = 0;
                if (telemetry.heartbeat_ms != 0 && now >= telemetry.heartbeat_ms &&
                    now - telemetry.heartbeat_ms > 5000) {
                    ipc.Close();
                    connected = false;
                    config_sent = false;
                    start_sent = false;
                    store.SetConnected(false);
                    next_connect_ms = now + 1000;
                }
            } else if (++read_failures > 200) {
                ipc.Close();
                connected = false;
                config_sent = false;
                start_sent = false;
                store.SetConnected(false);
                next_connect_ms = now + 500;
            }

            const gmb::HostState event_state = store.Snapshot();
            std::vector<gmb::SharedEvent> events;
            if (ipc.ReadEvents(event_state.last_event_sequence, events) && !events.empty()) {
                store.AddEvents(events, controller.LiveTail());
            }
        }

        while (_kbhit()) {
            const int ch = _getch();
            if (ch == 0 || ch == 0xE0) {
                const int extended = _getch();
                HandleFunctionKey(extended, controller, store);
                continue;
            }
            if (ch == '\r') {
                if (!input_line.empty()) {
                    if (IsQuitWord(input_line)) {
                        quit = true;
                    } else {
                        controller.ExecuteLine(input_line, message);
                    }
                    input_line.clear();
                }
                continue;
            }
            if (ch == '\b') {
                if (!input_line.empty()) input_line.pop_back();
                continue;
            }
            if (ch == 27) {
                input_line.clear();
                continue;
            }
            if (ch == 12) { // Ctrl+L
                controller.ClearLog(message);
            } else if (ch == 20) { // Ctrl+T
                controller.SetLiveTail(!controller.LiveTail(), message);
            } else if (ch == ' ' || (ch >= 33 && ch <= 126)) {
                input_line.push_back(static_cast<char>(ch));
            } else if (ch >= 128 && input_line.size() < 240) {
                input_line.push_back(static_cast<char>(ch));
            }
        }

        if (now >= next_render_ms) {
            gmb::HostState state = store.Snapshot();
            gmb::LogicView view = logic.Build(state, now);
            const std::vector<std::string> notices = logic.ConsumeNotices();
            if (!notices.empty()) {
                store.SetNotice(notices.back());
                state = store.Snapshot();
            }
            ui.Render(view, state, input_line, config_path_utf8);
            next_render_ms = now + 100;
        }

        Sleep(10);
    }

    if (connected) {
        controller.EmergencyStop(message);
    }
    health.Stop();
    ipc.Close();
    ui.Shutdown();
    return 0;
}

````


## `src/host/core/injector.h`

````cpp
#ifndef GMB_INJECTOR_H
#define GMB_INJECTOR_H

#include <windows.h>

#include <cstdint>
#include <string>

namespace gmb {

// Yalnizca kullanicinin acikca verdigi PID ve DLL yoluyla, belgelenmis
// LoadLibraryW yukleyicisini kullanir. Koruma/anti-cheat atlatma veya gizli
// manuel esleme yapmaz.
bool InjectLibrary(DWORD process_id, const std::wstring& dll_path,
                   std::string& error);

} // namespace gmb

#endif
````


## `src/host/core/injector.cpp`

````cpp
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
````


## `src/host/core/state_store.h`

````cpp
#ifndef GMB_STATE_STORE_H
#define GMB_STATE_STORE_H

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "../../dll/transport/shared_snapshot.h"

namespace gmb {

struct HealthReport {
    bool ipc_connected = false;
    bool process_known = false;
    bool process_alive = false;
    bool healthy = false;
    std::uint64_t heartbeat_age_ms = 0;
    std::uint64_t sample_age_ms = 0;
    std::string message = "Baslatilmadi";
};

struct HostState {
    BridgeTelemetry telemetry{};
    HealthReport health{};
    std::vector<SharedEvent> events;
    std::uint64_t last_event_sequence = 0;
    bool ipc_connected = false;
    std::string config_path;
    std::string notice;
};

class StateStore {
public:
    HostState Snapshot() const;
    void UpdateTelemetry(const BridgeTelemetry& telemetry);
    void SetConnected(bool connected);
    void AddEvents(const std::vector<SharedEvent>& events, bool store_events = true);
    void SetHealth(const HealthReport& health);
    void SetConfigPath(const std::string& path);
    void SetNotice(const std::string& notice);
    void ClearEvents();

private:
    mutable std::mutex mutex_;
    HostState state_{};
};

} // namespace gmb

#endif
````


## `src/host/core/state_store.cpp`

````cpp
#include "state_store.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace gmb {

HostState StateStore::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void StateStore::UpdateTelemetry(const BridgeTelemetry& telemetry) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.telemetry = telemetry;
}

void StateStore::SetConnected(bool connected) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.ipc_connected != connected) {
        state_.ipc_connected = connected;
        if (connected) {
            // Yeni DLL ornegi olay sequence degerlerini sifirdan baslatir.
            state_.last_event_sequence = 0;
            state_.events.clear();
        }
        state_.notice = connected ? "IPC baglantisi kuruldu" : "IPC baglantisi koptu";
    }
}

void StateStore::AddEvents(const std::vector<SharedEvent>& events, bool store_events) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const SharedEvent& event : events) {
        if (event.sequence <= state_.last_event_sequence) continue;
        if (store_events) {
            state_.events.push_back(event);
        }
        state_.last_event_sequence = event.sequence;
    }
    constexpr std::size_t kMaximumEvents = 200;
    if (state_.events.size() > kMaximumEvents) {
        state_.events.erase(state_.events.begin(),
                            state_.events.end() - static_cast<std::ptrdiff_t>(kMaximumEvents));
    }
}

void StateStore::SetHealth(const HealthReport& health) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.health = health;
}

void StateStore::SetConfigPath(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.config_path = path;
}

void StateStore::SetNotice(const std::string& notice) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.notice = notice;
}

void StateStore::ClearEvents() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.events.clear();
}

} // namespace gmb
````


## `src/host/core/logic_engine.h`

````cpp
#ifndef GMB_LOGIC_ENGINE_H
#define GMB_LOGIC_ENGINE_H

#include <cstdint>
#include <string>
#include <vector>

#include "state_store.h"

namespace gmb {

struct LogicView {
    BridgeTelemetry telemetry{};
    HealthReport health{};
    bool ipc_connected = false;
    bool data_fresh = false;
    double hp_ratio = 0.0;
    double sp_ratio = 0.0;
    std::string state_text;
    std::string chain_text;
    std::string error_text;
};

class LogicEngine {
public:
    LogicView Build(const HostState& state, std::uint64_t now_ms);
    std::vector<std::string> ConsumeNotices();

private:
    bool have_previous_ = false;
    BridgeState previous_state_ = BridgeState::Stopped;
    ChainSelection previous_chain_ = ChainSelection::Primary;
    std::vector<std::string> notices_;
};

} // namespace gmb

#endif
````


## `src/host/core/logic_engine.cpp`

````cpp
#include "logic_engine.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace gmb {

LogicView LogicEngine::Build(const HostState& state, std::uint64_t now_ms) {
    LogicView view{};
    view.telemetry = state.telemetry;
    view.health = state.health;
    view.ipc_connected = state.ipc_connected;
    view.state_text = BridgeStateName(state.telemetry.state);
    view.chain_text = ChainSelectionName(state.telemetry.chain);
    view.error_text = BridgeErrorName(state.telemetry.last_error);

    if (state.telemetry.creature.max_hp > 0) {
        view.hp_ratio = static_cast<double>(state.telemetry.creature.hp) /
                        static_cast<double>(state.telemetry.creature.max_hp);
        view.hp_ratio = std::clamp(view.hp_ratio, 0.0, 1.0);
    }
    if (state.telemetry.creature.max_sp > 0) {
        view.sp_ratio = static_cast<double>(state.telemetry.creature.sp) /
                        static_cast<double>(state.telemetry.creature.max_sp);
        view.sp_ratio = std::clamp(view.sp_ratio, 0.0, 1.0);
    }

    const std::uint64_t freshness_limit = std::max<std::uint64_t>(
        1000, static_cast<std::uint64_t>(state.telemetry.settings.poll_interval_ms) * 3);
    view.data_fresh = state.telemetry.creature.valid != 0 &&
                      state.telemetry.creature.timestamp_ms != 0 &&
                      now_ms >= state.telemetry.creature.timestamp_ms &&
                      now_ms - state.telemetry.creature.timestamp_ms <= freshness_limit;

    if (!have_previous_) {
        have_previous_ = true;
    } else {
        if (previous_state_ != state.telemetry.state) {
            notices_.push_back(std::string("Durum: ") + BridgeStateName(previous_state_) +
                               " -> " + BridgeStateName(state.telemetry.state));
        }
        if (previous_chain_ != state.telemetry.chain) {
            notices_.push_back(std::string("Zincir: ") + ChainSelectionName(previous_chain_) +
                               " -> " + ChainSelectionName(state.telemetry.chain));
        }
    }
    previous_state_ = state.telemetry.state;
    previous_chain_ = state.telemetry.chain;
    return view;
}

std::vector<std::string> LogicEngine::ConsumeNotices() {
    std::vector<std::string> result;
    result.swap(notices_);
    return result;
}

} // namespace gmb
````


## `src/host/controls/command_controller.h`

````cpp
#ifndef GMB_COMMAND_CONTROLLER_H
#define GMB_COMMAND_CONTROLLER_H

#include <cstdint>
#include <string>

#include "../../common/config.h"
#include "../../dll/transport/ipc_bridge.h"
#include "../core/state_store.h"

namespace gmb {

class CommandController {
public:
    CommandController(IpcBridge& ipc, StateStore& store);

    bool Start(std::string& message);
    bool Stop(std::string& message);
    bool Resume(std::string& message);
    bool Rescan(std::string& message);
    bool UseFallback(std::string& message);
    bool UsePrimary(std::string& message);
    bool SetPollInterval(std::uint32_t interval_ms, std::string& message);
    bool SetRequiredValidSamples(std::uint32_t count, std::string& message);
    bool SetValidationStrict(bool strict, std::string& message);
    bool LoadConfig(const std::string& path, std::string& message);
    bool SaveConfig(const std::string& path, std::string& message);
    bool ClearLog(std::string& message);
    bool SetLiveTail(bool enabled, std::string& message);
    bool EmergencyStop(std::string& message);
    bool Shutdown(std::string& message);
    bool Ping(std::string& message);

    bool ExecuteLine(const std::string& line, std::string& message);
    std::uint32_t PollInterval() const { return config_.runtime.poll_interval_ms; }
    bool LiveTail() const { return live_tail_; }

private:
    bool Send(CommandType type, std::int32_t argument, const std::string& text,
              std::string& message);

    IpcBridge& ipc_;
    StateStore& store_;
    BridgeConfig config_ = DefaultConfig();
    bool live_tail_ = true;
};

} // namespace gmb

#endif
````


## `src/host/controls/command_controller.cpp`

````cpp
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
````


## `src/host/ui/dashboard_ui.h`

````cpp
#ifndef GMB_DASHBOARD_UI_H
#define GMB_DASHBOARD_UI_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "../core/logic_engine.h"
#include "../core/state_store.h"

namespace gmb {

class DashboardUi {
public:
    bool Initialize();
    void Shutdown();
    void Render(const LogicView& view, const HostState& state,
                const std::string& input_line, const std::string& config_path);
    void ShowFatal(const std::string& message);

private:
    static std::string Bar(double ratio, int width);
    static std::string ShortTime(std::uint64_t timestamp_ms);
    static const char* ColorForState(BridgeState state);

    HANDLE output_ = nullptr;
    bool initialized_ = false;
    bool first_render_ = true;
};

} // namespace gmb

#endif
````


## `src/host/ui/dashboard_ui.cpp`

````cpp
#include "dashboard_ui.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace gmb {
namespace {

constexpr const char* kReset = "\x1b[0m";
constexpr const char* kBold = "\x1b[1m";
constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kYellow = "\x1b[33m";
constexpr const char* kRed = "\x1b[31m";
constexpr const char* kCyan = "\x1b[36m";
constexpr const char* kGray = "\x1b[90m";

std::string LevelName(std::uint32_t level) {
    switch (level) {
    case 0: return "DEBUG";
    case 1: return "INFO";
    case 2: return "WARN";
    case 3: return "ERROR";
    default: return "LOG";
    }
}

const char* LevelColor(std::uint32_t level) {
    switch (level) {
    case 2: return kYellow;
    case 3: return kRed;
    default: return kGray;
    }
}

} // namespace

bool DashboardUi::Initialize() {
    output_ = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output_ == INVALID_HANDLE_VALUE || output_ == nullptr) {
        return false;
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    DWORD mode = 0;
    if (GetConsoleMode(output_, &mode)) {
        SetConsoleMode(output_, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    CONSOLE_CURSOR_INFO cursor{};
    if (GetConsoleCursorInfo(output_, &cursor)) {
        cursor.bVisible = FALSE;
        SetConsoleCursorInfo(output_, &cursor);
    }
    initialized_ = true;
    first_render_ = true;
    return true;
}

void DashboardUi::Shutdown() {
    if (!initialized_) return;
    std::fputs("\x1b[0m\x1b[?25h\x1b[2J\x1b[H", stdout);
    std::fflush(stdout);
    initialized_ = false;
}

std::string DashboardUi::Bar(double ratio, int width) {
    ratio = std::clamp(ratio, 0.0, 1.0);
    const int filled = static_cast<int>(ratio * width + 0.5);
    std::string result = "[";
    for (int i = 0; i < width; ++i) {
        result += i < filled ? '#' : '-';
    }
    result += "]";
    return result;
}

std::string DashboardUi::ShortTime(std::uint64_t timestamp_ms) {
    if (timestamp_ms == 0) return "--";
    const std::uint64_t seconds = timestamp_ms / 1000;
    const std::uint64_t milliseconds = timestamp_ms % 1000;
    char buffer[64] = {};
    std::snprintf(buffer, sizeof(buffer), "%llu.%03llu s",
                  static_cast<unsigned long long>(seconds),
                  static_cast<unsigned long long>(milliseconds));
    return std::string(buffer);
}

const char* DashboardUi::ColorForState(BridgeState state) {
    switch (state) {
    case BridgeState::Running: return kGreen;
    case BridgeState::Fallback: return kYellow;
    case BridgeState::Retry: return kYellow;
    case BridgeState::Error: return kRed;
    case BridgeState::Paused: return kGray;
    default: return kCyan;
    }
}

void DashboardUi::Render(const LogicView& view, const HostState& state,
                         const std::string& input_line, const std::string& config_path) {
    if (!initialized_) return;
    std::ostringstream out;
    if (first_render_) {
        out << "\x1b[2J";
        first_render_ = false;
    }
    out << "\x1b[H";
    out << kBold << kCyan
        << "GameMemoryBridge Suite | x86 (Win32) | C++17" << kReset << "\n";
    out << "===============================================================================\n";
    out << "Durum : " << ColorForState(view.telemetry.state) << view.state_text << kReset
        << "   Zincir: " << view.chain_text
        << "   IPC: " << (view.ipc_connected ? "BAGLI" : "BEKLENIYOR") << "\n";
    out << "Hata  : " << view.error_text
        << "   Retry: " << view.telemetry.retry_count
        << "   Ardisik hata: " << view.telemetry.consecutive_failures << "\n";
    out << "Modul : " << (view.telemetry.module_name[0] == '\0' ? "-" : view.telemetry.module_name)
        << "   Base: 0x" << std::hex << std::setw(8) << std::setfill('0')
        << view.telemetry.module_base << std::dec << std::setfill(' ')
        << "   Final: 0x" << std::hex << std::setw(8) << std::setfill('0')
        << view.telemetry.resolved_address << std::dec << std::setfill(' ') << "\n";
    out << "Sağlık: " << (view.health.healthy ? kGreen : kYellow) << view.health.message << kReset
        << "   Heartbeat: " << view.health.heartbeat_age_ms << " ms" << "\n";
    out << "-------------------------------------------------------------------------------\n";

    const CreatureSnapshot& creature = view.telemetry.creature;
    out << "HP    : " << std::setw(10) << creature.hp << " / " << std::setw(10) << creature.max_hp
        << "  " << Bar(view.hp_ratio, 24) << "\n";
    out << "SP    : " << std::setw(10) << creature.sp << " / " << std::setw(10) << creature.max_sp
        << "  " << Bar(view.sp_ratio, 24) << "\n";
    out << std::fixed << std::setprecision(2);
    out << "Pos   : X=" << creature.x << "  Y=" << creature.y << "  Z=" << creature.z << "\n";
    out << "Name  : " << (creature.name[0] == '\0' ? "-" : creature.name) << "\n";
    out << "Veri  : " << (view.data_fresh ? "TAZE / GECERLI" : "GECERSIZ / BEKLENIYOR")
        << "   Ornek: " << creature.sample_id
        << "   Zaman: " << ShortTime(creature.timestamp_ms) << "\n";
    out << "-------------------------------------------------------------------------------\n";
    out << "F1 Baslat  F2 Durdur  F3 Devam  F4 Yeniden Tara  F5 Fallback  F6 Ana Zincir\n";
    out << "F7 Poll-   F8 Poll+   F9 Validasyon Ornegi  F10 ACIL DURDUR  F11 Yukle F12 Kaydet\n";
    out << "L Log Temizle  T Canli Takip  Q Cikis   |   Komut icin yazip Enter'a basin (help)\n";
    out << "Polling: " << view.telemetry.settings.poll_interval_ms << " ms"
        << "   Gerekli validasyon: " << view.telemetry.settings.required_valid_samples
        << "   Canli takip: " << (view.telemetry.settings.live_log_tail ? "ACIK" : "KAPALI") << "\n";
    out << "Config: " << (config_path.empty() ? "-" : config_path) << "\n";
    out << "Durum mesaji: " << view.telemetry.status_text << "\n";
    if (!state.notice.empty()) {
        out << kYellow << "Son islem: " << state.notice << kReset << "\n";
    }
    out << "-------------------------------------------------------------------------------\n";
    out << "Canli log / olay akisi:\n";

    if (view.telemetry.settings.live_log_tail == 0) {
        out << kGray << "Canli takip kapali (Ctrl+T ile acin)." << kReset << "\n";
    } else {
        const std::size_t max_lines = 8;
        const std::size_t begin = state.events.size() > max_lines ? state.events.size() - max_lines : 0;
        for (std::size_t i = begin; i < state.events.size(); ++i) {
            const SharedEvent& event = state.events[i];
            out << LevelColor(event.level) << "[" << LevelName(event.level) << "] "
                << event.text << kReset << "\n";
        }
        if (state.events.empty()) {
            out << kGray << "Henüz olay yok." << kReset << "\n";
        }
    }
    out << "-------------------------------------------------------------------------------\n";
    out << "> " << input_line << "\x1b[K";

    const std::string text = out.str();
    std::string painted;
    painted.reserve(text.size() + 256);
    for (const char ch : text) {
        if (ch == '\n') {
            painted += "\x1b[K\n";
        } else {
            painted.push_back(ch);
        }
    }
    std::fwrite(painted.data(), 1, painted.size(), stdout);
    std::fflush(stdout);
}

void DashboardUi::ShowFatal(const std::string& message) {
    std::fprintf(stderr, "GameMemoryBridgeHost hatasi: %s\n", message.c_str());
}

} // namespace gmb
````


## `src/host/diagnostics/health_monitor.h`

````cpp
#ifndef GMB_HEALTH_MONITOR_H
#define GMB_HEALTH_MONITOR_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "../core/state_store.h"

namespace gmb {

class HealthMonitor {
public:
    HealthMonitor(StateStore& store, DWORD target_process_id);
    ~HealthMonitor();

    HealthMonitor(const HealthMonitor&) = delete;
    HealthMonitor& operator=(const HealthMonitor&) = delete;

    bool Start();
    void Stop();
    HealthReport CheckNow();

private:
    void Run();

    StateStore& store_;
    DWORD target_process_id_ = 0;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread thread_;
};

} // namespace gmb

#endif
````


## `src/host/diagnostics/health_monitor.cpp`

````cpp
#include "health_monitor.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

namespace gmb {
namespace {

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

bool IsProcessAlive(DWORD process_id, bool& known) {
    known = process_id != 0;
    if (!known) return false;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
    if (process == nullptr) {
        return false;
    }
    const DWORD wait = WaitForSingleObject(process, 0);
    CloseHandle(process);
    return wait == WAIT_TIMEOUT;
}

} // namespace

HealthMonitor::HealthMonitor(StateStore& store, DWORD target_process_id)
    : store_(store), target_process_id_(target_process_id) {}

HealthMonitor::~HealthMonitor() {
    Stop();
}

bool HealthMonitor::Start() {
    if (running_.load()) return true;
    stop_requested_.store(false);
    try {
        thread_ = std::thread(&HealthMonitor::Run, this);
    } catch (...) {
        running_.store(false);
        return false;
    }
    return true;
}

void HealthMonitor::Stop() {
    stop_requested_.store(true);
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    running_.store(false);
}

HealthReport HealthMonitor::CheckNow() {
    const HostState state = store_.Snapshot();
    const std::uint64_t now = NowMs();
    HealthReport report{};
    report.ipc_connected = state.ipc_connected;
    report.process_known = target_process_id_ != 0;
    report.process_alive = IsProcessAlive(target_process_id_, report.process_known);

    if (state.telemetry.heartbeat_ms == 0 || now < state.telemetry.heartbeat_ms) {
        report.heartbeat_age_ms = 0;
    } else {
        report.heartbeat_age_ms = now - state.telemetry.heartbeat_ms;
    }
    if (state.telemetry.creature.timestamp_ms == 0 || now < state.telemetry.creature.timestamp_ms) {
        report.sample_age_ms = 0;
    } else {
        report.sample_age_ms = now - state.telemetry.creature.timestamp_ms;
    }

    const bool heartbeat_ok = state.telemetry.heartbeat_ms != 0 && report.heartbeat_age_ms <= 3000;
    const bool process_ok = !report.process_known || report.process_alive;
    report.healthy = report.ipc_connected && process_ok && heartbeat_ok &&
                     state.telemetry.state != BridgeState::Error;

    if (!report.ipc_connected) {
        report.message = "IPC bekleniyor";
    } else if (!process_ok) {
        report.message = "Hedef surec kapandi veya erisilemiyor";
    } else if (!heartbeat_ok) {
        report.message = "DLL heartbeat zaman asimina ugradi";
    } else if (state.telemetry.state == BridgeState::Error) {
        report.message = "DLL hata durumunda; retry suruyor";
    } else if (state.telemetry.creature.valid == 0) {
        report.message = "Heartbeat saglikli, canli veri gecersiz";
    } else {
        report.message = "Saglikli";
    }
    return report;
}

void HealthMonitor::Run() {
    running_.store(true);
    while (!stop_requested_.load()) {
        const HealthReport report = CheckNow();
        store_.SetHealth(report);
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, std::chrono::milliseconds(500), [this]() {
            return stop_requested_.load();
        });
    }
    running_.store(false);
}

} // namespace gmb
````


## `tests/simulation_tests.cpp`

````cpp
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "../src/common/config.h"
#include "../src/common/json.h"
#include "../src/dll/mapping/ascii_value_parser.h"
#include "../src/dll/validation/live_validator.h"
#include "../src/dll/validation/retry_policy.h"

#ifdef _WIN32
#include <windows.h>

#include <atomic>
#include <thread>

#include "../src/dll/logging/file_logger.h"
#include "../src/dll/mapping/adapter_layer.h"
#include "../src/dll/mapping/data_mapper.h"
#include "../src/dll/memory/memory_reader.h"
#include "../src/dll/memory/pattern_scanner.h"
#include "../src/dll/memory/pointer_chain.h"
#include "../src/dll/transport/ipc_bridge.h"
#endif

namespace {

#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            std::cerr << "CHECK basarisiz: " << __FILE__ << ":" << __LINE__ << ": "       \
                      << #condition << "\n";                                               \
            return false;                                                                   \
        }                                                                                   \
    } while (false)

bool TestJson() {
    gmb::json::JsonValue root;
    std::string error;
    CHECK(gmb::json::Parse("{\"name\":\"\\u0041\\u00DF\",\"items\":[1,true,null]}", root, error));
    const gmb::json::JsonValue* name = root.Find("name");
    CHECK(name != nullptr);
    CHECK(name->AsString() == "A\xC3\x9F");
    const gmb::json::JsonValue* items = root.Find("items");
    CHECK(items != nullptr && items->IsArray() && items->AsArray().size() == 3);
    CHECK(items->AsArray()[1].AsBool(false));
    CHECK(items->AsArray()[2].IsNull());

    const std::string serialized = gmb::json::Serialize(root, false);
    gmb::json::JsonValue roundtrip;
    CHECK(gmb::json::Parse(serialized, roundtrip, error));
    CHECK(roundtrip.Find("name")->AsString() == name->AsString());

    CHECK(!gmb::json::Parse("{\"broken\":}", root, error));
    return true;
}

bool TestAsciiValueParser() {
    gmb::AsciiValue parsed{};

    CHECK(gmb::ParseAsciiValue("3337/3337", 9, parsed));
    CHECK(parsed.value == 3337);
    CHECK(parsed.maximum == 3337);
    CHECK(parsed.has_maximum);

    CHECK(gmb::ParseAsciiValue("3337 / 3337", 11, parsed));
    CHECK(parsed.value == 3337);
    CHECK(parsed.maximum == 3337);
    CHECK(parsed.has_maximum);

    CHECK(gmb::ParseAsciiValue("878/878", 7, parsed));
    CHECK(parsed.value == 878);
    CHECK(parsed.maximum == 878);

    CHECK(gmb::ParseAsciiValue(" 640 640 ", 9, parsed));
    CHECK(parsed.value == 640);
    CHECK(parsed.maximum == 640);
    CHECK(parsed.has_maximum);

    CHECK(gmb::ParseAsciiValue("42", 2, parsed));
    CHECK(parsed.value == 42);
    CHECK(parsed.maximum == 42);
    CHECK(!parsed.has_maximum);

    CHECK(!gmb::ParseAsciiValue("", 0, parsed));
    CHECK(!gmb::ParseAsciiValue("   ", 3, parsed));
    CHECK(!gmb::ParseAsciiValue("abc", 3, parsed));
    CHECK(!gmb::ParseAsciiValue("3337/", 5, parsed));
    CHECK(!gmb::ParseAsciiValue("/3337", 5, parsed));
    CHECK(!gmb::ParseAsciiValue("3337//3337", 10, parsed));
    CHECK(!gmb::ParseAsciiValue("3337/33x7", 9, parsed));
    CHECK(!gmb::ParseAsciiValue("3337,3337", 9, parsed));
    CHECK(!gmb::ParseAsciiValue("3337 3337 1", 11, parsed));
    CHECK(!gmb::ParseAsciiValue("2147483648", 10, parsed));
    return true;
}

bool TestConfig(const std::string& config_path) {
    gmb::BridgeConfig config{};
    std::string error;
    CHECK(gmb::LoadConfigFromFile(config_path, config, error));
    CHECK(config.module.name == "metin2client.bin");
    CHECK(config.creature.name_capacity == 32);
    CHECK(config.validation.max_name_length == 32);
    CHECK(config.runtime.poll_interval_ms >= 10);
    CHECK(config.primary.enabled == 1);
    CHECK(config.primary.base_rva == 0x7772D4);
    CHECK(config.primary.offsets.size() == 1);
    CHECK(config.primary.offsets[0] == 0x730);
    CHECK(config.fallback.enabled == 1);
    CHECK(config.fallback.base_rva == 0x2DD34C);
    CHECK(config.creature.hp_type == gmb::ValueType::Ascii);
    CHECK(config.creature.sp_type == gmb::ValueType::Ascii);
    CHECK(config.creature.has_name == 0);
    CHECK(config.validation.min_max_hp == 0);
    CHECK(config.validation.max_hp_limit == 2000000000);
    CHECK(config.validation.allow_hp_above_max == 1);

    gmb::CreatureSnapshot ascii_snapshot{};
    ascii_snapshot.hp = 3337;
    ascii_snapshot.max_hp = 3337;
    ascii_snapshot.sp = 878;
    ascii_snapshot.max_sp = 878;
    ascii_snapshot.x = 1.0F;
    ascii_snapshot.y = 2.0F;
    ascii_snapshot.valid = 1;
    gmb::LiveValidator validator;
    CHECK(validator.Validate(ascii_snapshot, config.validation).valid);

    config.runtime.poll_interval_ms = 250;
    config.primary.enabled = 1;
    config.primary.offsets = {0x10, 0x20, 0x00000000u};
    const std::filesystem::path temporary =
        std::filesystem::temp_directory_path() / "gmb_config_roundtrip.json";
    CHECK(gmb::SaveConfigToFile(temporary.string(), config, error));

    gmb::BridgeConfig loaded{};
    CHECK(gmb::LoadConfigFromFile(temporary.string(), loaded, error));
    CHECK(loaded.runtime.poll_interval_ms == 250);
    CHECK(loaded.primary.offsets.size() == 3);
    CHECK(loaded.primary.offsets[1] == 0x20);
    CHECK(loaded.creature.hp_type == gmb::ValueType::Ascii);
    CHECK(loaded.creature.sp_type == gmb::ValueType::Ascii);

    const std::filesystem::path validation_path =
        std::filesystem::path(config_path).parent_path() / "validation_rules.json";
    gmb::ValidationRules standalone_rules{};
    CHECK(gmb::LoadValidationRulesFromFile(validation_path.string(), standalone_rules, error));
    CHECK(standalone_rules.max_name_length == 32);
    CHECK(standalone_rules.min_max_hp == 0);
    CHECK(standalone_rules.max_hp_limit == 2000000000);

    const std::filesystem::path case_path =
        std::filesystem::temp_directory_path() / "gmb_ascii_type_case.json";
    {
        std::ofstream case_stream(case_path, std::ios::binary | std::ios::trunc);
        case_stream << "{\"creature\":{\"hp_type\":\"ASCII\","
                       "\"sp_type\":\"AsCiI\",\"position_type\":\"FLOAT32\"}}";
    }
    gmb::BridgeConfig case_config{};
    CHECK(gmb::LoadConfigFromFile(case_path.string(), case_config, error));
    CHECK(case_config.creature.hp_type == gmb::ValueType::Ascii);
    CHECK(case_config.creature.sp_type == gmb::ValueType::Ascii);
    CHECK(case_config.creature.position_type == gmb::ValueType::Float32);

    std::error_code ec;
    std::filesystem::remove(temporary, ec);
    std::filesystem::remove(case_path, ec);
    return true;
}

bool TestValidation() {
    gmb::CreatureSnapshot snapshot{};
    snapshot.hp = 50;
    snapshot.max_hp = 100;
    snapshot.sp = 20;
    snapshot.max_sp = 40;
    snapshot.x = 100.0F;
    snapshot.y = 200.0F;
    snapshot.z = 0.0F;
    const char name[] = "TestHero";
    for (std::size_t i = 0; i < sizeof(name); ++i) snapshot.name[i] = name[i];

    gmb::ValidationRules rules{};
    gmb::LiveValidator validator;
    gmb::ValidationResult result = validator.Validate(snapshot, rules);
    CHECK(result.valid);
    CHECK(result.failure_mask == gmb::ValidationFailureNone);

    snapshot.hp = 101;
    result = validator.Validate(snapshot, rules);
    CHECK(!result.valid);
    CHECK((result.failure_mask & gmb::ValidationFailureHp) != 0);

    snapshot.hp = 50;
    snapshot.x = std::numeric_limits<float>::quiet_NaN();
    result = validator.Validate(snapshot, rules);
    CHECK(!result.valid);
    CHECK((result.failure_mask & gmb::ValidationFailurePosition) != 0);

    gmb::ValidationTracker tracker;
    tracker.Reset();
    snapshot.x = 1.0F;
    CHECK(tracker.Update(snapshot, rules).valid);
    CHECK(tracker.ValidStreak() == 1);
    snapshot.name[0] = '\0';
    CHECK(!tracker.Update(snapshot, rules).valid);
    CHECK(tracker.InvalidStreak() == 1);
    return true;
}

bool TestRetryPolicy() {
    gmb::RuntimeSettings settings{};
    settings.poll_interval_ms = 100;
    settings.retry_base_delay_ms = 50;
    settings.retry_max_delay_ms = 400;
    settings.failures_before_fallback = 2;
    settings.max_retries_before_error = 10;

    gmb::RetryPolicy policy;
    policy.Configure(settings);
    policy.Reset();
    CHECK(policy.CanAttempt(0));

    gmb::RetryDecision first = policy.OnFailure(0, true);
    CHECK(!first.switched_chain);
    CHECK(first.chain == gmb::ChainSelection::Primary);
    CHECK(first.delay_ms >= 50);

    gmb::RetryDecision second = policy.OnFailure(first.delay_ms, true);
    CHECK(second.switched_chain);
    CHECK(second.chain == gmb::ChainSelection::Fallback);

    const gmb::RetryDecision success = policy.OnSuccess(1000);
    CHECK(success.state == gmb::BridgeState::Fallback);
    CHECK(!policy.CanAttempt(1050));
    CHECK(policy.CanAttempt(1100));
    return true;
}

#ifdef _WIN32

struct SimulatedCreature {
    std::int32_t hp;
    std::int32_t max_hp;
    std::int32_t sp;
    std::int32_t max_sp;
    float x;
    float y;
    float z;
    std::uint32_t padding;
    char name[32];
};

static_assert(sizeof(void*) == 4, "Testler x86 olarak calismalidir");
static_assert(sizeof(std::uintptr_t) == 4, "uintptr_t x86 boyutunda olmalidir");
static_assert(sizeof(DWORD) == 4, "DWORD dort bayt olmalidir");
static_assert(offsetof(SimulatedCreature, hp) == 0x00, "HP ofseti");
static_assert(offsetof(SimulatedCreature, max_hp) == 0x04, "MaxHP ofseti");
static_assert(offsetof(SimulatedCreature, sp) == 0x08, "SP ofseti");
static_assert(offsetof(SimulatedCreature, max_sp) == 0x0C, "MaxSP ofseti");
static_assert(offsetof(SimulatedCreature, x) == 0x10, "X ofseti");
static_assert(offsetof(SimulatedCreature, y) == 0x14, "Y ofseti");
static_assert(offsetof(SimulatedCreature, z) == 0x18, "Z ofseti");
static_assert(offsetof(SimulatedCreature, name) == 0x20, "Isim ofseti");

bool TestWindowsIntegration(const std::string& config_path) {
    gmb::MemoryReader reader;
    std::string error;
    CHECK(reader.Open(GetCurrentProcessId()));

    SimulatedCreature simulated{};
    simulated.hp = 75;
    simulated.max_hp = 100;
    simulated.sp = 30;
    simulated.max_sp = 60;
    simulated.x = 123.5F;
    simulated.y = 456.25F;
    simulated.z = 7.0F;
    const char name[] = "SimHero";
    for (std::size_t i = 0; i < sizeof(name); ++i) simulated.name[i] = name[i];

    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(&simulated);
    CHECK(reader.IsReadable(address, sizeof(simulated)));
    CHECK(!reader.IsReadable(1, sizeof(std::uint32_t)));

    gmb::BridgeConfig config{};
    CHECK(gmb::LoadConfigFromFile(config_path, config, error));
    gmb::DataMapper mapper;

    // Int32 alan esleme yolu icin varsayilan sayisal yerlesimi kullan.
    gmb::CreatureOffsets numeric_offsets{};
    gmb::RawCreature raw{};
    CHECK(mapper.ReadCreature(reader, numeric_offsets, address, raw, error));
    CHECK(raw.hp == 75 && raw.max_hp == 100);
    CHECK(raw.sp == 30 && raw.max_sp == 60);

    struct SimulatedAsciiValues {
        char hp[32];
        char sp[32];
    } ascii_values{};
    std::snprintf(ascii_values.hp, sizeof(ascii_values.hp), "3337 / 3337");
    std::snprintf(ascii_values.sp, sizeof(ascii_values.sp), "878/878");

    gmb::CreatureOffsets ascii_offsets{};
    ascii_offsets.hp = 0;
    ascii_offsets.sp = 32;
    ascii_offsets.hp_type = gmb::ValueType::Ascii;
    ascii_offsets.sp_type = gmb::ValueType::Ascii;
    ascii_offsets.has_sp = 1;
    ascii_offsets.has_position = 0;
    ascii_offsets.has_name = 0;

    gmb::RawCreature ascii_raw{};
    CHECK(mapper.ReadCreature(reader, ascii_offsets,
                              reinterpret_cast<std::uintptr_t>(&ascii_values),
                              ascii_raw, error));
    CHECK(ascii_raw.hp == 3337 && ascii_raw.max_hp == 3337);
    CHECK(ascii_raw.sp == 878 && ascii_raw.max_sp == 878);

    std::snprintf(ascii_values.hp, sizeof(ascii_values.hp), "456");
    CHECK(mapper.ReadCreature(reader, ascii_offsets,
                              reinterpret_cast<std::uintptr_t>(&ascii_values),
                              ascii_raw, error));
    CHECK(ascii_raw.hp == 456 && ascii_raw.max_hp == 456);

    std::snprintf(ascii_values.hp, sizeof(ascii_values.hp), "12/xx");
    CHECK(!mapper.ReadCreature(reader, ascii_offsets,
                               reinterpret_cast<std::uintptr_t>(&ascii_values),
                               ascii_raw, error));

    char no_terminator[32];
    for (std::size_t i = 0; i < sizeof(no_terminator); ++i) no_terminator[i] = '1';
    gmb::CreatureOffsets no_terminator_offsets{};
    no_terminator_offsets.hp_type = gmb::ValueType::Ascii;
    no_terminator_offsets.has_sp = 0;
    no_terminator_offsets.has_position = 0;
    no_terminator_offsets.has_name = 0;
    CHECK(!mapper.ReadCreature(reader, no_terminator_offsets,
                               reinterpret_cast<std::uintptr_t>(no_terminator),
                               ascii_raw, error));

    gmb::AdapterLayer adapter;
    const gmb::CreatureSnapshot snapshot = adapter.Adapt(raw, 1, 1234);
    CHECK(std::string(snapshot.name) == "SimHero");
    gmb::LiveValidator validator;
    CHECK(validator.Validate(snapshot, config.validation).valid);

    std::uint32_t final_value = 0x12345678;
    std::uintptr_t pointer_storage = reinterpret_cast<std::uintptr_t>(&final_value);
    gmb::PointerChainConfig chain{};
    chain.enabled = 1;
    chain.base_rva = 0;
    chain.offsets = {0x00000000u};
    gmb::PointerChainResolver resolver;
    gmb::PointerChainResult chain_result{};
    CHECK(resolver.Resolve(chain, reinterpret_cast<std::uintptr_t>(&pointer_storage),
                           reader, chain_result, error));
    CHECK(chain_result.final_address == reinterpret_cast<std::uintptr_t>(&final_value));
    std::uint32_t read_back = 0;
    CHECK(reader.Read(chain_result.final_address, read_back));
    CHECK(read_back == 0x12345678);

    pointer_storage = 0;
    CHECK(!resolver.Resolve(chain, reinterpret_cast<std::uintptr_t>(&pointer_storage),
                            reader, chain_result, error));

    gmb::CompiledPattern pattern{};
    CHECK(gmb::PatternScanner::Compile("55 8B EC ? ? 90", pattern, error));
    CHECK(pattern.bytes.size() == 6);
    CHECK(pattern.wildcards[3] && pattern.wildcards[4]);
    CHECK(!gmb::PatternScanner::Compile("55 ZZ", pattern, error));

    const std::filesystem::path log_path =
        std::filesystem::temp_directory_path() / "gmb_file_logger_test.log";
    gmb::FileLogger logger;
    CHECK(logger.Open(log_path.string(), error));
    logger.Info("Simulasyon log satiri");
    CHECK(logger.IsOpen());
    CHECK(logger.Clear(error));
    logger.Close();
    std::error_code ec;
    std::filesystem::remove(log_path, ec);

    gmb::IpcBridge server;
    gmb::IpcBridge client;
    CHECK(server.CreateServer(error));
    CHECK(client.ConnectClient(error));

    gmb::BridgeTelemetry telemetry{};
    telemetry.state = gmb::BridgeState::Running;
    telemetry.creature.hp = 75;
    telemetry.creature.max_hp = 100;
    telemetry.creature.valid = 1;
    CHECK(server.PublishTelemetry(telemetry));
    gmb::BridgeTelemetry received{};
    CHECK(client.ReadTelemetry(received));
    CHECK(received.state == gmb::BridgeState::Running);
    CHECK(received.creature.hp == 75);

    std::atomic<bool> command_done{false};
    std::thread responder([&]() {
        for (int attempt = 0; attempt < 2000 && !command_done.load(); ++attempt) {
            gmb::SharedCommand command{};
            std::uint32_t sequence = 0;
            if (server.PollCommand(command, sequence)) {
                const bool ok = command.type == gmb::CommandType::Ping;
                server.AcknowledgeCommand(sequence, ok ? 0u : 1u, ok ? "pong" : "yanlis komut");
                command_done.store(true);
                return;
            }
            Sleep(1);
        }
    });

    gmb::SharedCommand command{};
    command.type = gmb::CommandType::Ping;
    std::string response;
    const bool sent = client.SendCommand(command, 2000, response);
    command_done.store(true);
    if (responder.joinable()) responder.join();
    CHECK(sent);
    CHECK(response == "pong");

    CHECK(server.AppendEvent(123, 1, "IPC olay testi"));
    std::vector<gmb::SharedEvent> events;
    CHECK(client.ReadEvents(0, events));
    CHECK(!events.empty());
    CHECK(std::string(events.back().text) == "IPC olay testi");
    client.Close();
    server.Close();
    reader.Close();
    return true;
}

#endif

} // namespace

int main(int argc, char** argv) {
    const std::string config_path = argc > 1 ? argv[1] : "config/offsets_default.json";
    int failures = 0;
    auto run = [&](const char* name, bool (*test)()) {
        if (test()) {
            std::cout << "[OK] " << name << "\n";
        } else {
            std::cout << "[HATA] " << name << "\n";
            ++failures;
        }
    };

    run("JSON", &TestJson);
    run("ASCII deger parser", &TestAsciiValueParser);
    run("Validasyon", &TestValidation);
    run("RetryPolicy", &TestRetryPolicy);

    if (TestConfig(config_path)) {
        std::cout << "[OK] Config\n";
    } else {
        std::cout << "[HATA] Config\n";
        ++failures;
    }

#ifdef _WIN32
    if (TestWindowsIntegration(config_path)) {
        std::cout << "[OK] Windows x86 entegrasyon\n";
    } else {
        std::cout << "[HATA] Windows x86 entegrasyon\n";
        ++failures;
    }
#else
    std::cout << "[BILGI] Windows entegrasyon testleri yalnizca Win32/x86 hedefinde calisir.\n";
#endif

    if (failures != 0) {
        std::cerr << failures << " test grubu basarisiz.\n";
        return EXIT_FAILURE;
    }
    std::cout << "Tum GameMemoryBridge simulasyon testleri gecti.\n";
    return EXIT_SUCCESS;
}

````


## `docs/runbook.md`

````markdown
# GameMemoryBridge Suite — x86 Çalıştırma ve Sorun Giderme Kılavuzu

## 1. Amaç ve sınırlar

GameMemoryBridge Suite; açıkça belirtilen bir **Win32/x86** hedef süreçte, kullanıcı tarafından sağlanan modül/RVA/pattern ve pointer zinciri tanımlarıyla `HP`, `SP`, `Pos (X,Y,Z)` ve `Name` verilerini salt okunur izler. Veriyi canlı validasyondan geçirir, sonucu paylaşımlı bellek IPC üzerinden host paneline taşır.

Paket şunları **yapmaz**:

- Anti-cheat, korumalı süreç, handle kısıtı veya imza denetimi atlatmaz.
- Gizli/manuel PE eşleme, shellcode, kernel sürücüsü veya kalıcılık kullanmaz.
- Oyuna veri yazmaz, input/makro göndermez, otomasyon veya hile işlevi sağlamaz.
- Herkese açık bir sunucuya ait hazır adres/ofset içermez. Varsayılan zincirler bu nedenle kapalıdır.

Yalnızca sahip olduğunuz veya açıkça test/analiz yetkiniz olan süreçlerde kullanın.

## 2. Mimari akış

```text
Hedef x86 process
   │  Host --pid ... (LoadLibraryW ile açık DLL yükleme)
   ▼
GameMemoryBridge.dll
   │  DllMain: yalnızca monitor thread oluştur / dur bayrağı
   ▼
Monitor thread
   ├─ ModuleResolver       → metin2client.bin / .bin base
   ├─ PatternScanner       → opsiyonel pattern + offset (+ dereference)
   ├─ PointerChainResolver → Base → Offset1 → Offset2 → Final
   ├─ MemoryReader         → VirtualQueryEx + ReadProcessMemory
   ├─ DataMapper           → HP/SP/Pos/Name alan okuma
   ├─ AdapterLayer         → sabit boyutlu CreatureSnapshot
   ├─ LiveValidator        → aralık, sonluluk, isim, ardışık örnek kontrolü
   ├─ RetryPolicy          → exponential backoff + fallback geçişi
   └─ IpcBridge            → Local\GameMemoryBridgeSuite.Shared.v1
                                  │
                                  ▼
                    GameMemoryBridgeHost.exe
                    ├─ StateStore / LogicEngine
                    ├─ HealthMonitor
                    ├─ CommandController
                    └─ DashboardUi (canlı gösterge + log + tuş/komut)
```

### x86 sözleşmesi

- CMake, `CMAKE_SIZEOF_VOID_P != 4` ise yapılandırmayı durdurur.
- `MemoryReader` ve testlerde `sizeof(void*) == 4`, `sizeof(uintptr_t) == 4`, `sizeof(DWORD) == 4` doğrulanır.
- Pointer dereference yalnızca `std::uint32_t` okur.
- Adres toplama ile dereference ayrıdır. `base + RVA/offset` taşması ayrıca kontrol edilir.
- Her pointer adresi sıfır, okunabilir `MEM_COMMIT` sayfası ve `ReadProcessMemory` bayt sayısı açısından doğrulanır.
- `PAGE_NOACCESS`, `PAGE_GUARD` ve yürütülebilir-only gibi okunamayan sayfalar reddedilir.

## 3. Gereksinimler

- Windows 10/11 veya Windows Server 2019+
- Visual Studio 2022, **Desktop development with C++**
- MSVC v143 **x86/x64 derleyici ve Win32 hedefi**
- CMake 3.20+
- Windows 10/11 SDK

> Visual Studio yükleyicisinde “MSVC v143 - VS 2022 C++ x64/x86 build tools” bileşeninin kurulu olması gerekir. Yalnızca x64 toolchain yeterli değildir.

## 4. Derleme

Depo kökünde:

```bat
scripts\build_x86.bat
```

Betik sırasıyla:

1. `build\x86` altında **Visual Studio 17 2022 / Win32** yapılandırması üretir.
2. `Release` yapılandırmasını derler.
3. `simulation_tests` testlerini CTest ile çalıştırır.
4. `config` klasörünü çalışma dizinine kopyalar.

Başarılı çıktı:

```text
build\x86\bin\GameMemoryBridge.dll
build\x86\bin\GameMemoryBridgeHost.exe
build\x86\bin\simulation_tests.exe
build\x86\bin\config\offsets_default.json
build\x86\bin\config\validation_rules.json
```

Elle yapılandırma:

```bat
cmake -S . -B build\x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build\x86 --config Release --parallel
ctest --test-dir build\x86 -C Release --output-on-failure
```

`-A Win32` unutulursa CMake, pointer boyutunu 8 görüp yapılandırmayı reddeder.

## 5. İlk yapılandırma

Varsayılan `primary_chain.enabled` ve `fallback_chain.enabled` değerleri `false` olur. Bu bir eksik değil, yanlış adrese okuma yapılmasını önleyen güvenlik varsayılanıdır. İzleme başlatmadan önce gerçek test sürecinize ait değerleri girin.

### 5.1 Modül ve `.bin` base

```json
"module": {
  "name": "metin2client.bin",
  "base_rva": "0x00000000",
  "pattern": "",
  "pattern_offset": "0x00000000",
  "dereference_pattern": false
}
```

- `name`: Toolhelp modül listesindeki dosya adı. Boş bırakılırsa ana modül seçilir; normalde boş bırakmayın.
- `pattern` boşsa: `bin_base = module_base + base_rva`.
- `pattern` doluysa: `bin_base = pattern_match + pattern_offset`.
- `dereference_pattern=true` ise bulunan adresteki x86 pointer okunur ve base olarak kullanılır.
- Pattern tokenları `48 8B ? ? 90` veya `48 8B ?? ?? 90` biçimindedir. `?` ve `??` wildcard'dır.

### 5.2 Pointer zincirleri

```json
"primary_chain": {
  "name": "primary",
  "enabled": true,
  "base_rva": "0x00123450",
  "offsets": ["0x10", "0x28", "0x0"]
}
```

Çözümleme:

```text
cursor = bin_base + base_rva
for each offset:
    pointer = *(uint32_t*)cursor       // ayrı dereference adımı
    pointer != 0 ve hedef sayfa kontrolü
    cursor = pointer + offset          // taşma ve sayfa kontrolü
final = cursor
```

`offsets` boşsa `final = bin_base + base_rva` olur. En fazla 16 offset kabul edilir. Fallback aynı yapıdadır; `name` alanı `fallback` olur ve `enabled` bağımsızdır.

### 5.3 Creature alanları

```json
"creature": {
  "hp": "0x00",
  "max_hp": "0x04",
  "sp": "0x08",
  "max_sp": "0x0C",
  "position_x": "0x10",
  "position_y": "0x14",
  "position_z": "0x18",
  "name": "0x20",
  "name_capacity": 32,
  "hp_type": "int32",
  "sp_type": "int32",
  "position_type": "float32",
  "has_sp": true,
  "has_position": true,
  "has_name": true
}
```

- `*_type`: `int32`, `uint32`, `float32`. `hp_type` ve `sp_type` ayrıca `ascii` kabul eder; yazım büyük/küçük harf duyarsızdır (`ASCII`, `Ascii` vb.).
- `ascii` kipinde `hp` veya `sp` ofseti NUL ile sonlanan bir metni gösterir. Okuma en fazla **32 bayt** ile sınırlıdır; her bayt okunabilirlik kontrolünden geçer, yalnızca yazdırılabilir ASCII (`0x20`–`0x7E`) kabul edilir. Metin 32 bayt içinde NUL ile bitmiyorsa, boşsa veya bozuk karakter içeriyorsa örnek başarısız olur.
- Desteklenen ASCII biçimleri: `3337`, `3337/3337`, `3337 / 3337`, `878/878` ve boşlukla ayrılmış `3337 3337`. İlk sayı mevcut değer, `/` (veya boşluk) sonrasındaki ikinci sayı maksimum değerdir. Tek sayıda maksimum, validation'ı gereksiz yere düşürmemek için mevcut değere eşitlenir.
- ASCII kipinde `max_hp` / `max_sp` ofsetleri okunmaz; maksimum değer aynı metinden alınır. `hp_type=ascii`, `sp_type=int32` gibi bağımsız seçimler yapılabilir.
- `has_sp`, `has_position`, `has_name` olmayan alanları okumayı kapatır.
- `name_capacity` 1–63 aralığındadır. Okuma sabit kapasiteyle yapılır ve hedef snapshot her zaman `\0` ile sonlandırılır.
- Offsetler **final adrese görecelidir**, process mutlak adresi değildir.

### 5.4 Validasyon

`config/validation_rules.json` bağımsız validasyon şablonudur. DLL'nin kullandığı etkin kurallar `offsets_default.json` içindeki `validation` nesnesidir. Özel bir config kullanıyorsanız bu nesneyi birlikte güncelleyin.

Önemli alanlar:

| Alan | Anlam |
|---|---|
| `min_max_hp`, `max_hp_limit` | `max_hp` kabul aralığı |
| `allow_dead` | `hp == 0` kabul edilsin mi |
| `allow_hp_above_max` | `hp > max_hp` kabul edilsin mi |
| `require_sp` | SP kontrolleri zorunlu mu |
| `max_abs_coordinate` | X/Y ve gerekiyorsa Z için mutlak sınır |
| `require_name` | İsim zorunlu mu |
| `min_name_length`, `max_name_length` | İsim uzunluğu |
| `require_z` | Z sonluluğu ve sınırı zorunlu mu |

Ayrıca runtime'daki `required_valid_samples`, geçerli bir örneğin kaç ardışık validasyondan sonra yayınlanacağını belirler.

ASCII HP/SP için önerilen validation sınırları `min_max_hp=0`, `max_hp_limit=2000000000`, `min_max_sp=0`, `max_sp_limit=2000000000` şeklindedir. Oyun içi gösterge `hp > max_hp` gibi geçici/uyumsuz değerler üretebiliyorsa `allow_hp_above_max=true` kullanılabilir. SP'nin validation'a dâhil edilmesi gerekiyorsa `require_sp=true` yapılmalıdır; okuma hatası `has_sp=true` iken zaten örneği geçersiz kılar.

### 5.5 Retry/fallback

| Alan | Varsayılan | Anlam |
|---|---:|---|
| `poll_interval_ms` | 100 | Geçerli örnekleme aralığı |
| `retry_base_delay_ms` | 100 | İlk retry beklemesi |
| `retry_max_delay_ms` | 5000 | Exponential backoff tavanı |
| `failures_before_fallback` | 3 | Ana zincirden fallback'e geçiş eşiği |
| `max_retries_before_error` | 12 | Durumun `HATA` olarak gösterileceği eşik |
| `required_valid_samples` | 1 | Ardışık geçerli validasyon sayısı |
| `autostart` | true | DLL config yüklenince izlemeyi başlat |

Fallback'e geçildikten sonra başarılı okuma `FALLBACK` durumunda kalır. Kullanıcı `F6` veya `primary` komutuyla ana zincire dönebilir. `HATA` durumunda kontrollü retry devam eder; thread kilitlenmez.

## 6. Çalıştırma

### 6.1 Host ile DLL yükleme

```bat
cd build\x86\bin
GameMemoryBridgeHost.exe --pid 1234 --autostart
```

Host:

1. Hedefin x86 olduğunu `IsWow64Process` ile kontrol eder.
2. `GameMemoryBridge.dll` yolunu hedefe `WriteProcessMemory` ile yazar.
3. Hedefteki `kernel32!LoadLibraryW` adresini çözüp uzak thread ile DLL'i yükler.
4. DLL monitor IPC sunucusunu açınca host bağlanır.
5. `--config` verildiyse config'i DLL'e yükletir; `--autostart` ile başlatır.

DLL zaten yüklüyse:

```bat
GameMemoryBridgeHost.exe --pid 1234 --no-inject
```

Yalnızca mevcut IPC'ye bağlanmak için `--pid` tamamen atlanabilir; sağlık panelinde süreç “bilinmiyor” olur.

### 6.2 Konsol paneli

Panelde:

- `HP`, `SP`, `Pos`, `Name`
- `GEÇERLİ / GEÇERSİZ / RETRY / FALLBACK / HATA` durumu
- aktif zincir, retry sayacı, modül base/final adres
- heartbeat ve süreç sağlığı
- polling, validasyon ve canlı takip ayarları
- canlı olay akışı
- komut giriş satırı

gösterilir.

### 6.3 Tuşlar

| Tuş | İşlev |
|---|---|
| `F1` | Başlat |
| `F2` | Durdur / duraklat |
| `F3` | Devam et |
| `F4` | Anında yeniden tara / yenile |
| `F5` | Fallback zincire geç |
| `F6` | Ana zincire geç |
| `F7` | Polling aralığını 50 ms azalt |
| `F8` | Polling aralığını 50 ms artır |
| `F9` | Gerekli ardışık validasyonu `1 → 3 → 5` çevir |
| `F10` | **Acil güvenli durdurma** |
| `F11` | Mevcut config'i yükle |
| `F12` | DLL'nin etkin config'ini kaydet |
| `Ctrl+L` | Log dosyasını ve panel olaylarını temizle |
| `Ctrl+T` | Canlı log takibini aç/kapat |
| `Esc` | Komut satırını temizle |

### 6.4 Metin komutları

Komut satırına yazıp `Enter` ile çalıştırılır:

```text
start | stop | resume | rescan
fallback | primary
poll 100
validation samples 3
validation strict
validation relaxed
load config\offsets_default.json
save config\offsets_saved.json
clearlog
tail on | tail off
emergency
ping
help
quit
```

`stop` monitor thread'i değil, örneklemeyi durdurur. `emergency` örneklemeyi kilitler ve snapshot'ı geçersizler; devam için `F1`/`start` gerekir. `shutdown` DLL monitor döngüsünü kapatır; DLL bellekte yüklü kalır.

## 7. Loglama ve yaşam döngüsü

- DLL logu varsayılan olarak DLL'nin bulunduğu klasördeki `GameMemoryBridge.log` dosyasına yazılır.
- Zaman damgası `GetLocalTime` ile üretilir; `__TIME__` kullanılmaz.
- Dosya `fopen_s`, biçimleme `snprintf`, dayanıklılık `fflush` ile yapılır.
- Monitor thread `std::atomic<bool>` ve condition variable kullanır.
- `DllMain` içinde dosya açma, config parse, pattern tarama, `WaitForSingleObject` veya join yapılmaz. Dur bayrağı kısa bekleme dilimlerinde, uzun bir tarama sürüyorsa tarama bittiğinde işlenir.
- Kontrollü kapanış için host `shutdown` komutu gönderilebilir. Host çıkışında `F10` eşdeğeri güvenlik durdurması uygulanır; DLL otomatik unload edilmez.

## 8. IPC ve sağlık

Paylaşımlı blok `SharedBlock` sabit boyutlu ve pointersızdır. Alanlar:

- seqlock korumalı `BridgeTelemetry`
- tek outstanding komut slotu ve ACK sequence
- 32 slotlu olay halkası
- `magic`, `version`, `struct_size` uyumluluk denetimi

Host `HealthMonitor` her 500 ms'de:

- IPC bağlantısını,
- hedef PID biliniyorsa sürecin yaşadığını,
- son DLL heartbeat yaşını,
- son geçerli örnek yaşını,
- DLL `HATA` durumunu

kontrol eder. Heartbeat 3 saniyeyi aşarsa panel uyarı verir.

## 9. Testler

`tests/simulation_tests.cpp` şunları doğrular:

- JSON parse/serialize ve Unicode escape
- Config yükleme/kaydetme round-trip
- ASCII HP/SP parser: `3337/3337`, `3337 / 3337`, tek sayı, bozuk metin ve taşma reddi
- ASCII HP/SP bellek okuması: 32 bayt sınırı, NUL ve okunabilirlik kontrolü
- HP/SP/pozisyon/isim validasyonu
- Exponential retry ve fallback geçişi
- x86 pointer/DWORD boyutları
- Gerçek `VirtualQueryEx` + `ReadProcessMemory` ile kendi process okuma
- DataMapper ve AdapterLayer
- Pointer zinciri ve sıfır pointer reddi
- Pattern parser/wildcard
- `GetLocalTime` tabanlı dosya logger
- Shared memory telemetry, komut ACK ve olay IPC'si

Linux/macOS üzerinde yalnızca platform bağımsız JSON/config/validasyon/retry testleri derlenebilir; Windows entegrasyon testleri `#ifdef _WIN32` altındadır.

## 10. Sorun giderme

| Belirti | Olası neden | Çözüm |
|---|---|---|
| CMake “kesinlikle x86” hatası | `-A Win32` yok | Build klasörünü silip `scripts\build_x86.bat` çalıştırın |
| `Modul bulunamadi` | Yanlış `module.name` veya süreç kapandı | Modül adını kontrol edin, `F4` ile yenileyin |
| `Yapilandirma gerekli` | Zincir `enabled=false` | Config'de ilgili zinciri etkinleştirip `F11` |
| `Pattern bulunamadi` | Pattern yanlış/derleme farkı | Pattern ve `pattern_offset` değerlerini güncelleyin |
| Sürekli `RETRY` | Base/RVA/offset yanlış veya hedef henüz oluşmadı | Pointer adımlarını ve modül base'i doğrulayın |
| `Pointer hedef sayfasi okunabilir degil` | Ara pointer bozuk/sıfır | Zincir sırasını ve x86 pointer genişliğini kontrol edin |
| `Bellek okumasi basarisiz` | Alan sayfa sınırını aşıyor/erişim kapandı | Creature offset/kapasitesini küçültün/düzeltin |
| Validasyon `HP` hatası | Tip veya offset yanlış | `hp_type`, `max_hp`, `allow_dead` ayarlarını kontrol edin |
| ASCII HP/SP okunamıyor | Metin NUL ile bitmiyor, 32 bayttan uzun veya sayı formatı bozuk | `3337/3337` / `3337 / 3337` biçimini ve ilgili `hp`/`sp` ofsetini doğrulayın |
| Validasyon `Name` hatası | İsim offset/kapasitesi yanlış | `name`, `name_capacity`, `require_name` ayarlarını kontrol edin |
| `IPC bekleniyor` | DLL yüklenmedi veya monitor durdu | DLL yolunu/PID'yi kontrol edin; hostu yeniden başlatın |
| Heartbeat zaman aşımı | DLL thread durdu/process kapandı | Süreci ve logu inceleyin; `F4` veya yeniden enjeksiyon |
| `Enjeksiyon basarisiz` | Mimari, izin veya DLL bağımlılığı | x86 eşleşmesini ve DLL'nin host yanında olduğunu doğrulayın |
| Log açılmıyor | Klasör yazma izni yok | DLL klasörünü veya `log_path` değerini değiştirin |

### Güvenli kapanış sırası

1. `F10` ile örneklemeyi durdurun.
2. Gerekirse `shutdown` ile DLL monitor döngüsünü kapatın.
3. Hosttan `quit` ile çıkın.
4. DLL'i prosessten kaldırmanız gerekiyorsa bunu kendi test harness'ınızın kontrollü `FreeLibrary` akışıyla yapın; host otomatik unload yapmaz.

## 11. Dosya haritası

```text
CMakeLists.txt                  x86/Win32 hedefleri ve CTest
scripts/build_x86.bat           tek komutluk x86 build + test
config/                         varsayılan offset ve validasyon JSON'ları
src/common/                     JSON, config, string yardımcıları
src/dll/                        DllMain, monitor, bellek, validasyon, mapping,
                                logging ve IPC
src/host/                       konsol UI, kontroller, state/logic, sağlık,
                                açık LoadLibrary enjeksiyonu
tests/simulation_tests.cpp      platform bağımsız + Win32 x86 entegrasyon testleri
docs/runbook.md                 bu kılavuz
```

````
