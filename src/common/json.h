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