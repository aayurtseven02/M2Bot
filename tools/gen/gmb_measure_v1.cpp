// GMB_OLCUM_V1 - oyuncu nesnesini zaman serisiyle olcer, dogru konum ofsetini
// profile'a uygular; isim ofsetini olcup tum varliklara uygular.
struct GmStats {
    std::uint32_t chg = 0;
    std::uint32_t dir = 0;
    float sum = 0.0F;
    float maxd = 0.0F;
    float last = 0.0F;
    float vmin = 0.0F;
    float vmax = 0.0F;
    float prev = 0.0F;
};

struct GmState {
    bool done = false;
    std::uintptr_t obj = 0;
    std::uint64_t next_ms = 0;
    int count = 0;
    std::uint32_t pos_off = 0;
    std::uint32_t name_off = 0;
    std::uint32_t level_off = 0;
    std::uint32_t level_val = 0;
    int level_hits = 0;
    int names_ok = 0;
    GmStats st[384];
};

inline GmState& Gm() {
    static GmState state;
    return state;
}

inline bool GmNameOk(const char* text, std::size_t len) {
    if (len < 3 || len > 28) return false;
    const unsigned char first = static_cast<unsigned char>(text[0]);
    const bool alpha = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') ||
                       first >= 0xC0;
    if (!alpha) return false;
    int letters = 0;
    int digits = 0;
    for (std::size_t i = 0; i < len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch < 0x20 || ch == 0x7F) return false;
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) ++letters;
        if (ch >= '0' && ch <= '9') ++digits;
    }
    return letters >= 2 && digits <= 2;
}

inline std::string GmReadNameAt(MemoryReader& reader, std::uintptr_t address) {
    char buffer[64] = {};
    if (!reader.ReadBytes(address, buffer, 40)) return std::string();
    std::size_t len = 0;
    while (len < 40 && buffer[len] != 0) ++len;
    if (GmNameOk(buffer, len)) return std::string(buffer, len);
    std::uint32_t pointer = 0;
    if (!reader.Read(address, pointer)) return std::string();
    if (pointer < 0x10000 || pointer >= 0x7FFE0000u) return std::string();
    char target[64] = {};
    if (!reader.ReadBytes(static_cast<std::uintptr_t>(pointer), target, 40)) return std::string();
    std::size_t tlen = 0;
    while (tlen < 40 && target[tlen] != 0) ++tlen;
    if (GmNameOk(target, tlen)) return std::string(target, tlen);
    return std::string();
}

inline std::string GmReadName(MemoryReader& reader, std::uintptr_t object) {
    const std::uint32_t offset = Gm().name_off;
    if (offset == 0 || object == 0) return std::string();
    return GmReadNameAt(reader, object + static_cast<std::uintptr_t>(offset));
}

inline EntityKind GmKindFromName(const std::string& name) {
    if (name.find("Metin") != std::string::npos ||
        name.find("metin") != std::string::npos) {
        return EntityKind::Metin;
    }
    return EntityKind::Monster;
}

inline std::string GmTrimPlayerName(const std::string& raw) {
    std::string text = raw;
    const std::size_t bar = text.find(" | ");
    if (bar != std::string::npos) text = text.substr(0, bar);
    const std::size_t dash = text.find(" - ");
    if (dash != std::string::npos) text = text.substr(0, dash);
    const std::size_t bracket = text.find(" [");
    if (bracket != std::string::npos) text = text.substr(0, bracket);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
    return text;
}

inline void GmStep(MemoryReader& reader, std::uintptr_t object,
                   std::uint32_t& x_offset, std::uint32_t& y_offset,
                   std::uint32_t& z_offset, const std::string& player_name) {
    GmState& state = Gm();
    if (state.done || object == 0) return;
    const std::uint64_t now = TickMs();
    if (now < state.next_ms) return;
    if (state.obj != object) {
        state.obj = object;
        state.count = 0;
        for (int i = 0; i < 384; ++i) state.st[i] = GmStats{};
    }
    std::uint8_t buffer[0x600] = {};
    if (!reader.ReadBytes(object, buffer, sizeof(buffer))) {
        state.next_ms = now + 500;
        return;
    }
    for (int i = 0; i < 384; ++i) {
        float value = 0.0F;
        std::memcpy(&value, buffer + i * 4, 4);
        if (!std::isfinite(value) || std::fabs(value) > 1.0e7F) continue;
        GmStats& s = state.st[i];
        if (state.count == 0) {
            s.last = value;
            s.vmin = value;
            s.vmax = value;
            continue;
        }
        const float delta = value - s.last;
        if (delta != 0.0F) {
            ++s.chg;
            s.sum += std::fabs(delta);
            if (std::fabs(delta) > s.maxd) s.maxd = std::fabs(delta);
            if (s.prev != 0.0F && ((delta > 0.0F) != (s.prev > 0.0F))) ++s.dir;
            s.prev = delta;
        }
        if (value < s.vmin) s.vmin = value;
        if (value > s.vmax) s.vmax = value;
        s.last = value;
    }
    ++state.count;
    state.next_ms = now + 120;
    if (state.count < 45) return;

    const std::uint32_t old_x = x_offset;
    const std::uint32_t old_y = y_offset;
    const std::uint32_t old_z = z_offset;

    int best = -1;
    double best_score = -1.0;
    for (int i = 0; i + 2 < 384; ++i) {
        const GmStats& a = state.st[i];
        const GmStats& b = state.st[i + 1];
        const GmStats& c = state.st[i + 2];
        if (std::fabs(a.last) < 500.0F || std::fabs(a.last) > 200000.0F) continue;
        if (std::fabs(b.last) < 500.0F || std::fabs(b.last) > 200000.0F) continue;
        if (a.chg < static_cast<std::uint32_t>(state.count * 6 / 10)) continue;
        if (b.chg < static_cast<std::uint32_t>(state.count * 6 / 10)) continue;
        if (a.dir < 3 || b.dir < 3) continue;
        double score = static_cast<double>(a.chg) + static_cast<double>(b.chg);
        if (std::fabs(c.last) < 2000.0F) score += 20.0;
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }

    const std::string want = GmTrimPlayerName(player_name);
    if (!want.empty()) {
        for (int i = 0; i < 384; ++i) {
            const std::uintptr_t address = object + static_cast<std::uintptr_t>(i * 4);
            if (GmReadNameAt(reader, address) == want) {
                state.name_off = static_cast<std::uint32_t>(i * 4);
                break;
            }
        }
    }

    state.level_hits = 0;
    for (int i = 1; i < 384; ++i) {
        std::uint32_t value = 0;
        std::memcpy(&value, buffer + i * 4, 4);
        if (value >= 1 && value <= 105) {
            ++state.level_hits;
            if (state.level_hits == 1) {
                state.level_off = static_cast<std::uint32_t>(i * 4);
                state.level_val = value;
            }
        }
    }

    if (best >= 0) {
        state.pos_off = static_cast<std::uint32_t>(best * 4);
        x_offset = static_cast<std::uint32_t>(best * 4);
        y_offset = static_cast<std::uint32_t>(best * 4 + 4);
        z_offset = static_cast<std::uint32_t>(best * 4 + 8);
    }
    state.done = true;

    if (std::FILE* fp = std::fopen("C:\\GMB\\olcum.txt", "w")) {
        std::fprintf(fp, "GMB_OLCUM_V1 smp=%d obj=0x%X emin=%d\n", state.count,
                     static_cast<unsigned int>(object), best >= 0 ? 1 : 0);
        std::fprintf(fp, "ESKI konum: x=0x%X y=0x%X z=0x%X\n", old_x, old_y, old_z);
        std::fprintf(fp, "YENI konum: x=0x%X y=0x%X z=0x%X\n", x_offset, y_offset, z_offset);
        std::fprintf(fp, "ISIM ofset=0x%X (aranan=%s)\n", state.name_off, want.c_str());
        std::fprintf(fp, "SEVIYE aday=0x%X deger=%u toplam=%d\n", state.level_off,
                     state.level_val, state.level_hits);
        std::fprintf(fp, "KONUM ADAYLARI (off chg dir ortDelta maxDelta son)\n");
        int printed = 0;
        for (int round = 0; round < 6; ++round) {
            int pick = -1;
            for (int i = 0; i < 384; ++i) {
                if (state.st[i].chg < 5) continue;
                if (pick < 0) {
                    pick = i;
                    continue;
                }
                const double avg_pick = static_cast<double>(state.st[pick].sum) /
                                        static_cast<double>(state.st[pick].chg);
                const double avg_i = static_cast<double>(state.st[i].sum) /
                                     static_cast<double>(state.st[i].chg);
                if (avg_i < avg_pick) pick = i;
            }
            if (pick < 0) break;
            const GmStats& s = state.st[pick];
            std::fprintf(fp, "  0x%03X %u %u %.1f %.1f %.1f%s\n",
                         static_cast<unsigned int>(pick * 4), s.chg, s.dir,
                         static_cast<double>(s.chg > 0
                                                 ? s.sum / static_cast<float>(s.chg)
                                                 : 0.0F),
                         static_cast<double>(s.maxd), static_cast<double>(s.last),
                         pick * 4 == static_cast<int>(x_offset) ? "  <-- SECILEN" : "");
            state.st[pick].chg = 0;
            ++printed;
        }
        if (printed == 0) std::fprintf(fp, "  (aday yok)\n");
        std::fclose(fp);
    }
}
