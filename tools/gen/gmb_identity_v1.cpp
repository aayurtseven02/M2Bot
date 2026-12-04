    // GMB_KIMLIK_V1
    // Seviye: paneldeki gercek HP/MAX_HP/SP/MAX_SP DWORD dortlusu bellekte aranir;
    //         bulunan dizinin 16 bayt gerisi LEVEL'dir (1..130 dogrulamasi).
    // Sinif : oyuncu nesnesindeki irk alani (0..8) "varliklarin irki buyuktur"
    //         olcutuyle olculur; job = race % 4, race 8 = Lycan.
    {
        static int k_try = 0;
        static std::uint64_t k_next = 0;
        static std::uintptr_t k_level_addr = 0;
        static std::uint32_t k_race_off = 0;
        static int k_race_ok = 0;
        static int k_logged = 0;

        const std::uint64_t k_now = TickMs();

        if (k_level_addr == 0 && k_try < 6 && k_now >= k_next && player.hp_valid &&
            player.sp_valid && player.max_hp > 0 && player.max_sp > 0 &&
            player.hp > 0 && player.sp >= 0) {
            ++k_try;
            k_next = k_now + 7000;
            const std::uint32_t want_hp = static_cast<std::uint32_t>(player.hp);
            const std::uint32_t want_mhp = static_cast<std::uint32_t>(player.max_hp);
            const std::uint32_t want_sp = static_cast<std::uint32_t>(player.sp);
            const std::uint32_t want_msp = static_cast<std::uint32_t>(player.max_sp);
            const std::uint64_t start = TickMs();
            std::vector<std::uint8_t> buf(0x10000, 0);
            std::uintptr_t cur = 0x10000;
            while (cur < 0x7FFE0000u && k_level_addr == 0 && (TickMs() - start) < 5000) {
                MEMORY_BASIC_INFORMATION mbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(cur), &mbi,
                                   sizeof(mbi)) != sizeof(mbi)) {
                    break;
                }
                const std::uintptr_t rb = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
                const std::size_t rs = static_cast<std::size_t>(mbi.RegionSize);
                if (rs == 0) break;
                const std::uintptr_t re = rb + rs;
                if (re <= cur) break;
                const bool okp = (mbi.State == MEM_COMMIT) &&
                                 ((mbi.Protect & PAGE_GUARD) == 0) &&
                                 ((mbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(mbi.Protect);
                if (okp) {
                    std::uintptr_t c = rb;
                    while (c + 4 <= re && k_level_addr == 0 && (TickMs() - start) < 5000) {
                        if (!reader_.ReadBytes(c, buf.data(), buf.size())) break;
                        for (std::size_t i = 0; i + 16 <= buf.size(); i += 4) {
                            std::uint32_t v0 = 0;
                            std::uint32_t v1 = 0;
                            std::uint32_t v2 = 0;
                            std::uint32_t v3 = 0;
                            std::memcpy(&v0, buf.data() + i, 4);
                            std::memcpy(&v1, buf.data() + i + 4, 4);
                            std::memcpy(&v2, buf.data() + i + 8, 4);
                            std::memcpy(&v3, buf.data() + i + 12, 4);
                            if (v0 != want_hp || v1 != want_mhp) continue;
                            if (k_try <= 3 && (v2 != want_sp || v3 != want_msp)) continue;
                            if (c + i < 0x20) continue;
                            std::uint32_t level_value = 0;
                            if (!reader_.Read(c + i - 16, level_value)) continue;
                            if (level_value < 1 || level_value > 130) continue;
                            k_level_addr = c + i - 16;
                            break;
                        }
                        c += buf.size();
                    }
                }
                cur = re;
            }
        }

        if (k_race_off == 0 && position_base_ != 0 && frame.entities.size() >= 8) {
            std::vector<std::uint8_t> pbuf(0x600, 0);
            if (reader_.ReadBytes(position_base_, pbuf.data(), pbuf.size())) {
                int best = -1;
                int best_score = -1000000;
                const int total = static_cast<int>(frame.entities.size());
                for (std::uint32_t off = 0x10; off + 4 <= 0x600; off += 4) {
                    std::uint32_t pv = 0;
                    std::memcpy(&pv, pbuf.data() + off, 4);
                    if (pv > 8) continue;
                    int big = 0;
                    int small = 0;
                    std::uint32_t distinct[24] = {};
                    int distinct_count = 0;
                    bool read_ok = true;
                    for (const Entity& e : frame.entities) {
                        if (e.address == 0) continue;
                        std::uint32_t ev = 0;
                        if (!reader_.Read(e.address + static_cast<std::uintptr_t>(off), ev)) {
                            read_ok = false;
                            break;
                        }
                        if (ev > 8) {
                            ++big;
                            bool seen = false;
                            for (int q = 0; q < distinct_count; ++q) {
                                if (distinct[q] == ev) {
                                    seen = true;
                                    break;
                                }
                            }
                            if (!seen && distinct_count < 24) {
                                distinct[distinct_count] = ev;
                                ++distinct_count;
                            }
                        } else {
                            ++small;
                        }
                    }
                    if (!read_ok) continue;
                    if (big * 10 < total * 8) continue;
                    if (distinct_count < 2) continue;
                    const int score = big * 4 - distinct_count * 3;
                    if (score > best_score) {
                        best_score = score;
                        best = static_cast<int>(off);
                    }
                }
                if (best >= 0) {
                    k_race_off = static_cast<std::uint32_t>(best);
                    k_race_ok = 1;
                }
            }
        }

        if (k_level_addr != 0) {
            std::uint32_t level_now = 0;
            if (reader_.Read(k_level_addr, level_now) && level_now >= 1 && level_now <= 130) {
                player.level = level_now;
            }
        }
        if (k_race_ok != 0 && k_race_off != 0) {
            std::uint32_t race = 0;
            if (reader_.Read(position_base_ + static_cast<std::uintptr_t>(k_race_off), race) &&
                race <= 8) {
                static const char* kJobNames[5] = {"Savasci", "Ninja", "Sura", "Saman", "Lycan"};
                player.job = (race == 8) ? kJobNames[4] : kJobNames[race % 4];
            }
        }

        if (k_logged == 0 && (k_level_addr != 0 || k_race_ok != 0)) {
            k_logged = 1;
            if (std::FILE* fp = std::fopen("C:\\GMB\\kimlik.txt", "w")) {
                std::fprintf(fp, "GMB_KIMLIK_V1 deneme=%d seviye_adres=0x%X irk_ofset=0x%X\n",
                             k_try, static_cast<unsigned int>(k_level_addr), k_race_off);
                std::fprintf(fp, "panel hp=%d/%d sp=%d/%d\n", player.hp, player.max_hp,
                             player.sp, player.max_sp);
                std::uint32_t lv = 0;
                std::uint32_t race = 0;
                if (k_level_addr != 0) reader_.Read(k_level_addr, lv);
                if (k_race_off != 0) {
                    reader_.Read(position_base_ + static_cast<std::uintptr_t>(k_race_off), race);
                }
                std::fprintf(fp, "okunan seviye=%u irk=%u\n", lv, race);
                std::fclose(fp);
            }
        }
    }
