// ApexRadarAim Suite - Merkezi offset tanimlari
// ---------------------------------------------------------------------------
// !!! OYUN GUNCELLEMESI UYARISI !!!
// Asagidaki tum RVA ve alan ofsetleri ORNEK degerlerdir. r5apex_dx12.exe
// her buyuk guncellemede modul tabanlarini, entity listesini, kamera ve kemik
// yerlesimlerini degistirir. Guncelleme sonrasi `config/offsets_config.json`
// dosyasindaki degerler yeniden kalibre edilmelidir. Canli dogrulama
// `EntityValidator::ValidateOffsets()` ve `RetryPolicy` fallback gecisi ile
// korunur.
// ---------------------------------------------------------------------------
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ara {

// Pointer zincirinde izin verilen en fazla dolaylama adimi.
inline constexpr size_t kMaxPointerDepth = 8;

// Ayni karede taranabilecek en fazla entity yuvasi.
inline constexpr uint32_t kHardMaxEntitySlots = 4096;

// Tek bir ReadProcessMemory cagrisinda okunabilecek ust sinir (1 MiB).
inline constexpr uint32_t kMaxSingleReadBytes = 1024u * 1024u;

// `module + rva + offsets` ile cozulen bir adres zinciri.
// `offsets` bos ise: adres = modulTaban + rva.
// Dolu ise: her adimda okunan 64-bit isaretciye ilgili ofset eklenir.
struct OffsetChain {
    std::string module;              // "client.dll"; bos ise ana modul
    uint64_t rva = 0;                // modul tabanina gore RVA
    std::vector<uint64_t> offsets;    // dolaylama adimlari

    bool HasBase() const { return !module.empty() && rva != 0; }
    size_t Depth() const { return offsets.size(); }
};

// Ayni alanlarin ana ve yedek (fallback) varyantlari. Oyun guncellemesinde
// ana profil dogrulamayi gecemezse yedek profil devreye alinir.
struct OffsetProfile {
    std::string label;
    OffsetChain localPlayer;
    OffsetChain entityList;
    OffsetChain viewAngles;
    OffsetChain viewMatrix;
    OffsetChain boneCache;
};

// Entity yapisi icindeki alan ofsetleri (entity tabanina gore).
struct EntityFieldOffsets {
    uint64_t position = 0;    // Vector3 (m_vecAbsOrigin)
    uint64_t velocity = 0;    // Vector3
    uint64_t team = 0;        // int32
    uint64_t health = 0;      // int32
    uint64_t maxHealth = 0;   // int32
    uint64_t lifeState = 0;   // uint8 (0 = canli)
    uint64_t index = 0;       // int32 (entity slot / handle)
    uint64_t boneCache = 0;   // kemik matrisi isaretcisi
};

// Kemik yerlesimi. Bone id'leri oyun surumune gore degisir.
struct BoneFieldOffsets {
    uint64_t boneArray = 0;     // entity + boneArray -> matris dizisi
    uint32_t boneStride = 0x20; // tek kemik matrisinin bayt boyutu
    uint32_t headBoneId = 6;    // kafa kemiği
    uint32_t chestBoneId = 4;   // gogus kemiği
    uint32_t maxBoneId = 128;   // guvenli ust sinir
};

// Entity listesi ve alan yerlesimi.
struct EntityLayout {
    uint32_t listStride = 0x78;    // entity list chunk adimi
    uint32_t entityStride = 0x8;   // chunk icindeki isaretci adimi (x64 -> 8)
    uint32_t maxSlots = 1024;      // her karede denenecek yuva sayisi
    uint32_t slotsPerChunk = 512;  // her chunk'taki yuva sayisi (0 -> duz dizi)
    uint64_t viewPitchOffset = 0; // viewAngles zinciri + pitch
    uint64_t viewYawOffset = 4;   // viewAngles zinciri + yaw
    uint64_t eyePosition = 0;     // local player + goz konumu
    uint8_t aliveLifeState = 0;   // lifeState bu degere esitse canli
    EntityFieldOffsets fields;
    BoneFieldOffsets bones;
};

// Bellek okuma guvenlik sinirlari.
struct CaptureLimits {
    uint32_t maxReadBytes = 64u * 1024u; // tek okuma ust siniri
    float sanityRadius = 200000.0f;      // dunya koordinat akil kontrolu
    float maxRange = 1000.0f;            // radar/aim ust menzili
};

struct OffsetsConfig {
    uint32_t schemaVersion = 2;
    std::string profileName = "r5apex_dx12";
    std::string processName = "r5apex_dx12.exe";
    uint32_t examplePid = 20924;
    bool require64Bit = true;
    std::string mainModule = "r5apex_dx12.exe";
    std::string clientModule = "client.dll";
    std::string buildTag = "example-placeholder";

    OffsetProfile primary;
    OffsetProfile fallback;
    EntityLayout layout;
    CaptureLimits capture;

    const OffsetProfile& ActiveProfile(bool fallbackMode) const {
        return fallbackMode ? fallback : primary;
    }
};

// Offsets dogrulama sonucu: hatalar uygulamayi durdurur, uyarilar sadece
// loglanir (ornegin fallback profilin eksik olmasi).
struct OffsetValidation {
    bool ok = false;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

} // namespace ara
