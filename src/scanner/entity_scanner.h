// ApexRadarAim Suite - Entity / kamera tarayici
// ---------------------------------------------------------------------------
// Akis: `ResolvedAddresses` (modul cozumlemesinden gelir)
//   -> local player + view angles
//   -> entity listesi (chunk'li model)
//   -> her entity icin alan okumasi
//   -> EntityValidator ile canli dogrulama
//   -> WorldSnapshot (radar/aim katmanlarina girdi)
//
// OYUN GUNCELLEMESI: Entity listesi modeli (chunk boyutu, stride), oyuncu
// struct alanlari, kamera ofsetleri ve kemik yerlesimi degisir. Bu modul
// yalnizca `OffsetsConfig` uzerinden calisir; kodda sabit adres yoktur.
// ---------------------------------------------------------------------------
#pragma once

#include "config/offsets.h"
#include "config/settings.h"
#include "logging/file_logger.h"
#include "memory/memory_reader.h"
#include "scanner/validator.h"

#include <cstdint>
#include <map>
#include <string>

namespace ara {

// Modul tabanlari kullanilarak cozulmus mutlak adresler.
struct ResolvedAddresses {
    uint64_t localPlayer = 0;
    uint64_t entityList = 0;
    uint64_t viewAngles = 0;
    uint64_t viewMatrix = 0;
    uint64_t boneCache = 0;
    std::string profileLabel;
};

// `moduleBases`: "client.dll" -> taban adresi. Chain'in modulu bulunamazsa
// hata dondurulur (sessizce 0 kullanilmaz).
bool ResolveAddresses(IMemoryReader& reader,
                      const std::map<std::string, uint64_t>& moduleBases,
                      const OffsetProfile& profile,
                      ResolvedAddresses& out,
                      std::string& error);

struct ScannerLimits {
    uint32_t maxEntities = 512;
    uint32_t maxSlots = 1024;
    float maxDistance = 1000.0f;
    bool readVelocity = true;
    bool readIndex = true;
};

class EntityScanner {
public:
    explicit EntityScanner(IMemoryReader& reader, FileLogger* logger = nullptr);

    // Tek kare taramasi. Basarisizlikta `error` Turkce aciklama icerir ve
    // `out` kismi veri barindirabilir (count sifirlanir).
    bool Scan(const ResolvedAddresses& addresses,
              const OffsetsConfig& offsets,
              const ScannerLimits& limits,
              WorldSnapshot& out,
              std::string& error);

    bool ReadLocalPlayer(const ResolvedAddresses& addresses,
                         const OffsetsConfig& offsets,
                         const ValidationLimits& limits,
                         LocalPlayerSnapshot& out,
                         std::string& error);

    // Kafa/gogus kemiğinin dunya konumu. Hata durumunda `out` degismez.
    bool ReadBonePosition(uint64_t entityAddress,
                          BoneTarget bone,
                          const OffsetsConfig& offsets,
                          Vector3& out);

    uint64_t FrameId() const { return m_frameId; }
    void Reset();

private:
    bool ReadEntityFields(uint64_t entityAddress,
                          uint32_t slot,
                          const OffsetsConfig& offsets,
                          const LocalPlayerSnapshot& local,
                          const ValidationLimits& limits,
                          const ScannerLimits& scanLimits,
                          EntitySnapshot& out,
                          RejectReason& reason);

    IMemoryReader& m_reader;
    FileLogger* m_logger = nullptr;
    EntityValidator m_validator;
    uint64_t m_frameId = 0;
};

} // namespace ara
