// ApexRadarAim Suite - Harici konfigurasyon yukleyici
// ---------------------------------------------------------------------------
// `config/offsets_config.json` ve `config/aim_radar_settings.json` dosyalarini
// harici bagimlilik olmadan (gomulu, sinir kontrollu JSON ayristirici ile)
// okur ve merkezi `OffsetsConfig` / `AppSettings` yapilarina aktarir.
//
// Kurallar:
//  * Bilinmeyen anahtarlar hata degildir; uyari olarak toplanir.
//  * Sayisal alanlar hem JSON sayisi hem de "0x1E1D4E8" bicimli metin
//    olarak kabul edilir.
//  * Dosya boyutu, anahtar sayisi ve derinlik sinirlidir (DoS korumasi).
// ---------------------------------------------------------------------------
#pragma once

#include "config/offsets.h"
#include "config/settings.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ara {
namespace json {

enum class Type {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object
};

// Basit, kopyalanabilir JSON degeri.
class Value {
public:
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text;
    std::vector<Value> items;
    std::map<std::string, Value> members;

    bool IsNull() const { return type == Type::Null; }
    bool IsObject() const { return type == Type::Object; }
    bool IsArray() const { return type == Type::Array; }
    bool IsNumber() const { return type == Type::Number; }
    bool IsString() const { return type == Type::String; }
    bool IsBool() const { return type == Type::Bool; }

    // "a.b[2].c" bicimli yol ile alt deger arar; bulunamazsa nullptr.
    const Value* Find(std::string_view dottedPath) const;

    // Guvenli donusumler; tur uyusmazsa `fallback` doner.
    bool AsBool(bool fallback) const;
    double AsDouble(double fallback) const;
    float AsFloat(float fallback) const;
    int64_t AsInt64(int64_t fallback) const;
    // Ondalik veya "0x..." metin kabul eder; negatif/gecersizde fallback.
    uint64_t AsUint64(uint64_t fallback) const;
    std::string AsString(std::string fallback) const;

    size_t Size() const;
    const Value* At(size_t index) const;
};

struct ParseLimits {
    size_t maxDepth = 32;
    size_t maxNodes = 100000;
    size_t maxStringLength = 64u * 1024u;
    size_t maxDocumentBytes = 4u * 1024u * 1024u;
};

// Metni ayristirir. Hata durumunda `error` "satir:sutun: mesaj" icerir.
bool Parse(std::string_view input, Value& out, std::string& error,
           const ParseLimits& limits = ParseLimits());

// JSON metin kacisi (" ve \ kacar, kontrol karakterleri \u00XX olur).
std::string Escape(std::string_view text);

} // namespace json

enum class ConfigSource {
    Defaults,
    Primary,
    User
};

class ConfigLoader {
public:
    // Son yukleme sirasinda olusan uyarilar (bilinmeyen anahtar, kirpilan
    // deger vb.). UI/log tarafindan okunabilir.
    const std::vector<std::string>& Warnings() const { return m_warnings; }
    const std::string& LastError() const { return m_lastError; }
    void ClearDiagnostics();

    bool LoadOffsets(const std::string& path, OffsetsConfig& out);
    bool LoadSettings(const std::string& path, AppSettings& out);

    // Ayarlari JSON olarak yazar (Config Kaydet).
    bool SaveSettings(const std::string& path, const AppSettings& settings);

    // Offsets dosyasini yeniden yazar (fallback profili korur).
    bool SaveOffsets(const std::string& path, const OffsetsConfig& offsets);

    // Articles: dosya yolunu mutlaklastirir (calisma dizini farkli olabilir).
    static std::string ResolvePath(const std::string& path);

private:
    bool ReadDocument(const std::string& path, json::Value& out);
    void Warn(const std::string& message);
    void Fail(const std::string& message);

    std::vector<std::string> m_warnings;
    std::string m_lastError;
};

// Diskte bulunmayan bir offset dosyasi icin guvenli varsayilanlar uretir.
OffsetsConfig MakeDefaultOffsets();

} // namespace ara
