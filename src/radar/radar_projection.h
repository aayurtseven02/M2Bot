// ApexRadarAim Suite - Radar izdusum katmani
// ---------------------------------------------------------------------------
// WorldSnapshot -> RadarFrame: her varlik icin radar duzlemindeki piksel
// konumu, mesafesi, kerterizi ve dusman/takim etiketi uretilir. Cizim
// yapmaz; yalnizca dogrulanmis veri uretir (radar_renderer tuketir).
// ---------------------------------------------------------------------------
#pragma once

#include "config/settings.h"
#include "scanner/validator.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ara {

struct RadarBlip {
    uint32_t slot = 0;
    float x = 0.0f;
    float y = 0.0f;
    float distance = 0.0f;
    float bearing = 0.0f;
    bool behind = false;
    bool enemy = false;
    bool clamped = false;
    bool alive = false;
    int32_t health = 0;
    char glyph = 'E';
};

struct RadarFrame {
    std::vector<RadarBlip> blips;
    int width = 61;
    int height = 31;
    float centerX = 30.0f;
    float centerY = 15.0f;
    float range = 250.0f;
    float yaw = 0.0f;
    int32_t localTeam = 0;
    uint32_t enemyCount = 0;
    uint32_t teamCount = 0;
    uint32_t clampedCount = 0;
    uint64_t frameId = 0;
    bool hasLocalPlayer = false;
    std::string error;
};

class RadarProjection {
public:
    // Basarisizlikta false ve `out.error` doldurulur.
    bool Project(const WorldSnapshot& snapshot,
                 const RadarSettings& settings,
                 RadarFrame& out,
                 std::string& error) const;

    // Tuval merkezi (tek sayili boyutlarda tam orta).
    static void ComputeCenter(const RadarSettings& settings, float& centerX, float& centerY);

    // Piksel koordinati tuvalin icinde mi?
    static bool IsInsideFrame(const RadarFrame& frame, float x, float y);
};

} // namespace ara
