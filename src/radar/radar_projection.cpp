#include "radar/radar_projection.h"

#include "math/radar_math.h"

#include <algorithm>
#include <cmath>

namespace ara {
namespace {

constexpr int kMinDim = 7;
constexpr int kMaxDim = 401;

} // namespace

void RadarProjection::ComputeCenter(const RadarSettings& settings, float& centerX,
                                    float& centerY) {
    centerX = static_cast<float>(settings.width / 2);
    centerY = static_cast<float>(settings.height / 2);
}

bool RadarProjection::IsInsideFrame(const RadarFrame& frame, float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    return x >= 0.0f && y >= 0.0f &&
           x < static_cast<float>(frame.width) && y < static_cast<float>(frame.height);
}

bool RadarProjection::Project(const WorldSnapshot& snapshot,
                              const RadarSettings& settings,
                              RadarFrame& out,
                              std::string& error) const {
    out = RadarFrame();
    error.clear();

    if (!settings.enabled) {
        error = "radar devre disi";
        return false;
    }
    if (settings.width < kMinDim || settings.width > kMaxDim ||
        settings.height < kMinDim || settings.height > kMaxDim) {
        error = "radar boyutlari gecersiz";
        return false;
    }
    if (!std::isfinite(settings.scale) || settings.scale <= 0.0f) {
        error = "radar olcegi gecersiz";
        return false;
    }
    if (!std::isfinite(settings.range) || settings.range <= 0.0f) {
        error = "radar menzili gecersiz";
        return false;
    }
    if (!snapshot.local.valid) {
        error = "yerel oyuncu dogrulanmadi";
        return false;
    }

    out.width = settings.width;
    out.height = settings.height;
    ComputeCenter(settings, out.centerX, out.centerY);
    out.range = settings.range;
    out.yaw = snapshot.local.viewAngles.yaw;
    out.localTeam = snapshot.local.team;
    out.frameId = snapshot.frameId;
    out.hasLocalPlayer = true;

    math::RadarInput input;
    input.localPosition = snapshot.local.position;
    input.localYawDegrees = snapshot.local.viewAngles.yaw;
    input.range = settings.range;
    input.scale = settings.scale;
    input.centerX = out.centerX;
    input.centerY = out.centerY;
    input.clampToRange = settings.clampToEdge;
    input.rotateWithPlayer = settings.rotateWithPlayer;

    const size_t limit = std::min(snapshot.count, kMaxSnapshotEntities);
    out.blips.reserve(std::min<size_t>(limit, 256));

    for (size_t i = 0; i < limit; ++i) {
        const EntitySnapshot& entity = snapshot.entities[i];
        if (!entity.valid) {
            continue;
        }
        const bool enemy = entity.enemy || (entity.team != snapshot.local.team);
        if (!enemy && !settings.showTeam) {
            continue;
        }
        if (!entity.alive && !settings.showDead) {
            continue;
        }

        math::RadarPoint point;
        if (!math::WorldToRadar(input, entity.position, point) || !point.valid) {
            continue;
        }

        // Olcekli konum tuvalin disina tasarsa gorsel olarak kirp.
        float x = point.x;
        float y = point.y;
        const float margin = 0.5f;
        const float maxX = static_cast<float>(out.width - 1) - margin;
        const float maxY = static_cast<float>(out.height - 1) - margin;
        bool visuallyClamped = false;
        if (x < margin) { x = margin; visuallyClamped = true; }
        if (y < margin) { y = margin; visuallyClamped = true; }
        if (x > maxX) { x = maxX; visuallyClamped = true; }
        if (y > maxY) { y = maxY; visuallyClamped = true; }
        if (!std::isfinite(x) || !std::isfinite(y)) {
            continue;
        }

        RadarBlip blip;
        blip.slot = entity.slot;
        blip.x = x;
        blip.y = y;
        blip.distance = entity.distance;
        blip.bearing = point.bearingDegrees;
        blip.behind = point.behind;
        blip.enemy = enemy;
        blip.clamped = point.clamped || visuallyClamped;
        blip.alive = entity.alive;
        blip.health = entity.health;

        const std::string& glyphSet = enemy ? settings.glyphEnemy : settings.glyphTeam;
        blip.glyph = glyphSet.empty() ? (enemy ? 'E' : 'T') : glyphSet.front();

        if (blip.enemy) {
            ++out.enemyCount;
        } else {
            ++out.teamCount;
        }
        if (blip.clamped) {
            ++out.clampedCount;
        }
        out.blips.push_back(blip);
    }

    return true;
}

} // namespace ara
