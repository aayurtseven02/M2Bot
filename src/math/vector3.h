// ApexRadarAim Suite - Temel geometri tipleri
// ---------------------------------------------------------------------------
// Tum struct'lar alan bazli varsayilan baslatici (default member initializer)
// kullanir. Boylece `{0}` gibi hatali/tam olmayan sifirlama yapilmaz.
// Bu baslik platformdan bagimsizdir (Windows'a ozel API icermez) ve hem
// uygulama hem de birim testleri tarafindan dogrudan derlenebilir.
// ---------------------------------------------------------------------------
#pragma once

#include <cmath>
#include <cstdint>

namespace ara {

// Kayan nokta karsilastirmalari icin kucuk tolerans.
constexpr float kFloatEpsilon = 1.0e-6f;

struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;

    Vector2() = default;
    Vector2(float px, float py) : x(px), y(py) {}

    bool IsFinite() const {
        return std::isfinite(x) && std::isfinite(y);
    }

    float Length() const {
        return std::sqrt(x * x + y * y);
    }

    Vector2 operator+(const Vector2& o) const { return Vector2(x + o.x, y + o.y); }
    Vector2 operator-(const Vector2& o) const { return Vector2(x - o.x, y - o.y); }
    Vector2 operator*(float s) const { return Vector2(x * s, y * s); }
};

// Dunya uzayi (3B) noktasi. Apex / Source motorunda Z ekseni yukari yonde
// kullanilir; radar ve aci hesaplari bu varsayima gore yazilmistir.
struct Vector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vector3() = default;
    Vector3(float px, float py, float pz) : x(px), y(py), z(pz) {}

    bool IsFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }

    float Length2D() const {
        return std::sqrt(x * x + y * y);
    }

    float Length() const {
        return std::sqrt(x * x + y * y + z * z);
    }

    float DistanceTo(const Vector3& o) const {
        const float dx = x - o.x;
        const float dy = y - o.y;
        const float dz = z - o.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    // Sifir uzunlukta bolme yapmaz; basarisizsa false doner.
    bool TryNormalize(Vector3& out) const {
        const float len = Length();
        if (!std::isfinite(len) || len <= kFloatEpsilon) {
            out = Vector3();
            return false;
        }
        out = Vector3(x / len, y / len, z / len);
        return out.IsFinite();
    }

    Vector3 operator+(const Vector3& o) const { return Vector3(x + o.x, y + o.y, z + o.z); }
    Vector3 operator-(const Vector3& o) const { return Vector3(x - o.x, y - o.y, z - o.z); }
    Vector3 operator*(float s) const { return Vector3(x * s, y * s, z * s); }
    Vector3& operator+=(const Vector3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vector3& operator-=(const Vector3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};

// Kamera bakis acisi (derece). Apex'te pitch ve yaw ayri offsetlerde veya
// ardisik iki float olarak bulunur; hangi duzenin gecerli oldugu
// `OffsetsConfig::viewAngles` alaninda tanimlanir.
struct ViewAngles {
    float pitch = 0.0f; // yukari (+), asagi (-)
    float yaw = 0.0f;   // saat yonunun tersi (+), derece

    ViewAngles() = default;
    ViewAngles(float p, float y) : pitch(p), yaw(y) {}

    bool IsFinite() const {
        return std::isfinite(pitch) && std::isfinite(yaw);
    }
};

// 4x4 gorunum/projeksiyon matrisi (satir oncelikli). Yalnizca yardimci
// donusumler icin tutulur; radar katmani bunu zorunlu tutmaz.
struct Matrix4x4 {
    float m[4][4] = {};

    bool IsFinite() const {
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                if (!std::isfinite(m[r][c])) {
                    return false;
                }
            }
        }
        return true;
    }

    // Basit dogrulama: matrisin tamami sifir ise gecersizdir.
    bool IsUsable() const {
        if (!IsFinite()) {
            return false;
        }
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                if (std::fabs(m[r][c]) > kFloatEpsilon) {
                    return true;
                }
            }
        }
        return false;
    }
};

// Iki nokta arasindaki mesafeyi tasma/NaN uretmeden hesaplar.
inline bool TryDistance(const Vector3& a, const Vector3& b, float& outDistance) {
    if (!a.IsFinite() || !b.IsFinite()) {
        outDistance = 0.0f;
        return false;
    }
    const float d = a.DistanceTo(b);
    if (!std::isfinite(d)) {
        outDistance = 0.0f;
        return false;
    }
    outDistance = d;
    return true;
}

} // namespace ara
