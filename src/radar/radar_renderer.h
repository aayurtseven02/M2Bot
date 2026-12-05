// ApexRadarAim Suite - Radar cizici
// ---------------------------------------------------------------------------
// RadarFrame'i karakter tabanli bir tuvale (konsol / log / overlay katmani)
// cizer. Tum cizim islemleri tuval sinirlari icinde kalir; tasan noktalar
// atilir. Istege bagli olarak PPM (P6) goruntu dosyasi uretilebilir; harici
// grafik kutuphanesi gerekmez.
// ---------------------------------------------------------------------------
#pragma once

#include "radar/radar_projection.h"

#include <string>
#include <vector>

namespace ara {

class RadarRenderer {
public:
    RadarRenderer() = default;

    // Cok satirli ASCII radar dondurur (cerceve + izgara + blip'ler + efsane).
    std::string RenderAscii(const RadarFrame& frame) const;

    // Karakter hucresine cizer; `cells` width*height boyutunda olur.
    bool RenderToCanvas(const RadarFrame& frame, std::vector<char>& cells,
                        int& width, int& height) const;

    // PPM P6 goruntusu yazar (8x8 piksel hucre). Hata durumunda false.
    bool SavePpm(const std::string& path, const RadarFrame& frame) const;

    void SetShowLegend(bool show) { m_showLegend = show; }
    bool ShowLegend() const { return m_showLegend; }

private:
    bool m_showLegend = true;
};

} // namespace ara
