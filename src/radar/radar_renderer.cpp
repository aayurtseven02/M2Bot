#include "radar/radar_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace ara {
namespace {

constexpr int kCellScale = 8;

char GridGlyph(int x, int y, int width, int height, int centerX, int centerY) {
    // Merkezden gecen eksenler.
    if (x == centerX || y == centerY) {
        return '.';
    }
    // Halka: menzilin yarisinda zayif isaret.
    const float dx = static_cast<float>(x - centerX);
    const float dy = static_cast<float>(y - centerY);
    const float radius = static_cast<float>(std::min(width, height)) * 0.33f;
    if (radius > 1.0f) {
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (std::fabs(distance - radius) < 0.6f) {
            return ':';
        }
    }
    return ' ';
}

struct Rgb {
    unsigned char r;
    unsigned char g;
    unsigned char b;
};

Rgb ColorForCell(char cell) {
    switch (cell) {
        case 'E': return { 235, 70, 70 };
        case 'T': return { 70, 170, 235 };
        case '@': return { 255, 255, 255 };
        case '^': return { 200, 200, 90 };
        case '+':
        case '-':
        case '|': return { 90, 90, 90 };
        case '.': return { 45, 45, 45 };
        case ':': return { 30, 60, 60 };
        default: return { 12, 14, 18 };
    }
}

} // namespace

bool RadarRenderer::RenderToCanvas(const RadarFrame& frame, std::vector<char>& cells,
                                   int& width, int& height) const {
    width = 0;
    height = 0;
    cells.clear();

    if (frame.width < 3 || frame.height < 3) {
        return false;
    }
    if (frame.width > 401 || frame.height > 201) {
        return false;
    }

    const int w = frame.width;
    const int h = frame.height;
    cells.assign(static_cast<size_t>(w) * static_cast<size_t>(h), ' ');

    auto setCell = [&](int x, int y, char value) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
            return;
        }
        cells[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = value;
    };

    const int centerX = w / 2;
    const int centerY = h / 2;

    // Cerceve.
    for (int x = 0; x < w; ++x) {
        setCell(x, 0, '-');
        setCell(x, h - 1, '-');
    }
    for (int y = 0; y < h; ++y) {
        setCell(0, y, '|');
        setCell(w - 1, y, '|');
    }
    setCell(0, 0, '+');
    setCell(w - 1, 0, '+');
    setCell(0, h - 1, '+');
    setCell(w - 1, h - 1, '+');

    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            setCell(x, y, GridGlyph(x, y, w, h, centerX, centerY));
        }
    }

    // Oyuncu: merkezde ve baktigi yon yukari (radar oyuncuyla donuyorsa).
    setCell(centerX, centerY, '@');
    if (centerY - 1 > 0) {
        setCell(centerX, centerY - 1, '^');
    }

    // Blip'ler: yuvarlanmis piksel koordinatlari, sinir kontrolu ile.
    for (const RadarBlip& blip : frame.blips) {
        const int x = static_cast<int>(std::lround(blip.x));
        const int y = static_cast<int>(std::lround(blip.y));
        if (x <= 0 || y <= 0 || x >= w - 1 || y >= h - 1) {
            continue;
        }
        if (x == centerX && y == centerY) {
            continue;
        }
        char& cell = cells[static_cast<size_t>(y) * static_cast<size_t>(w) +
                           static_cast<size_t>(x)];
        // Dusman etiketi takim etiketinin uzerine yazsin.
        if (cell == ' ' || cell == '.' || cell == ':' || cell == 'T' || blip.enemy) {
            cell = blip.glyph;
        }
    }

    width = w;
    height = h;
    return true;
}

std::string RadarRenderer::RenderAscii(const RadarFrame& frame) const {
    std::vector<char> cells;
    int width = 0;
    int height = 0;
    if (!RenderToCanvas(frame, cells, width, height)) {
        return "(radar cizilemedi)\n";
    }

    std::string out;
    out.reserve(static_cast<size_t>(width) * static_cast<size_t>(height) + 256);
    for (int y = 0; y < height; ++y) {
        out.append(&cells[static_cast<size_t>(y) * static_cast<size_t>(width)],
                   static_cast<size_t>(width));
        out.push_back('\n');
    }

    if (m_showLegend) {
        char legend[256] = {};
        std::snprintf(legend, sizeof(legend),
                      "E: dusman (%u)  T: takim (%u)  @: siz  menzil: %.0f  yaw: %.1f\n",
                      static_cast<unsigned>(frame.enemyCount),
                      static_cast<unsigned>(frame.teamCount),
                      static_cast<double>(frame.range),
                      static_cast<double>(frame.yaw));
        out += legend;
    }
    return out;
}

bool RadarRenderer::SavePpm(const std::string& path, const RadarFrame& frame) const {
    std::vector<char> cells;
    int width = 0;
    int height = 0;
    if (!RenderToCanvas(frame, cells, width, height)) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path fsPath(path);
    if (fsPath.has_parent_path()) {
        std::filesystem::create_directories(fsPath.parent_path(), ec);
    }

    std::ofstream stream(fsPath, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        return false;
    }

    const int pixelWidth = width * kCellScale;
    const int pixelHeight = height * kCellScale;
    stream << "P6\n" << pixelWidth << " " << pixelHeight << "\n255\n";

    std::string row;
    row.reserve(static_cast<size_t>(pixelWidth) * 3u);
    for (int y = 0; y < height; ++y) {
        row.clear();
        for (int x = 0; x < width; ++x) {
            const Rgb color = ColorForCell(cells[static_cast<size_t>(y) *
                                                 static_cast<size_t>(width) +
                                                 static_cast<size_t>(x)]);
            for (int i = 0; i < kCellScale; ++i) {
                row.push_back(static_cast<char>(color.r));
                row.push_back(static_cast<char>(color.g));
                row.push_back(static_cast<char>(color.b));
            }
        }
        for (int repeat = 0; repeat < kCellScale; ++repeat) {
            stream.write(row.data(), static_cast<std::streamsize>(row.size()));
        }
    }
    return static_cast<bool>(stream);
}

} // namespace ara
