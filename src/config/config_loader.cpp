#include "config/config_loader.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace ara {
namespace json {
namespace {

constexpr size_t kMaxNodesHardLimit = 200000;

bool IsDigit(char c) {
    return c >= '0' && c <= '9';
}

int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void AppendUtf8(std::string& out, uint32_t codePoint) {
    if (codePoint <= 0x7Fu) {
        out.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (codePoint >> 6)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else if (codePoint <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (codePoint >> 12)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (codePoint >> 18)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    }
}

class Parser {
public:
    Parser(std::string_view input, const ParseLimits& limits)
        : m_input(input), m_limits(limits) {}

    bool Run(Value& out, std::string& error) {
        if (m_input.size() > m_limits.maxDocumentBytes) {
            error = "0:0: belge boyutu siniri asildi";
            return false;
        }
        SkipWhitespace();
        if (!ParseValue(out, 0)) {
            error = FormatPosition() + m_error;
            return false;
        }
        SkipWhitespace();
        if (m_pos != m_input.size()) {
            error = FormatPosition() + "dokuman sonunda beklenmeyen veri";
            return false;
        }
        if (m_nodes == 0) {
            error = "0:0: bos dokuman";
            return false;
        }
        return true;
    }

private:
    void SkipWhitespace() {
        while (m_pos < m_input.size()) {
            const char c = m_input[m_pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++m_pos;
            } else {
                break;
            }
        }
    }

    std::string FormatPosition() const {
        size_t line = 1;
        size_t column = 1;
        for (size_t i = 0; i < m_pos && i < m_input.size(); ++i) {
            if (m_input[i] == '\n') {
                ++line;
                column = 1;
            } else {
                ++column;
            }
        }
        return std::to_string(line) + ":" + std::to_string(column) + ": ";
    }

    void SetError(const char* message) {
        if (m_error.empty()) {
            m_error = message;
        }
    }

    bool CountNode() {
        ++m_nodes;
        if (m_nodes > m_limits.maxNodes || m_nodes > kMaxNodesHardLimit) {
            SetError("dugum sayisi siniri asildi");
            return false;
        }
        return true;
    }

    bool ParseValue(Value& out, size_t depth) {
        if (depth > m_limits.maxDepth) {
            SetError("ic ice yapi derinligi siniri asildi");
            return false;
        }
        SkipWhitespace();
        if (m_pos >= m_input.size()) {
            SetError("beklenmeyen dokuman sonu");
            return false;
        }
        if (!CountNode()) {
            return false;
        }

        const char c = m_input[m_pos];
        switch (c) {
            case '{': return ParseObject(out, depth);
            case '[': return ParseArray(out, depth);
            case '"': {
                out.type = Type::String;
                return ParseString(out.text);
            }
            case 't':
            case 'f': return ParseBool(out);
            case 'n': return ParseNull(out);
            default:
                if (c == '-' || IsDigit(c)) {
                    return ParseNumber(out);
                }
                SetError("beklenmeyen karakter");
                return false;
        }
    }

    bool ParseObject(Value& out, size_t depth) {
        out.type = Type::Object;
        ++m_pos; // '{'
        SkipWhitespace();
        if (m_pos < m_input.size() && m_input[m_pos] == '}') {
            ++m_pos;
            return true;
        }

        while (true) {
            SkipWhitespace();
            if (m_pos >= m_input.size() || m_input[m_pos] != '"') {
                SetError("nesne anahtari icin '\"' bekleniyordu");
                return false;
            }
            std::string key;
            if (!ParseString(key)) {
                return false;
            }
            SkipWhitespace();
            if (m_pos >= m_input.size() || m_input[m_pos] != ':') {
                SetError("anahtar sonrasi ':' bekleniyordu");
                return false;
            }
            ++m_pos;
            Value child;
            if (!ParseValue(child, depth + 1)) {
                return false;
            }
            // Yinelenen anahtarda son deger gecerlidir.
            out.members[key] = std::move(child);
            SkipWhitespace();
            if (m_pos >= m_input.size()) {
                SetError("nesne kapatilmadi");
                return false;
            }
            if (m_input[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_input[m_pos] == '}') {
                ++m_pos;
                return true;
            }
            SetError("nesne icinde ',' veya '}' bekleniyordu");
            return false;
        }
    }

    bool ParseArray(Value& out, size_t depth) {
        out.type = Type::Array;
        ++m_pos; // '['
        SkipWhitespace();
        if (m_pos < m_input.size() && m_input[m_pos] == ']') {
            ++m_pos;
            return true;
        }
        while (true) {
            Value child;
            if (!ParseValue(child, depth + 1)) {
                return false;
            }
            out.items.push_back(std::move(child));
            SkipWhitespace();
            if (m_pos >= m_input.size()) {
                SetError("dizi kapatilmadi");
                return false;
            }
            if (m_input[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_input[m_pos] == ']') {
                ++m_pos;
                return true;
            }
            SetError("dizi icinde ',' veya ']' bekleniyordu");
            return false;
        }
    }

    bool ParseString(std::string& out) {
        out.clear();
        ++m_pos; // acilis tirnagi
        while (m_pos < m_input.size()) {
            const char c = m_input[m_pos++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                SetError("dizge icinde kontrol karakteri");
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
                if (out.size() > m_limits.maxStringLength) {
                    SetError("dizge uzunlugu siniri asildi");
                    return false;
                }
                continue;
            }
            if (m_pos >= m_input.size()) {
                SetError("kacis dizisi yarim kaldi");
                return false;
            }
            const char esc = m_input[m_pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (m_pos + 4 > m_input.size()) {
                        SetError("\\u kacisi eksik");
                        return false;
                    }
                    uint32_t code = 0;
                    for (int i = 0; i < 4; ++i) {
                        const int v = HexValue(m_input[m_pos + static_cast<size_t>(i)]);
                        if (v < 0) {
                            SetError("gecersiz \\u kacisi");
                            return false;
                        }
                        code = (code << 4) | static_cast<uint32_t>(v);
                    }
                    m_pos += 4;
                    // Vekil cift (surrogate pair) destegi.
                    if (code >= 0xD800u && code <= 0xDBFFu && m_pos + 6 <= m_input.size() &&
                        m_input[m_pos] == '\\' && m_input[m_pos + 1] == 'u') {
                        uint32_t low = 0;
                        bool valid = true;
                        for (int i = 0; i < 4; ++i) {
                            const int v = HexValue(m_input[m_pos + 2 + static_cast<size_t>(i)]);
                            if (v < 0) {
                                valid = false;
                                break;
                            }
                            low = (low << 4) | static_cast<uint32_t>(v);
                        }
                        if (valid && low >= 0xDC00u && low <= 0xDFFFu) {
                            code = 0x10000u + ((code - 0xD800u) << 10) + (low - 0xDC00u);
                            m_pos += 6;
                        }
                    }
                    AppendUtf8(out, code);
                    break;
                }
                default:
                    SetError("bilinmeyen kacis dizisi");
                    return false;
            }
            if (out.size() > m_limits.maxStringLength) {
                SetError("dizge uzunlugu siniri asildi");
                return false;
            }
        }
        SetError("dizge kapatilmadi");
        return false;
    }

    bool ParseNumber(Value& out) {
        const size_t start = m_pos;
        if (m_pos < m_input.size() && m_input[m_pos] == '-') {
            ++m_pos;
        }
        if (m_pos >= m_input.size() || !IsDigit(m_input[m_pos])) {
            SetError("gecersiz sayi");
            return false;
        }
        // JSON standardi: basi sifirli sayilar ("01") gecersizdir.
        if (m_input[m_pos] == '0' && (m_pos + 1) < m_input.size() &&
            IsDigit(m_input[m_pos + 1])) {
            SetError("sayi basi sifirli olamaz");
            return false;
        }
        while (m_pos < m_input.size() && IsDigit(m_input[m_pos])) {
            ++m_pos;
        }
        if (m_pos < m_input.size() && m_input[m_pos] == '.') {
            ++m_pos;
            if (m_pos >= m_input.size() || !IsDigit(m_input[m_pos])) {
                SetError("ondalik kisim eksik");
                return false;
            }
            while (m_pos < m_input.size() && IsDigit(m_input[m_pos])) {
                ++m_pos;
            }
        }
        if (m_pos < m_input.size() && (m_input[m_pos] == 'e' || m_input[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_input.size() && (m_input[m_pos] == '+' || m_input[m_pos] == '-')) {
                ++m_pos;
            }
            if (m_pos >= m_input.size() || !IsDigit(m_input[m_pos])) {
                SetError("us kismi eksik");
                return false;
            }
            while (m_pos < m_input.size() && IsDigit(m_input[m_pos])) {
                ++m_pos;
            }
        }

        const std::string token(m_input.substr(start, m_pos - start));
        char* endPtr = nullptr;
        errno = 0;
        const double value = std::strtod(token.c_str(), &endPtr);
        if (endPtr == nullptr || *endPtr != '\0' || errno == ERANGE || !std::isfinite(value)) {
            SetError("sayi ayristirilamadi");
            return false;
        }
        out.type = Type::Number;
        out.number = value;
        return true;
    }

    bool ParseBool(Value& out) {
        if (m_input.compare(m_pos, 4, "true") == 0) {
            m_pos += 4;
            out.type = Type::Bool;
            out.boolean = true;
            return true;
        }
        if (m_input.compare(m_pos, 5, "false") == 0) {
            m_pos += 5;
            out.type = Type::Bool;
            out.boolean = false;
            return true;
        }
        SetError("gecersiz boolean");
        return false;
    }

    bool ParseNull(Value& out) {
        if (m_input.compare(m_pos, 4, "null") == 0) {
            m_pos += 4;
            out.type = Type::Null;
            return true;
        }
        SetError("gecersiz sabit");
        return false;
    }

    std::string_view m_input;
    ParseLimits m_limits;
    size_t m_pos = 0;
    size_t m_nodes = 0;
    std::string m_error;
};

} // namespace

const Value* Value::Find(std::string_view dottedPath) const {
    const Value* current = this;
    size_t pos = 0;
    while (pos < dottedPath.size() && current != nullptr) {
        // Nokta atla.
        if (dottedPath[pos] == '.') {
            ++pos;
            continue;
        }
        size_t end = pos;
        while (end < dottedPath.size() && dottedPath[end] != '.' && dottedPath[end] != '[') {
            ++end;
        }
        if (end > pos) {
            const std::string key(dottedPath.substr(pos, end - pos));
            if (!current->IsObject()) {
                return nullptr;
            }
            auto it = current->members.find(key);
            if (it == current->members.end()) {
                return nullptr;
            }
            current = &it->second;
            pos = end;
        }
        // Dizi indeksleri: [0], [12]
        while (pos < dottedPath.size() && dottedPath[pos] == '[') {
            const size_t close = dottedPath.find(']', pos);
            if (close == std::string_view::npos) {
                return nullptr;
            }
            const std::string indexText(dottedPath.substr(pos + 1, close - pos - 1));
            char* endPtr = nullptr;
            const long index = std::strtol(indexText.c_str(), &endPtr, 10);
            if (endPtr == nullptr || *endPtr != '\0' || index < 0) {
                return nullptr;
            }
            if (!current->IsArray() || static_cast<size_t>(index) >= current->items.size()) {
                return nullptr;
            }
            current = &current->items[static_cast<size_t>(index)];
            pos = close + 1;
        }
    }
    return current;
}

bool Value::AsBool(bool fallback) const {
    if (type == Type::Bool) {
        return boolean;
    }
    if (type == Type::Number) {
        return number != 0.0;
    }
    return fallback;
}

double Value::AsDouble(double fallback) const {
    if (type == Type::Number) {
        return number;
    }
    if (type == Type::String) {
        char* endPtr = nullptr;
        const double value = std::strtod(text.c_str(), &endPtr);
        if (endPtr != nullptr && *endPtr == '\0' && std::isfinite(value)) {
            return value;
        }
    }
    return fallback;
}

float Value::AsFloat(float fallback) const {
    const double value = AsDouble(static_cast<double>(fallback));
    if (!std::isfinite(value) || value > 3.0e38 || value < -3.0e38) {
        return fallback;
    }
    return static_cast<float>(value);
}

int64_t Value::AsInt64(int64_t fallback) const {
    if (type == Type::Number) {
        if (!std::isfinite(number) || number > 9.0e18 || number < -9.0e18) {
            return fallback;
        }
        return static_cast<int64_t>(number);
    }
    if (type == Type::String) {
        char* endPtr = nullptr;
        const long long value = std::strtoll(text.c_str(), &endPtr, 0);
        if (endPtr != nullptr && *endPtr == '\0') {
            return static_cast<int64_t>(value);
        }
    }
    return fallback;
}

uint64_t Value::AsUint64(uint64_t fallback) const {
    if (type == Type::Number) {
        if (!std::isfinite(number) || number < 0.0 || number > 1.8e19) {
            return fallback;
        }
        return static_cast<uint64_t>(number);
    }
    if (type == Type::String) {
        std::string_view view(text);
        while (!view.empty() && (view.front() == ' ' || view.front() == '\t')) {
            view.remove_prefix(1);
        }
        while (!view.empty() && (view.back() == ' ' || view.back() == '\t')) {
            view.remove_suffix(1);
        }
        if (view.empty() || view.front() == '-') {
            return fallback;
        }
        int base = 10;
        if (view.size() > 2 && view[0] == '0' && (view[1] == 'x' || view[1] == 'X')) {
            base = 16;
            view.remove_prefix(2);
        }
        if (view.empty()) {
            return fallback;
        }
        uint64_t value = 0;
        for (char c : view) {
            const int digit = HexValue(c);
            if (digit < 0 || digit >= base) {
                return fallback;
            }
            if (value > (UINT64_MAX - static_cast<uint64_t>(digit)) /
                            static_cast<uint64_t>(base)) {
                return fallback;
            }
            value = value * static_cast<uint64_t>(base) + static_cast<uint64_t>(digit);
        }
        return value;
    }
    return fallback;
}

std::string Value::AsString(std::string fallback) const {
    if (type == Type::String) {
        return text;
    }
    return fallback;
}

size_t Value::Size() const {
    if (type == Type::Array) {
        return items.size();
    }
    if (type == Type::Object) {
        return members.size();
    }
    return 0;
}

const Value* Value::At(size_t index) const {
    if (type != Type::Array || index >= items.size()) {
        return nullptr;
    }
    return &items[index];
}

bool Parse(std::string_view input, Value& out, std::string& error,
           const ParseLimits& limits) {
    out = Value();
    error.clear();
    Parser parser(input, limits);
    return parser.Run(out, error);
}

std::string Escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20u) {
                    char buffer[8] = {};
                    std::snprintf(buffer, sizeof(buffer), "\\u%04X",
                                  static_cast<unsigned>(static_cast<unsigned char>(c)));
                    out += buffer;
                } else {
                    out.push_back(c);
                }
                break;
        }
    }
    return out;
}

} // namespace json

// ---------------------------------------------------------------------------
// JSON yazici (Config Kaydet icin)
// ---------------------------------------------------------------------------
namespace {

class JsonWriter {
public:
    std::string Build() const { return m_out; }

    void BeginObject() { Open('{'); }
    void EndObject() { Close('}'); }
    void BeginArray() { Open('['); }
    void EndArray() { Close(']'); }

    void Key(const std::string& key) {
        BeforeValue();
        m_out += "\"";
        m_out += json::Escape(key);
        m_out += "\": ";
        m_pendingKey = true;
    }

    void String(const std::string& value) {
        Emit("\"" + json::Escape(value) + "\"");
    }

    void Number(double value) {
        if (!std::isfinite(value)) {
            Emit("0");
            return;
        }
        char buffer[64] = {};
        std::snprintf(buffer, sizeof(buffer), "%.6g", value);
        Emit(buffer);
    }

    void Integer(int64_t value) {
        char buffer[32] = {};
        std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value));
        Emit(buffer);
    }

    void Unsigned(uint64_t value) {
        char buffer[32] = {};
        std::snprintf(buffer, sizeof(buffer), "%llu", static_cast<unsigned long long>(value));
        Emit(buffer);
    }

    void Bool(bool value) { Emit(value ? "true" : "false"); }

    void Null() { Emit("null"); }

private:
    void Indent() {
        m_out.push_back('\n');
        m_out.append(m_depth * 2, ' ');
    }

    void Open(char bracket) {
        BeforeValue();
        m_out.push_back(bracket);
        m_stack.push_back(true);
        ++m_depth;
    }

    void Close(char bracket) {
        const bool empty = m_stack.empty() ? true : m_stack.back();
        if (!m_stack.empty()) {
            m_stack.pop_back();
        }
        if (m_depth > 0) {
            --m_depth;
        }
        if (!empty) {
            Indent();
        }
        m_out.push_back(bracket);
    }

    void BeforeValue() {
        if (!m_stack.empty() && !m_pendingKey) {
            if (!m_stack.back()) {
                m_out.push_back(',');
            }
            m_stack.back() = false;
            Indent();
        }
        m_pendingKey = false;
    }

    void Emit(const std::string& token) {
        BeforeValue();
        m_out += token;
    }

    std::string m_out;
    std::vector<bool> m_stack;
    size_t m_depth = 0;
    bool m_pendingKey = false;
};

} // namespace

// ---------------------------------------------------------------------------
// OffsetChain / ayar yardimcilari
// ---------------------------------------------------------------------------
const char* ToString(BoneTarget bone) {
    switch (bone) {
        case BoneTarget::Head: return "head";
        case BoneTarget::Chest: return "chest";
        case BoneTarget::Pelvis: return "pelvis";
    }
    return "head";
}

bool ParseBoneTarget(const std::string& text, BoneTarget& out) {
    std::string lower;
    lower.reserve(text.size());
    for (char c : text) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "head" || lower == "kafa") { out = BoneTarget::Head; return true; }
    if (lower == "chest" || lower == "gogus") { out = BoneTarget::Chest; return true; }
    if (lower == "pelvis" || lower == "govde") { out = BoneTarget::Pelvis; return true; }
    return false;
}

SettingsValidation ValidateSettings(const AppSettings& settings) {
    SettingsValidation result;

    const AimSettings& aim = settings.aim;
    if (!std::isfinite(aim.fovDegrees) || aim.fovDegrees <= 0.0f || aim.fovDegrees > 180.0f) {
        result.errors.push_back("aim.fovDegrees 0 ile 180 arasinda olmali");
    }
    if (!std::isfinite(aim.smoothing) || aim.smoothing < 0.0f || aim.smoothing > 50.0f) {
        result.errors.push_back("aim.smoothing 0 ile 50 arasinda olmali");
    }
    if (!std::isfinite(aim.maxDistance) || aim.maxDistance <= 0.0f || aim.maxDistance > 5000.0f) {
        result.errors.push_back("aim.maxDistance 0 ile 5000 arasinda olmali");
    }
    if (!std::isfinite(aim.minDistance) || aim.minDistance < 0.0f ||
        aim.minDistance >= aim.maxDistance) {
        result.errors.push_back("aim.minDistance, maxDistance'dan kucuk olmali");
    }
    if (!std::isfinite(aim.maxStepDegrees) || aim.maxStepDegrees <= 0.0f ||
        aim.maxStepDegrees > 90.0f) {
        result.errors.push_back("aim.maxStepDegrees 0 ile 90 arasinda olmali");
    }
    if (!std::isfinite(aim.predictionSeconds) || aim.predictionSeconds < 0.0f ||
        aim.predictionSeconds > 0.25f) {
        result.errors.push_back("aim.predictionSeconds 0 ile 0.25 arasinda olmali");
    }

    const RadarSettings& radar = settings.radar;
    if (radar.width < 11 || radar.width > 401) {
        result.errors.push_back("radar.width 11 ile 401 arasinda olmali");
    }
    if (radar.height < 7 || radar.height > 201) {
        result.errors.push_back("radar.height 7 ile 201 arasinda olmali");
    }
    if (radar.width % 2 == 0 || radar.height % 2 == 0) {
        result.warnings.push_back("radar boyutlari tek sayi olmali (merkez noktasi icin)");
    }
    if (!std::isfinite(radar.scale) || radar.scale <= 0.0f || radar.scale > 100.0f) {
        result.errors.push_back("radar.scale 0 ile 100 arasinda olmali");
    }
    if (!std::isfinite(radar.range) || radar.range <= 0.0f || radar.range > 5000.0f) {
        result.errors.push_back("radar.range 0 ile 5000 arasinda olmali");
    }
    if (radar.glyphEnemy.empty() || radar.glyphEnemy.size() > 2) {
        result.errors.push_back("radar.glyphEnemy 1-2 karakter olmali");
    }
    if (radar.glyphTeam.empty() || radar.glyphTeam.size() > 2) {
        result.errors.push_back("radar.glyphTeam 1-2 karakter olmali");
    }

    const RuntimeSettings& runtime = settings.runtime;
    if (runtime.refreshHz < 1 || runtime.refreshHz > 500) {
        result.errors.push_back("runtime.refreshHz 1 ile 500 arasinda olmali");
    }
    if (runtime.maxEntities < 1 ||
        runtime.maxEntities > static_cast<uint32_t>(kHardMaxEntitySlots)) {
        result.errors.push_back("runtime.maxEntities 1 ile 4096 arasinda olmali");
    }
    if (runtime.radarLogEveryFrames < 0 || runtime.radarLogEveryFrames > 3600) {
        result.errors.push_back("runtime.radarLogEveryFrames 0 ile 3600 arasinda olmali");
    }
    if (runtime.safeShutdownTimeoutMs < 100 || runtime.safeShutdownTimeoutMs > 60000) {
        result.errors.push_back("runtime.safeShutdownTimeoutMs 100 ile 60000 arasinda olmali");
    }
    if (runtime.logPath.empty()) {
        result.errors.push_back("runtime.logPath bos olamaz");
    }

    const RetrySettings& retry = settings.retry;
    if (retry.baseDelayMs < 10 || retry.baseDelayMs > 60000) {
        result.errors.push_back("retry.baseDelayMs 10 ile 60000 arasinda olmali");
    }
    if (retry.maxDelayMs < retry.baseDelayMs || retry.maxDelayMs > 600000) {
        result.errors.push_back("retry.maxDelayMs >= baseDelayMs ve <= 600000 olmali");
    }
    if (!std::isfinite(retry.backoffMultiplier) || retry.backoffMultiplier < 1.0 ||
        retry.backoffMultiplier > 10.0) {
        result.errors.push_back("retry.backoffMultiplier 1 ile 10 arasinda olmali");
    }
    if (retry.switchAfterConsecutiveFailures < 1 ||
        retry.switchAfterConsecutiveFailures > 1000) {
        result.errors.push_back("retry.switchAfterConsecutiveFailures 1 ile 1000 arasinda olmali");
    }
    if (retry.maxJitterMs > 60000) {
        result.errors.push_back("retry.maxJitterMs en fazla 60000 olmali");
    }

    result.ok = result.errors.empty();
    return result;
}

// ---------------------------------------------------------------------------
// ConfigLoader
// ---------------------------------------------------------------------------
void ConfigLoader::ClearDiagnostics() {
    m_warnings.clear();
    m_lastError.clear();
}

void ConfigLoader::Warn(const std::string& message) {
    if (m_warnings.size() < 256) {
        m_warnings.push_back(message);
    }
}

void ConfigLoader::Fail(const std::string& message) {
    m_lastError = message;
}

std::string ConfigLoader::ResolvePath(const std::string& path) {
    std::error_code ec;
    const std::filesystem::path fsPath(path);
    if (fsPath.is_absolute()) {
        return fsPath.lexically_normal().string();
    }
    const std::filesystem::path absolute =
        std::filesystem::absolute(fsPath, ec);
    if (ec) {
        return path;
    }
    return absolute.lexically_normal().string();
}

bool ConfigLoader::ReadDocument(const std::string& path, json::Value& out) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream.is_open()) {
        Fail("konfigurasyon dosyasi acilamadi: " + path);
        return false;
    }

    stream.seekg(0, std::ios::end);
    const std::streamoff size = stream.tellg();
    if (size <= 0) {
        Fail("konfigurasyon dosyasi bos: " + path);
        return false;
    }
    if (size > static_cast<std::streamoff>(json::ParseLimits().maxDocumentBytes)) {
        Fail("konfigurasyon dosyasi cok buyuk: " + path);
        return false;
    }
    stream.seekg(0, std::ios::beg);
    std::string content(static_cast<size_t>(size), '\0');
    stream.read(content.data(), size);
    if (!stream) {
        Fail("konfigurasyon dosyasi okunamadi: " + path);
        return false;
    }

    std::string error;
    if (!json::Parse(content, out, error)) {
        Fail("JSON hatasi (" + path + "): " + error);
        return false;
    }
    if (!out.IsObject()) {
        Fail("konfigurasyon kok nesnesi olmali: " + path);
        return false;
    }
    return true;
}

namespace {

OffsetChain ParseChain(const json::Value& root, const std::string& path,
                       const char* moduleFallback, std::vector<std::string>& warnings) {
    OffsetChain chain;
    chain.module = moduleFallback != nullptr ? moduleFallback : std::string();

    const json::Value* node = root.Find(path);
    if (node == nullptr) {
        return chain;
    }
    if (!node->IsObject()) {
        warnings.push_back(path + " bir nesne degil, yok sayildi");
        return OffsetChain();
    }

    const std::string module = node->Find("module") != nullptr
                                   ? node->Find("module")->AsString(chain.module)
                                   : chain.module;
    chain.module = module;

    if (const json::Value* rva = node->Find("rva")) {
        chain.rva = rva->AsUint64(0);
        if (chain.rva == 0) {
            warnings.push_back(path + ".rva sifir veya gecersiz");
        }
    }

    if (const json::Value* offsets = node->Find("offsets")) {
        if (!offsets->IsArray()) {
            warnings.push_back(path + ".offsets bir dizi degil, yok sayildi");
        } else {
            if (offsets->Size() > kMaxPointerDepth) {
                warnings.push_back(path + ".offsets en fazla " +
                                   std::to_string(kMaxPointerDepth) +
                                   " adim olabilir, fazlasi kirpildi");
            }
            const size_t count = std::min(offsets->Size(), kMaxPointerDepth);
            for (size_t i = 0; i < count; ++i) {
                const json::Value* item = offsets->At(i);
                if (item == nullptr) {
                    continue;
                }
                chain.offsets.push_back(item->AsUint64(0));
            }
        }
    }
    return chain;
}

void ParseProfile(const json::Value& root, const std::string& prefix,
                  const char* moduleFallback, OffsetProfile& profile,
                  std::vector<std::string>& warnings) {
    profile.label = prefix;
    profile.localPlayer = ParseChain(root, prefix + ".localPlayer", moduleFallback, warnings);
    profile.entityList = ParseChain(root, prefix + ".entityList", moduleFallback, warnings);
    profile.viewAngles = ParseChain(root, prefix + ".viewAngles", moduleFallback, warnings);
    profile.viewMatrix = ParseChain(root, prefix + ".viewMatrix", moduleFallback, warnings);
    profile.boneCache = ParseChain(root, prefix + ".boneCache", moduleFallback, warnings);
}

float ClampFloat(float value, float low, float high) {
    return std::max(low, std::min(high, value));
}

} // namespace

bool ConfigLoader::LoadOffsets(const std::string& path, OffsetsConfig& out) {
    ClearDiagnostics();
    json::Value root;
    const std::string resolved = ResolvePath(path);
    if (!ReadDocument(resolved, root)) {
        return false;
    }

    OffsetsConfig config = MakeDefaultOffsets();

    if (const json::Value* schema = root.Find("schemaVersion")) {
        config.schemaVersion = static_cast<uint32_t>(schema->AsUint64(config.schemaVersion));
    }
    if (config.schemaVersion != 2) {
        Warn("offsets semasi bilinmiyor (schemaVersion=" +
             std::to_string(config.schemaVersion) + "), uyumluluk modu");
    }

    if (const json::Value* name = root.Find("profileName")) {
        config.profileName = name->AsString(config.profileName);
    }
    if (const json::Value* process = root.Find("process")) {
        if (const json::Value* pname = process->Find("name")) {
            config.processName = pname->AsString(config.processName);
        }
        if (const json::Value* pid = process->Find("examplePid")) {
            config.examplePid = static_cast<uint32_t>(pid->AsUint64(config.examplePid));
        }
        if (const json::Value* req = process->Find("require64Bit")) {
            config.require64Bit = req->AsBool(config.require64Bit);
        }
    }
    if (const json::Value* modules = root.Find("modules")) {
        if (const json::Value* main = modules->Find("main")) {
            config.mainModule = main->AsString(config.mainModule);
        }
        if (const json::Value* client = modules->Find("client")) {
            config.clientModule = client->AsString(config.clientModule);
        }
    }
    if (const json::Value* build = root.Find("buildTag")) {
        config.buildTag = build->AsString(config.buildTag);
    }

    ParseProfile(root, "primary", config.clientModule.c_str(), config.primary, m_warnings);
    ParseProfile(root, "fallback", config.clientModule.c_str(), config.fallback, m_warnings);

    if (const json::Value* layout = root.Find("entityLayout")) {
        EntityLayout& target = config.layout;
        target.listStride = static_cast<uint32_t>(
            layout->Find("listStride") ? layout->Find("listStride")->AsUint64(target.listStride)
                                       : target.listStride);
        target.entityStride = static_cast<uint32_t>(
            layout->Find("entityStride") ? layout->Find("entityStride")->AsUint64(target.entityStride)
                                         : target.entityStride);
        target.maxSlots = static_cast<uint32_t>(
            layout->Find("maxSlots") ? layout->Find("maxSlots")->AsUint64(target.maxSlots)
                                     : target.maxSlots);
        target.viewPitchOffset = layout->Find("viewPitchOffset")
                                     ? layout->Find("viewPitchOffset")->AsUint64(0)
                                     : target.viewPitchOffset;
        target.viewYawOffset = layout->Find("viewYawOffset")
                                   ? layout->Find("viewYawOffset")->AsUint64(4)
                                   : target.viewYawOffset;
        target.eyePosition = layout->Find("eyePosition")
                                 ? layout->Find("eyePosition")->AsUint64(0)
                                 : target.eyePosition;
        target.slotsPerChunk = static_cast<uint32_t>(
            layout->Find("slotsPerChunk")
                ? layout->Find("slotsPerChunk")->AsUint64(target.slotsPerChunk)
                : target.slotsPerChunk);
        target.aliveLifeState = static_cast<uint8_t>(
            layout->Find("aliveLifeState")
                ? layout->Find("aliveLifeState")->AsUint64(target.aliveLifeState)
                : target.aliveLifeState);

        if (const json::Value* fields = layout->Find("fields")) {
            EntityFieldOffsets& f = target.fields;
            f.position = fields->Find("position") ? fields->Find("position")->AsUint64(f.position) : f.position;
            f.velocity = fields->Find("velocity") ? fields->Find("velocity")->AsUint64(f.velocity) : f.velocity;
            f.team = fields->Find("team") ? fields->Find("team")->AsUint64(f.team) : f.team;
            f.health = fields->Find("health") ? fields->Find("health")->AsUint64(f.health) : f.health;
            f.maxHealth = fields->Find("maxHealth") ? fields->Find("maxHealth")->AsUint64(f.maxHealth) : f.maxHealth;
            f.lifeState = fields->Find("lifeState") ? fields->Find("lifeState")->AsUint64(f.lifeState) : f.lifeState;
            f.index = fields->Find("index") ? fields->Find("index")->AsUint64(f.index) : f.index;
            f.boneCache = fields->Find("boneCache") ? fields->Find("boneCache")->AsUint64(f.boneCache) : f.boneCache;
        }

        if (const json::Value* bones = layout->Find("bones")) {
            BoneFieldOffsets& b = target.bones;
            b.boneArray = bones->Find("boneArray") ? bones->Find("boneArray")->AsUint64(b.boneArray) : b.boneArray;
            b.boneStride = static_cast<uint32_t>(
                bones->Find("boneStride") ? bones->Find("boneStride")->AsUint64(b.boneStride)
                                          : b.boneStride);
            b.headBoneId = static_cast<uint32_t>(
                bones->Find("headBoneId") ? bones->Find("headBoneId")->AsUint64(b.headBoneId)
                                          : b.headBoneId);
            b.chestBoneId = static_cast<uint32_t>(
                bones->Find("chestBoneId") ? bones->Find("chestBoneId")->AsUint64(b.chestBoneId)
                                           : b.chestBoneId);
            b.maxBoneId = static_cast<uint32_t>(
                bones->Find("maxBoneId") ? bones->Find("maxBoneId")->AsUint64(b.maxBoneId)
                                         : b.maxBoneId);
        }
    }

    if (const json::Value* capture = root.Find("capture")) {
        CaptureLimits& limits = config.capture;
        limits.maxReadBytes = static_cast<uint32_t>(
            capture->Find("maxReadBytes")
                ? capture->Find("maxReadBytes")->AsUint64(limits.maxReadBytes)
                : limits.maxReadBytes);
        limits.sanityRadius = capture->Find("sanityRadius")
                                  ? capture->Find("sanityRadius")->AsFloat(limits.sanityRadius)
                                  : limits.sanityRadius;
        limits.maxRange = capture->Find("maxRange")
                              ? capture->Find("maxRange")->AsFloat(limits.maxRange)
                              : limits.maxRange;
        limits.maxReadBytes = static_cast<uint32_t>(
            std::min<uint64_t>(limits.maxReadBytes, kMaxSingleReadBytes));
        limits.sanityRadius = ClampFloat(limits.sanityRadius, 100.0f, 2.0e6f);
        limits.maxRange = ClampFloat(limits.maxRange, 1.0f, 10000.0f);
    }

    // Okunamayan / bilinmeyen ust duzey anahtarlar icin uyari.
    static const char* kKnown[] = {
        "schemaVersion", "profileName", "process", "modules", "buildTag",
        "primary", "fallback", "entityLayout", "capture"
    };
    for (const auto& member : root.members) {
        bool known = false;
        for (const char* key : kKnown) {
            if (member.first == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            Warn("bilinmeyen offsets anahtari: " + member.first);
        }
    }

    out = config;
    return true;
}

bool ConfigLoader::LoadSettings(const std::string& path, AppSettings& out) {
    ClearDiagnostics();
    json::Value root;
    const std::string resolved = ResolvePath(path);
    if (!ReadDocument(resolved, root)) {
        return false;
    }

    AppSettings settings;
    if (const json::Value* aim = root.Find("aim")) {
        settings.aim.enabled = aim->Find("enabled") ? aim->Find("enabled")->AsBool(true) : settings.aim.enabled;
        settings.aim.fovDegrees = aim->Find("fovDegrees") ? aim->Find("fovDegrees")->AsFloat(settings.aim.fovDegrees) : settings.aim.fovDegrees;
        settings.aim.smoothing = aim->Find("smoothing") ? aim->Find("smoothing")->AsFloat(settings.aim.smoothing) : settings.aim.smoothing;
        settings.aim.maxDistance = aim->Find("maxDistance") ? aim->Find("maxDistance")->AsFloat(settings.aim.maxDistance) : settings.aim.maxDistance;
        settings.aim.minDistance = aim->Find("minDistance") ? aim->Find("minDistance")->AsFloat(settings.aim.minDistance) : settings.aim.minDistance;
        settings.aim.maxStepDegrees = aim->Find("maxStepDegrees") ? aim->Find("maxStepDegrees")->AsFloat(settings.aim.maxStepDegrees) : settings.aim.maxStepDegrees;
        settings.aim.invertPitch = aim->Find("invertPitch") ? aim->Find("invertPitch")->AsBool(false) : settings.aim.invertPitch;
        settings.aim.predictive = aim->Find("predictive") ? aim->Find("predictive")->AsBool(true) : settings.aim.predictive;
        settings.aim.predictionSeconds = aim->Find("predictionSeconds") ? aim->Find("predictionSeconds")->AsFloat(settings.aim.predictionSeconds) : settings.aim.predictionSeconds;
        if (const json::Value* bone = aim->Find("bone")) {
            BoneTarget parsed;
            if (ParseBoneTarget(bone->AsString("head"), parsed)) {
                settings.aim.bone = parsed;
            } else {
                Warn("aim.bone taninmadi, 'head' kullanilacak");
            }
        }
    }

    if (const json::Value* radar = root.Find("radar")) {
        settings.radar.enabled = radar->Find("enabled") ? radar->Find("enabled")->AsBool(true) : settings.radar.enabled;
        settings.radar.width = static_cast<int>(radar->Find("width") ? radar->Find("width")->AsInt64(settings.radar.width) : settings.radar.width);
        settings.radar.height = static_cast<int>(radar->Find("height") ? radar->Find("height")->AsInt64(settings.radar.height) : settings.radar.height);
        settings.radar.scale = radar->Find("scale") ? radar->Find("scale")->AsFloat(settings.radar.scale) : settings.radar.scale;
        settings.radar.range = radar->Find("range") ? radar->Find("range")->AsFloat(settings.radar.range) : settings.radar.range;
        settings.radar.rotateWithPlayer = radar->Find("rotateWithPlayer") ? radar->Find("rotateWithPlayer")->AsBool(true) : settings.radar.rotateWithPlayer;
        settings.radar.showTeam = radar->Find("showTeam") ? radar->Find("showTeam")->AsBool(true) : settings.radar.showTeam;
        settings.radar.showDead = radar->Find("showDead") ? radar->Find("showDead")->AsBool(false) : settings.radar.showDead;
        settings.radar.clampToEdge = radar->Find("clampToEdge") ? radar->Find("clampToEdge")->AsBool(true) : settings.radar.clampToEdge;
        settings.radar.drawGrid = radar->Find("drawGrid") ? radar->Find("drawGrid")->AsBool(true) : settings.radar.drawGrid;
        settings.radar.glyphEnemy = radar->Find("glyphEnemy") ? radar->Find("glyphEnemy")->AsString("E") : settings.radar.glyphEnemy;
        settings.radar.glyphTeam = radar->Find("glyphTeam") ? radar->Find("glyphTeam")->AsString("T") : settings.radar.glyphTeam;
    }

    if (const json::Value* runtime = root.Find("runtime")) {
        settings.runtime.refreshHz = static_cast<int>(runtime->Find("refreshHz") ? runtime->Find("refreshHz")->AsInt64(settings.runtime.refreshHz) : settings.runtime.refreshHz);
        settings.runtime.maxEntities = static_cast<uint32_t>(runtime->Find("maxEntities") ? runtime->Find("maxEntities")->AsUint64(settings.runtime.maxEntities) : settings.runtime.maxEntities);
        settings.runtime.liveTail = runtime->Find("liveTail") ? runtime->Find("liveTail")->AsBool(true) : settings.runtime.liveTail;
        settings.runtime.radarLogEveryFrames = static_cast<int>(runtime->Find("radarLogEveryFrames") ? runtime->Find("radarLogEveryFrames")->AsInt64(settings.runtime.radarLogEveryFrames) : settings.runtime.radarLogEveryFrames);
        settings.runtime.safeShutdownTimeoutMs = static_cast<int>(runtime->Find("safeShutdownTimeoutMs") ? runtime->Find("safeShutdownTimeoutMs")->AsInt64(settings.runtime.safeShutdownTimeoutMs) : settings.runtime.safeShutdownTimeoutMs);
        if (const json::Value* logPath = runtime->Find("logPath")) {
            settings.runtime.logPath = logPath->AsString(settings.runtime.logPath);
        }
        if (const json::Value* level = runtime->Find("logLevel")) {
            LogLevel parsed;
            if (ParseLogLevel(level->AsString("info"), parsed)) {
                settings.runtime.logLevel = parsed;
            } else {
                Warn("runtime.logLevel taninmadi, 'info' kullanilacak");
            }
        }
    }

    if (const json::Value* retry = root.Find("retry")) {
        settings.retry.maxAttempts = static_cast<uint32_t>(retry->Find("maxAttempts") ? retry->Find("maxAttempts")->AsUint64(settings.retry.maxAttempts) : settings.retry.maxAttempts);
        settings.retry.baseDelayMs = static_cast<uint32_t>(retry->Find("baseDelayMs") ? retry->Find("baseDelayMs")->AsUint64(settings.retry.baseDelayMs) : settings.retry.baseDelayMs);
        settings.retry.maxDelayMs = static_cast<uint32_t>(retry->Find("maxDelayMs") ? retry->Find("maxDelayMs")->AsUint64(settings.retry.maxDelayMs) : settings.retry.maxDelayMs);
        settings.retry.backoffMultiplier = retry->Find("backoffMultiplier") ? retry->Find("backoffMultiplier")->AsDouble(settings.retry.backoffMultiplier) : settings.retry.backoffMultiplier;
        settings.retry.switchAfterConsecutiveFailures = static_cast<uint32_t>(retry->Find("switchAfterConsecutiveFailures") ? retry->Find("switchAfterConsecutiveFailures")->AsUint64(settings.retry.switchAfterConsecutiveFailures) : settings.retry.switchAfterConsecutiveFailures);
        settings.retry.allowFallback = retry->Find("allowFallback") ? retry->Find("allowFallback")->AsBool(true) : settings.retry.allowFallback;
        settings.retry.maxJitterMs = static_cast<uint32_t>(retry->Find("maxJitterMs") ? retry->Find("maxJitterMs")->AsUint64(settings.retry.maxJitterMs) : settings.retry.maxJitterMs);
    }

    const SettingsValidation validation = ValidateSettings(settings);
    for (const std::string& warning : validation.warnings) {
        Warn(warning);
    }
    if (!validation.ok) {
        std::string joined;
        for (const std::string& error : validation.errors) {
            if (!joined.empty()) {
                joined += "; ";
            }
            joined += error;
        }
        Fail("ayar dogrulamasi basarisiz: " + joined);
        return false;
    }

    out = settings;
    return true;
}

bool ConfigLoader::SaveSettings(const std::string& path, const AppSettings& settings) {
    ClearDiagnostics();
    const SettingsValidation validation = ValidateSettings(settings);
    if (!validation.ok) {
        Fail("kaydetmeden once ayarlar gecersiz");
        return false;
    }

    JsonWriter writer;
    writer.BeginObject();
    writer.Key("schemaVersion");
    writer.Integer(2);

    writer.Key("aim");
    writer.BeginObject();
    writer.Key("enabled"); writer.Bool(settings.aim.enabled);
    writer.Key("fovDegrees"); writer.Number(settings.aim.fovDegrees);
    writer.Key("smoothing"); writer.Number(settings.aim.smoothing);
    writer.Key("maxDistance"); writer.Number(settings.aim.maxDistance);
    writer.Key("minDistance"); writer.Number(settings.aim.minDistance);
    writer.Key("maxStepDegrees"); writer.Number(settings.aim.maxStepDegrees);
    writer.Key("invertPitch"); writer.Bool(settings.aim.invertPitch);
    writer.Key("predictive"); writer.Bool(settings.aim.predictive);
    writer.Key("predictionSeconds"); writer.Number(settings.aim.predictionSeconds);
    writer.Key("bone"); writer.String(ToString(settings.aim.bone));
    writer.EndObject();

    writer.Key("radar");
    writer.BeginObject();
    writer.Key("enabled"); writer.Bool(settings.radar.enabled);
    writer.Key("width"); writer.Integer(settings.radar.width);
    writer.Key("height"); writer.Integer(settings.radar.height);
    writer.Key("scale"); writer.Number(settings.radar.scale);
    writer.Key("range"); writer.Number(settings.radar.range);
    writer.Key("rotateWithPlayer"); writer.Bool(settings.radar.rotateWithPlayer);
    writer.Key("showTeam"); writer.Bool(settings.radar.showTeam);
    writer.Key("showDead"); writer.Bool(settings.radar.showDead);
    writer.Key("clampToEdge"); writer.Bool(settings.radar.clampToEdge);
    writer.Key("drawGrid"); writer.Bool(settings.radar.drawGrid);
    writer.Key("glyphEnemy"); writer.String(settings.radar.glyphEnemy);
    writer.Key("glyphTeam"); writer.String(settings.radar.glyphTeam);
    writer.EndObject();

    writer.Key("runtime");
    writer.BeginObject();
    writer.Key("refreshHz"); writer.Integer(settings.runtime.refreshHz);
    writer.Key("maxEntities"); writer.Unsigned(settings.runtime.maxEntities);
    writer.Key("liveTail"); writer.Bool(settings.runtime.liveTail);
    writer.Key("logLevel"); writer.String(ToString(settings.runtime.logLevel));
    writer.Key("logPath"); writer.String(settings.runtime.logPath);
    writer.Key("radarLogEveryFrames"); writer.Integer(settings.runtime.radarLogEveryFrames);
    writer.Key("safeShutdownTimeoutMs"); writer.Integer(settings.runtime.safeShutdownTimeoutMs);
    writer.EndObject();

    writer.Key("retry");
    writer.BeginObject();
    writer.Key("maxAttempts"); writer.Unsigned(settings.retry.maxAttempts);
    writer.Key("baseDelayMs"); writer.Unsigned(settings.retry.baseDelayMs);
    writer.Key("maxDelayMs"); writer.Unsigned(settings.retry.maxDelayMs);
    writer.Key("backoffMultiplier"); writer.Number(settings.retry.backoffMultiplier);
    writer.Key("switchAfterConsecutiveFailures"); writer.Unsigned(settings.retry.switchAfterConsecutiveFailures);
    writer.Key("allowFallback"); writer.Bool(settings.retry.allowFallback);
    writer.Key("maxJitterMs"); writer.Unsigned(settings.retry.maxJitterMs);
    writer.EndObject();

    writer.EndObject();

    std::error_code ec;
    const std::filesystem::path fsPath(ResolvePath(path));
    if (fsPath.has_parent_path()) {
        std::filesystem::create_directories(fsPath.parent_path(), ec);
    }

    const std::string tempPath = fsPath.string() + ".tmp";
    {
        std::ofstream stream(tempPath, std::ios::binary | std::ios::trunc);
        if (!stream.is_open()) {
            Fail("ayar dosyasi yazilamadi: " + tempPath);
            return false;
        }
        const std::string document = writer.Build() + "\n";
        stream.write(document.data(), static_cast<std::streamsize>(document.size()));
        if (!stream) {
            Fail("ayar dosyasi yazimi tamamlanamadi");
            return false;
        }
    }

    // Atomik degistirme: once gecici dosya, sonra rename.
    std::filesystem::rename(tempPath, fsPath, ec);
    if (ec) {
        std::filesystem::remove(fsPath, ec);
        ec.clear();
        std::filesystem::rename(tempPath, fsPath, ec);
        if (ec) {
            std::filesystem::remove(tempPath, ec);
            Fail("ayar dosyasi tasinamadi: " + ec.message());
            return false;
        }
    }
    return true;
}

bool ConfigLoader::SaveOffsets(const std::string& path, const OffsetsConfig& offsets) {
    ClearDiagnostics();

    JsonWriter writer;
    writer.BeginObject();
    writer.Key("schemaVersion"); writer.Integer(offsets.schemaVersion);
    writer.Key("profileName"); writer.String(offsets.profileName);
    writer.Key("buildTag"); writer.String(offsets.buildTag);
    writer.Key("_note");
    writer.String("Degerler ornektir; oyun guncellemesinden sonra yeniden kalibre edilmelidir.");

    writer.Key("process");
    writer.BeginObject();
    writer.Key("name"); writer.String(offsets.processName);
    writer.Key("examplePid"); writer.Unsigned(offsets.examplePid);
    writer.Key("require64Bit"); writer.Bool(offsets.require64Bit);
    writer.EndObject();

    writer.Key("modules");
    writer.BeginObject();
    writer.Key("main"); writer.String(offsets.mainModule);
    writer.Key("client"); writer.String(offsets.clientModule);
    writer.EndObject();

    auto writeChain = [&writer](const char* key, const OffsetChain& chain) {
        writer.Key(key);
        writer.BeginObject();
        writer.Key("module"); writer.String(chain.module);
        writer.Key("rva");
        char buffer[32] = {};
        std::snprintf(buffer, sizeof(buffer), "0x%llX",
                      static_cast<unsigned long long>(chain.rva));
        writer.String(buffer);
        writer.Key("offsets");
        writer.BeginArray();
        for (uint64_t offset : chain.offsets) {
            char offsetBuffer[32] = {};
            std::snprintf(offsetBuffer, sizeof(offsetBuffer), "0x%llX",
                          static_cast<unsigned long long>(offset));
            writer.String(offsetBuffer);
        }
        writer.EndArray();
        writer.EndObject();
    };

    auto writeProfile = [&writer, &writeChain](const char* prefix, const OffsetProfile& profile) {
        writer.Key(prefix);
        writer.BeginObject();
        writeChain("localPlayer", profile.localPlayer);
        writeChain("entityList", profile.entityList);
        writeChain("viewAngles", profile.viewAngles);
        writeChain("viewMatrix", profile.viewMatrix);
        writeChain("boneCache", profile.boneCache);
        writer.EndObject();
    };

    writeProfile("primary", offsets.primary);
    writeProfile("fallback", offsets.fallback);

    writer.Key("entityLayout");
    writer.BeginObject();
    writer.Key("listStride"); writer.Unsigned(offsets.layout.listStride);
    writer.Key("entityStride"); writer.Unsigned(offsets.layout.entityStride);
    writer.Key("maxSlots"); writer.Unsigned(offsets.layout.maxSlots);
    writer.Key("viewPitchOffset"); writer.Unsigned(offsets.layout.viewPitchOffset);
    writer.Key("viewYawOffset"); writer.Unsigned(offsets.layout.viewYawOffset);
    writer.Key("eyePosition"); writer.Unsigned(offsets.layout.eyePosition);
    writer.Key("slotsPerChunk"); writer.Unsigned(offsets.layout.slotsPerChunk);
    writer.Key("aliveLifeState"); writer.Unsigned(offsets.layout.aliveLifeState);
    writer.Key("fields");
    writer.BeginObject();
    writer.Key("position"); writer.Unsigned(offsets.layout.fields.position);
    writer.Key("velocity"); writer.Unsigned(offsets.layout.fields.velocity);
    writer.Key("team"); writer.Unsigned(offsets.layout.fields.team);
    writer.Key("health"); writer.Unsigned(offsets.layout.fields.health);
    writer.Key("maxHealth"); writer.Unsigned(offsets.layout.fields.maxHealth);
    writer.Key("lifeState"); writer.Unsigned(offsets.layout.fields.lifeState);
    writer.Key("index"); writer.Unsigned(offsets.layout.fields.index);
    writer.Key("boneCache"); writer.Unsigned(offsets.layout.fields.boneCache);
    writer.EndObject();
    writer.Key("bones");
    writer.BeginObject();
    writer.Key("boneArray"); writer.Unsigned(offsets.layout.bones.boneArray);
    writer.Key("boneStride"); writer.Unsigned(offsets.layout.bones.boneStride);
    writer.Key("headBoneId"); writer.Unsigned(offsets.layout.bones.headBoneId);
    writer.Key("chestBoneId"); writer.Unsigned(offsets.layout.bones.chestBoneId);
    writer.Key("maxBoneId"); writer.Unsigned(offsets.layout.bones.maxBoneId);
    writer.EndObject();
    writer.EndObject();

    writer.Key("capture");
    writer.BeginObject();
    writer.Key("maxReadBytes"); writer.Unsigned(offsets.capture.maxReadBytes);
    writer.Key("sanityRadius"); writer.Number(offsets.capture.sanityRadius);
    writer.Key("maxRange"); writer.Number(offsets.capture.maxRange);
    writer.EndObject();

    writer.EndObject();

    std::error_code ec;
    const std::filesystem::path fsPath(ResolvePath(path));
    if (fsPath.has_parent_path()) {
        std::filesystem::create_directories(fsPath.parent_path(), ec);
    }
    std::ofstream stream(fsPath, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        Fail("offsets dosyasi yazilamadi: " + fsPath.string());
        return false;
    }
    const std::string document = writer.Build() + "\n";
    stream.write(document.data(), static_cast<std::streamsize>(document.size()));
    if (!stream) {
        Fail("offsets dosyasi yazimi tamamlanamadi");
        return false;
    }
    return true;
}

OffsetsConfig MakeDefaultOffsets() {
    OffsetsConfig config;

    config.primary.label = "primary";
    config.primary.localPlayer = { config.clientModule, 0x1E1D4E8, { 0x0 } };
    config.primary.entityList = { config.clientModule, 0x1E1E8C8, { 0x0 } };
    config.primary.viewAngles = { config.clientModule, 0x1D3B2A0, {} };
    config.primary.viewMatrix = { config.clientModule, 0x1B3A150, {} };
    config.primary.boneCache = { config.clientModule, 0x1E1D4F0, { 0x0 } };

    config.fallback.label = "fallback";
    config.fallback.localPlayer = { config.clientModule, 0x1E1D4F0, { 0x0 } };
    config.fallback.entityList = { config.clientModule, 0x1E1E8D0, { 0x0 } };
    config.fallback.viewAngles = { config.clientModule, 0x1D3B2A8, {} };
    config.fallback.viewMatrix = { config.clientModule, 0x1B3A158, {} };
    config.fallback.boneCache = { config.clientModule, 0x1E1D4F8, { 0x0 } };

    config.layout.listStride = 0x78;
    config.layout.entityStride = 0x8;
    config.layout.maxSlots = 1024;
    config.layout.slotsPerChunk = 512;
    config.layout.viewPitchOffset = 0;
    config.layout.viewYawOffset = 4;
    config.layout.eyePosition = 0x0;
    config.layout.aliveLifeState = 0;

    config.layout.fields.position = 0x174;
    config.layout.fields.velocity = 0x180;
    config.layout.fields.team = 0x450;
    config.layout.fields.health = 0x3F8;
    config.layout.fields.maxHealth = 0x3FC;
    config.layout.fields.lifeState = 0x798;
    config.layout.fields.index = 0x28;
    config.layout.fields.boneCache = 0xE98;

    config.layout.bones.boneArray = 0xE98;
    config.layout.bones.boneStride = 0x20;
    config.layout.bones.headBoneId = 6;
    config.layout.bones.chestBoneId = 4;
    config.layout.bones.maxBoneId = 128;

    config.capture.maxReadBytes = 64u * 1024u;
    config.capture.sanityRadius = 200000.0f;
    config.capture.maxRange = 1000.0f;

    return config;
}

} // namespace ara
