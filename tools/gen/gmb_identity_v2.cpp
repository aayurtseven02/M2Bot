    // GMB_KIMLIK_V1
    // 1) ISIM: pencere basligina GEREK YOK. Varlik nesneleri uzerinde ofset oylamasi:
    //    her ofset icin kac varlikta gecerli isim cikiyor ve kac farkli isim var.
    // 2) SEVIYE: paneldeki HP degeri bellekte DWORD (ve float) olarak aranir;
    //    adayin 16 bayt gerisi LEVEL olmali (1..130) ve +4'u MAX_HP olmali (>= HP).
    // 3) SINIF: oyuncu nesnesindeki irk alani; varliklarin irki buyuktur olcutu.
    // Durum satiri ust baslikta gorunur (N/L/R ofsetleri).
    {
        static int k_try = 0;
        static std::uint64_t k_next = 0;
        static std::uintptr_t k_level_addr = 0;
        static int k_level_mode = 0;
        static std::uint32_t k_name_off = 0;
        static std::uint32_t k_race_off = 0;
        static int k_hp_hits = 0;
        static std::uintptr_t k_fb_addr = 0;
        static std::uintptr_t k_semi_addr = 0;
        static int k_hpfix_try = 0;
        static std::uint64_t k_hpfix_next = 0;
        static int k_hp_seen = 0;
        static long k_lvl_delta = 0;
        static bool k_delta_done = false;
        const bool k_m7_busy = (k_lvl_delta != 0 && !k_delta_done);
        static std::uintptr_t k_fpos = 0x10000;
        static std::uintptr_t k_fb_fast = 0;
        static int k_diff_phase = 0;
        static std::uint32_t k_diff_hp = 0;
        static std::vector<std::uintptr_t> k_diff_cand;
        static int k_diff_survivors = 0;
        static std::uint64_t k_diff_next = 0;
        static int k_sp_near = 0;
        static int k_self_hp_off = -1;
        static int k_cal_try = 0;
        static int k_shape_hits = 0;
        static int k_cal_found = 0;
        static std::uintptr_t k_hlist[8] = {};
        static int k_hlist_n = 0;
        static bool k_cal_done = false;
        static std::uint64_t k_cal_next = 0;
        static int k_level_off = -1;
        static std::uint64_t k_lvl_next = 0;
        static std::uint32_t k_anchor_lvl = 31;
        static std::uint32_t k_anchor_nexp = 2288914u;
        static int k_anchor_hits = 0;
        static int k_near_hits = 0;
        static int k_level_read = 0;   // 0=dword, 1=uint64, 2=float
        static int k_encoding = 0;     // teshis: 1..4
        static bool k_cfg_loaded = false;
        static bool k_cfg_saved = false;
        static const char* kCfgPath = "C:\\GMB\\kimlik_off.txt";

        auto k_hex = [](const char* t) -> unsigned long {
            unsigned long v = 0;
            while (*t) {
                const char c = *t++;
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                if (d < 0) break;
                v = v * 16ul + static_cast<unsigned long>(d);
            }
            return v;
        };

        // Onceki acilista olculen ofsetler: varsa arama yapilmaz.
        if (!k_cfg_loaded) {
            k_cfg_loaded = true;
            HANDLE hf = CreateFileA(kCfgPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (hf != INVALID_HANDLE_VALUE) {
                char cb[256] = {};
                DWORD rd = 0;
                if (ReadFile(hf, cb, 255, &rd, nullptr) && rd > 0) {
                    const char* p1 = std::strstr(cb, "name=");
                    if (p1 != nullptr) k_name_off = static_cast<std::uint32_t>(k_hex(p1 + 5));
                    const char* p5 = std::strstr(cb, "lvldelta=");
                    if (p5 != nullptr) {
                        const char* q5 = p5 + 9;
                        bool neg = false;
                        if (*q5 == '-') { neg = true; ++q5; }
                        const unsigned long dv = k_hex(q5);
                        k_lvl_delta = neg ? -static_cast<long>(dv) : static_cast<long>(dv);
                    }
                    const char* p4 = std::strstr(cb, "nexp=");
                    if (p4 != nullptr) {
                        const unsigned long ne = k_hex(p4 + 5);
                        if (ne >= 1000ul) k_anchor_nexp = static_cast<std::uint32_t>(ne);
                    }
                    const char* p3 = std::strstr(cb, "lvlv=");
                    if (p3 != nullptr) {
                        const unsigned long lv = k_hex(p3 + 5);
                        if (lv >= 1ul && lv <= 130ul) k_anchor_lvl = static_cast<std::uint32_t>(lv);
                    }
                    const char* p2 = std::strstr(cb, "lvl=");
                    if (p2 != nullptr) {
                        const unsigned long v = k_hex(p2 + 4);
                        if (v != 0ul) k_level_off = static_cast<int>(v);
                    }
                    if (k_name_off != 0) k_cal_done = true;
                }
                CloseHandle(hf);
            }
        }
        static std::uint32_t k_probe[12] = {};
        static int k_probe_n = 0;

        auto k_name_read = [&](std::uintptr_t object, std::uint32_t off, char* out) -> bool {
            out[0] = 0;
            char buf[40] = {};
            if (reader_.ReadBytes(object + static_cast<std::uintptr_t>(off), buf, 36)) {
                std::size_t len = 0;
                while (len < 35 && buf[len] != 0) ++len;
                if (len >= 3 && len <= 24) {
                    const unsigned char first = static_cast<unsigned char>(buf[0]);
                    int letters = 0;
                    bool ok = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') ||
                              first >= 0xC0;
                    for (std::size_t i = 0; ok && i < len; ++i) {
                        const unsigned char ch = static_cast<unsigned char>(buf[i]);
                        if (ch < 0x20 || ch == 0x7F) ok = false;
                        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) ++letters;
                    }
                    if (ok && letters >= 2) {
                        std::memcpy(out, buf, len);
                        out[len] = 0;
                        return true;
                    }
                }
            }
            std::uint32_t pointer = 0;
            if (!reader_.Read(object + static_cast<std::uintptr_t>(off), pointer)) return false;
            if (pointer < 0x10000 || pointer >= 0x7FFE0000u) return false;
            char buf2[40] = {};
            if (!reader_.ReadBytes(static_cast<std::uintptr_t>(pointer), buf2, 36)) return false;
            std::size_t len2 = 0;
            while (len2 < 35 && buf2[len2] != 0) ++len2;
            if (len2 < 3 || len2 > 24) return false;
            const unsigned char f2 = static_cast<unsigned char>(buf2[0]);
            int letters2 = 0;
            bool ok2 = (f2 >= 'A' && f2 <= 'Z') || (f2 >= 'a' && f2 <= 'z') || f2 >= 0xC0;
            for (std::size_t i = 0; ok2 && i < len2; ++i) {
                const unsigned char ch = static_cast<unsigned char>(buf2[i]);
                if (ch < 0x20 || ch == 0x7F) ok2 = false;
                if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) ++letters2;
            }
            if (!ok2 || letters2 < 2) return false;
            std::memcpy(out, buf2, len2);
            out[len2] = 0;
            return true;
        };

        if (!k_m7_busy && k_name_off == 0 && !k_cal_done && position_base_ != 0 &&
            TickMs() >= k_cal_next) {
            k_cal_next = TickMs() + 4000;
            ++k_cal_try;
            if (k_cal_try > 6) k_cal_done = true;
            static const char kName[] = "C4L4NTOR";
            const std::size_t kNameLen = sizeof(kName) - 1;
            const std::uint64_t cstart = TickMs();
            std::vector<std::uint8_t> cbuf(0x10000, 0);
            std::uintptr_t cpos = 0x10000;
            int found = 0;
            while (cpos < 0x7FFE0000u && k_hlist_n < 8 && (TickMs() - cstart) < 4000) {
                MEMORY_BASIC_INFORMATION cmbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(cpos), &cmbi,
                                   sizeof(cmbi)) != sizeof(cmbi)) {
                    break;
                }
                const std::uintptr_t crb = reinterpret_cast<std::uintptr_t>(cmbi.BaseAddress);
                const std::size_t crs = static_cast<std::size_t>(cmbi.RegionSize);
                if (crs == 0) break;
                const std::uintptr_t cre = crb + crs;
                if (cre <= cpos) break;
                const bool cok = (cmbi.State == MEM_COMMIT) && ((cmbi.Protect & PAGE_GUARD) == 0) &&
                                 ((cmbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(cmbi.Protect);
                if (cok) {
                    std::uintptr_t cc = crb;
                    while (cc + 4 <= cre && k_hlist_n < 8 && (TickMs() - cstart) < 4000) {
                        if (!reader_.ReadBytes(cc, cbuf.data(), cbuf.size())) break;
                        for (std::size_t i = 0; i + kNameLen < cbuf.size(); ++i) {
                            if (cbuf[i] != static_cast<std::uint8_t>(kName[0])) continue;
                            if (std::memcmp(cbuf.data() + i, kName, kNameLen) != 0) continue;
                            const std::uintptr_t hit = cc + i;
                            ++found;
                            if (k_hlist_n < 8) {
                                bool dup = false;
                                for (int q = 0; q < k_hlist_n; ++q) {
                                    if (k_hlist[q] == hit) { dup = true; break; }
                                }
                                if (!dup) k_hlist[k_hlist_n++] = hit;
                            }
                            if (position_base_ != 0 && hit >= position_base_ &&
                                hit < position_base_ + 0x4000) {
                                k_name_off = static_cast<std::uint32_t>(hit - position_base_);
                            }
                            for (std::uint32_t poff = 0x10; poff + 4 <= 0x1400; poff += 4) {
                                std::uint32_t pv = 0;
                                if (!reader_.Read(position_base_ + static_cast<std::uintptr_t>(poff), pv)) break;
                                if (static_cast<std::uintptr_t>(pv) == hit) {
                                    k_name_off = poff;
                                    break;
                                }
                            }
                        }
                        cc += cbuf.size();
                    }
                }
                cpos = cre;
            }
            if (k_name_off != 0) k_cal_done = true;
            k_cal_found = found;

            // ISIM METNININ DIGER KOPYALARI: oyuncu durumu genelde ayni metnin yanindadir.
            // Her kopyanin +-0x800 baytinda seviye ankraji (31) ara; yaninda EXP benzeri
            // buyuk bir sayi varsa kabul et.
            for (int q = 0; q < k_hlist_n && k_level_addr == 0; ++q) {
                const std::uintptr_t h = k_hlist[q];
                if (position_base_ != 0 && h >= position_base_ && h < position_base_ + 0x4000) continue;
                for (long off = -0x800; off <= 0x800 && k_level_addr == 0; off += 4) {
                    const long long a2 = static_cast<long long>(h) + off;
                    if (a2 < 0x10000) continue;
                    std::uint32_t v = 0;
                    if (!reader_.Read(static_cast<std::uintptr_t>(a2), v)) continue;
                    if (v != k_anchor_lvl) continue;
                    bool exp_like = false;
                    for (long d = -0x40; d <= 0x40 && !exp_like; d += 4) {
                        if (d == 0) continue;
                        std::uint32_t ev = 0;
                        const long long a3 = a2 + d;
                        if (a3 < 0x10000) continue;
                        if (!reader_.Read(static_cast<std::uintptr_t>(a3), ev)) continue;
                        if (ev >= 1000u && ev <= 2000000000u) exp_like = true;
                    }
                    if (!exp_like) continue;
                    k_level_addr = static_cast<std::uintptr_t>(a2);
                    k_level_read = 0;
                    k_level_mode = 5;
                }
            }
        }

        if (k_name_off == 0 && position_base_ != 0 && frame.entities.size() >= 5) {
            std::vector<std::uintptr_t> objs;
            for (const Entity& e : frame.entities) {
                if (e.address != 0 && objs.size() < 24) objs.push_back(e.address);
            }
            int best_off = -1;
            int best_hit = 0;
            int best_distinct = 0;
            for (std::uint32_t off = 0x10; off + 4 <= 0x1400; off += 4) {
                int hit = 0;
                int distinct = 0;
                char seen[24][32] = {};
                for (std::size_t i = 0; i < objs.size(); ++i) {
                    char nm[36] = {};
                    if (!k_name_read(objs[i], off, nm)) continue;
                    ++hit;
                    bool dup = false;
                    for (int q = 0; q < distinct; ++q) {
                        if (std::strcmp(seen[q], nm) == 0) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup && distinct < 24) {
                        std::strncpy(seen[distinct], nm, 31);
                        seen[distinct][31] = 0;
                        ++distinct;
                    }
                }
                if (hit < 2 || distinct < 2) continue;
                if (hit * 10 < static_cast<int>(objs.size()) * 5) continue;
                if (hit > best_hit || (hit == best_hit && distinct > best_distinct)) {
                    best_hit = hit;
                    best_distinct = distinct;
                    best_off = static_cast<int>(off);
                }
            }
            if (best_off > 0) k_name_off = static_cast<std::uint32_t>(best_off);
        }

        if (k_name_off != 0) {
            char nm[36] = {};
            if (k_name_read(position_base_, k_name_off, nm) && nm[0] != 0) {
                player.name = std::string(nm);
                player.identity_valid = true;
            }
            for (Entity& e : frame.entities) {
                if (e.address == 0 || e.address == position_base_) continue;
                char en[36] = {};
                if (k_name_read(e.address, k_name_off, en) && en[0] != 0) {
                    e.name = std::string(en);
                }
            }
        }

        const std::uint64_t now = TickMs();

        // HIZLI YOL (ARTIMLI): "seviye - HP" farki biliniyorsa HP adresleri bulunur.
        // Her karede en fazla ~20 ms taranir; kaldigi yerden devam eder -> arayuz kilitlenmez.
        if (k_level_addr == 0 && k_level_off < 0 && k_lvl_delta != 0 && !k_delta_done &&
            player.hp_valid && player.hp > 0) {
            const std::uint32_t hp_now3 = static_cast<std::uint32_t>(player.hp);
            const std::uint64_t fstart = TickMs();
            std::vector<std::uint8_t> fbuf(0x10000, 0);
            bool done = false;
            while (k_fpos < 0x7FFE0000u) {
                if ((TickMs() - fstart) > 20) break;   // dilim doldu: sonraki karede devam
                MEMORY_BASIC_INFORMATION fmbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(k_fpos), &fmbi,
                                   sizeof(fmbi)) != sizeof(fmbi)) {
                    done = true;
                    break;
                }
                const std::uintptr_t frb = reinterpret_cast<std::uintptr_t>(fmbi.BaseAddress);
                const std::size_t frs = static_cast<std::size_t>(fmbi.RegionSize);
                if (frs == 0) { done = true; break; }
                const std::uintptr_t fre = frb + frs;
                if (fre <= k_fpos) { done = true; break; }
                const bool fok = (fmbi.State == MEM_COMMIT) && ((fmbi.Protect & PAGE_GUARD) == 0) &&
                                 ((fmbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(fmbi.Protect);
                if (fok) {
                    std::uintptr_t fc = (k_fpos > frb) ? k_fpos : frb;
                    while (fc + 4 <= fre) {
                        if ((TickMs() - fstart) > 20) break;
                        if (!reader_.ReadBytes(fc, fbuf.data(), fbuf.size())) break;
                        for (std::size_t i = 0; i + 4 <= fbuf.size(); i += 4) {
                            std::uint32_t hv = 0;
                            std::memcpy(&hv, fbuf.data() + i, 4);
                            if (hv != hp_now3) continue;
                            const long long lv_addr =
                                static_cast<long long>(fc + i) + static_cast<long long>(k_lvl_delta);
                            if (lv_addr < 0x10000) continue;
                            std::uint32_t lv = 0;
                            if (!reader_.Read(static_cast<std::uintptr_t>(lv_addr), lv)) continue;
                            if (lv < 1u || lv > 130u) continue;
                            if (lv == k_anchor_lvl) {
                                k_level_addr = static_cast<std::uintptr_t>(lv_addr);
                                k_level_read = 0;
                                k_level_mode = 7;
                                break;
                            }
                            if (k_fb_fast == 0) k_fb_fast = static_cast<std::uintptr_t>(lv_addr);
                        }
                        if (k_level_addr != 0) break;
                        fc += fbuf.size();
                        k_fpos = fc;
                    }
                    if (k_level_addr != 0) break;
                    if ((TickMs() - fstart) > 20) break;
                }
                k_fpos = fre;
                if (k_fpos >= 0x7FFE0000u) done = true;
            }
            if (k_level_addr != 0) {
                k_fpos = 0;
            } else if (done || k_fpos >= 0x7FFE0000u) {
                if (k_fb_fast != 0) {
                    k_level_addr = k_fb_fast;
                    k_level_read = 0;
                    k_level_mode = 7;
                    k_fpos = 0;
                } else {
                    k_delta_done = true;   // bulunamadi: delta yolu kapandi
                    k_fpos = 0;
                }
            }
        }

        // m7 (artimli delta taramasi) surerken agir yollar CALISMAZ -> arayuz kilitlenmez.
        // KESIN OLCUM (Cheat Engine mantigi): panel HP'si degistiginde, bellekte
        // degeri onunla BIRLIKTE degisen adresler gercek HP alanidir. Seviye o alanin
        // +-0x100 baytindadir. Hicbir alan sirasi varsayilmaz.
        if (!k_m7_busy && k_level_addr == 0 && k_level_off < 0 && player.hp_valid &&
            player.hp > 0 && now >= k_diff_next) {
            const std::uint32_t hp_now = static_cast<std::uint32_t>(player.hp);
            if (k_diff_phase == 0) {
                k_diff_cand.clear();
                const std::uint64_t dstart = TickMs();
                std::vector<std::uint8_t> dbuf(0x10000, 0);
                std::uintptr_t dpos = 0x10000;
                while (dpos < 0x7FFE0000u && k_diff_cand.size() < 40000 &&
                       (TickMs() - dstart) < 5000) {
                    MEMORY_BASIC_INFORMATION dmbi{};
                    if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(dpos), &dmbi,
                                       sizeof(dmbi)) != sizeof(dmbi)) {
                        break;
                    }
                    const std::uintptr_t drb = reinterpret_cast<std::uintptr_t>(dmbi.BaseAddress);
                    const std::size_t drs = static_cast<std::size_t>(dmbi.RegionSize);
                    if (drs == 0) break;
                    const std::uintptr_t dre = drb + drs;
                    if (dre <= dpos) break;
                    const bool dok = (dmbi.State == MEM_COMMIT) && ((dmbi.Protect & PAGE_GUARD) == 0) &&
                                     ((dmbi.Protect & PAGE_NOACCESS) == 0) &&
                                     MemoryReader::IsWritableProtection(dmbi.Protect);
                    if (dok) {
                        std::uintptr_t dc = drb;
                        while (dc + 4 <= dre && (TickMs() - dstart) < 5000) {
                            if (!reader_.ReadBytes(dc, dbuf.data(), dbuf.size())) break;
                            for (std::size_t i = 0; i + 4 <= dbuf.size(); i += 4) {
                                std::uint32_t dv = 0;
                                std::memcpy(&dv, dbuf.data() + i, 4);
                                if (dv != hp_now) continue;
                                if (k_diff_cand.size() < 40000) k_diff_cand.push_back(dc + i);
                            }
                            dc += dbuf.size();
                        }
                    }
                    dpos = dre;
                }
                k_diff_hp = hp_now;
                k_diff_phase = 1;
                k_diff_next = now + 1000;
            } else if (k_diff_phase == 1) {
                if (hp_now != k_diff_hp) {
                    // 2. gecis: adaylar arasinda yeni HP degerini tutanlar gercek alandir
                    std::size_t keep = 0;
                    for (std::size_t i = 0; i < k_diff_cand.size(); ++i) {
                        std::uint32_t cv = 0;
                        if (!reader_.Read(k_diff_cand[i], cv)) continue;
                        if (cv != hp_now) continue;
                        k_diff_cand[keep++] = k_diff_cand[i];
                    }
                    k_diff_cand.resize(keep);
                    k_diff_survivors = static_cast<int>(keep);
                    for (std::size_t i = 0; i < k_diff_cand.size() && k_level_addr == 0; ++i) {
                        const std::uintptr_t hpaddr = k_diff_cand[i];
                        for (long off = -0x100; off <= 0x100; off += 4) {
                            const long long a2 = static_cast<long long>(hpaddr) + off;
                            if (a2 < 0x10000) continue;
                            std::uint32_t lv = 0;
                            if (!reader_.Read(static_cast<std::uintptr_t>(a2), lv)) continue;
                            if (lv != k_anchor_lvl) continue;
                            k_level_addr = static_cast<std::uintptr_t>(a2);
                            k_level_read = 0;
                            k_level_mode = 6;
                            k_lvl_delta = static_cast<long>(static_cast<long long>(a2) -
                                                            static_cast<long long>(hpaddr));
                            k_cfg_saved = false;
                            break;
                        }
                    }
                    k_diff_hp = hp_now;
                    k_diff_phase = 2;
                } else {
                    k_diff_next = now + 1000;
                }
            } else {
                k_diff_next = now + 2000;
            }
        }

        // KESIN YOL (varsayimsiz): oyuncu durumu tek yapidadir -> HP ile SP yakindir.
        //   1) bellekte dword == HP (panel) bul
        //   2) +-0x200 bayt icinde dword == SP (panel) ara
        //   3) ikisinin arasindaki bolgede dword == LEVEL ankraji (31) ara
        // Alan sirasi VARSAYILMAZ; sadece "ayni yerde olmalari" kullanilir.
        if (!k_m7_busy && k_level_addr == 0 && k_level_off < 0 && k_hpfix_try < 4 &&
            now >= k_hpfix_next &&
            player.hp_valid && player.hp > 0 && player.sp_valid && player.sp > 0) {
            ++k_hpfix_try;
            k_hpfix_next = now + 6000;
            const std::uint32_t want_hp2 = static_cast<std::uint32_t>(player.hp);
            const std::uint32_t want_sp2 = static_cast<std::uint32_t>(player.sp);
            const std::uint64_t hstart = TickMs();
            std::vector<std::uint8_t> hbuf(0x10000, 0);
            std::uintptr_t hpos = 0x10000;
            int hp_seen = 0, sp_ok = 0;
            while (hpos < 0x7FFE0000u && k_level_addr == 0 && (TickMs() - hstart) < 5000) {
                MEMORY_BASIC_INFORMATION hmbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(hpos), &hmbi,
                                   sizeof(hmbi)) != sizeof(hmbi)) {
                    break;
                }
                const std::uintptr_t hrb = reinterpret_cast<std::uintptr_t>(hmbi.BaseAddress);
                const std::size_t hrs = static_cast<std::size_t>(hmbi.RegionSize);
                if (hrs == 0) break;
                const std::uintptr_t hre = hrb + hrs;
                if (hre <= hpos) break;
                const bool hok = (hmbi.State == MEM_COMMIT) && ((hmbi.Protect & PAGE_GUARD) == 0) &&
                                 ((hmbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(hmbi.Protect);
                if (hok) {
                    std::uintptr_t hc = hrb;
                    while (hc + 4 <= hre && k_level_addr == 0 && (TickMs() - hstart) < 5000) {
                        if (!reader_.ReadBytes(hc, hbuf.data(), hbuf.size())) break;
                        for (std::size_t i = 0; i + 4 <= hbuf.size(); i += 4) {
                            std::uint32_t hv = 0;
                            std::memcpy(&hv, hbuf.data() + i, 4);
                            if (hv != want_hp2) continue;
                            ++hp_seen;
                            const std::uintptr_t H = hc + i;
                            // 2) cevresinde SP ara
                            long sp_off = 0;
                            bool sp_found = false;
                            for (long off = -0x400; off <= 0x400; off += 4) {
                                if (off == 0) continue;
                                std::uint32_t sv = 0;
                                const long long a2 = static_cast<long long>(H) + off;
                                if (a2 < 0x10000) continue;
                                if (!reader_.Read(static_cast<std::uintptr_t>(a2), sv)) continue;
                                if (sv == want_sp2) {
                                    sp_found = true;
                                    sp_off = off;
                                    break;
                                }
                            }
                            if (!sp_found) continue;
                            ++sp_ok;
                            // 3) HP ile SP arasindaki bolgede (+biraz) LEVEL ankraji
                            const long lo = (sp_off < 0 ? sp_off : 0) - 0x60;
                            const long hi = (sp_off > 0 ? sp_off : 0) + 0x60;
                            for (long off = lo; off <= hi; off += 4) {
                                std::uint32_t lv2 = 0;
                                const long long a3 = static_cast<long long>(H) + off;
                                if (a3 < 0x10000) continue;
                                if (!reader_.Read(static_cast<std::uintptr_t>(a3), lv2)) continue;
                                if (lv2 != k_anchor_lvl) continue;
                                k_level_addr = static_cast<std::uintptr_t>(a3);
                                k_level_read = 0;
                                k_level_mode = 3;
                                break;
                            }
                            if (k_level_addr != 0) break;
                        }
                        hc += hbuf.size();
                    }
                }
                hpos = hre;
            }
            k_hp_seen = hp_seen;
            k_sp_near = sp_ok;
        }

        // SEVIYE: DURUM DIZISI IMZASI (oncelik sirasi)
        //  Dizi: [LEVEL][EXP][NEXT_EXP][HP][MAX_HP][SP][MAX_SP]
        //  H1: Gerekli EXP degeri bulunur (nadir 7 hane) -> -8 bayt LEVEL, -4 bayt EXP
        //  H2: LEVEL ankraji (tam) + esit HP/SP ciftleri
        //  H3: LEVEL ankraji +-5 (kapaliyken seviye atlanmissa) - en son care
        if (!k_m7_busy && k_level_off < 0 && k_level_addr == 0 && TickMs() >= k_lvl_next) {
            k_lvl_next = TickMs() + 5000;
            const std::uint32_t want_lvl = k_anchor_lvl;
            const std::uint32_t want_nexp = k_anchor_nexp;
            auto pair_ok = [](const std::uint8_t* q) -> bool {
                std::uint32_t hp1 = 0, hp2 = 0, sp1 = 0, sp2 = 0;
                std::memcpy(&hp1, q + 12, 4);
                std::memcpy(&hp2, q + 16, 4);
                std::memcpy(&sp1, q + 20, 4);
                std::memcpy(&sp2, q + 24, 4);
                if (hp1 != hp2 || hp1 < 100u || hp1 > 2000000u) return false;
                if (sp1 != sp2 || sp1 < 10u || sp1 > 1000000u) return false;
                return true;
            };

            const std::uint64_t sstart = TickMs();
            const std::uint32_t want_hp =
                (player.hp_valid && player.hp > 0) ? static_cast<std::uint32_t>(player.hp) : 0u;
            const std::uint32_t want_sp =
                (player.sp_valid && player.sp > 0) ? static_cast<std::uint32_t>(player.sp) : 0u;
            std::vector<std::uint8_t> sbuf(0x10000, 0);
            std::uintptr_t spos = 0x10000;
            int hits1 = 0, hits2 = 0, hits3 = 0;
            int best_score = -1000000;
            std::uintptr_t best_addr = 0;

            // Bir aday diziyi puanla: panel HP/SP eslesmesi en agir kanit.
            auto score_at = [&](const std::uint8_t* q, int base_score) -> int {
                std::uint32_t lv = 0, ex = 0, nx = 0, hp1 = 0, hp2 = 0, sp1 = 0, sp2 = 0;
                std::memcpy(&lv, q, 4);
                std::memcpy(&ex, q + 4, 4);
                std::memcpy(&nx, q + 8, 4);
                std::memcpy(&hp1, q + 12, 4);
                std::memcpy(&hp2, q + 16, 4);
                std::memcpy(&sp1, q + 20, 4);
                std::memcpy(&sp2, q + 24, 4);
                if (lv < 1u || lv > 130u) return -1000000;
                if (hp1 != hp2 || hp1 < 100u || hp1 > 2000000u) return -1000000;
                if (sp1 != sp2 || sp1 < 10u || sp1 > 1000000u) return -1000000;
                if (nx != 0u && nx < ex) return -1000000;
                int sc = base_score;
                if (want_hp != 0u && hp1 == want_hp) sc += 1000;
                if (want_sp != 0u && sp1 == want_sp) sc += 500;
                if (ex >= 1000u) sc += 50;
                if (nx > ex) sc += 20;
                return sc;
            };

            while (spos < 0x7FFE0000u && (TickMs() - sstart) < 5000) {
                MEMORY_BASIC_INFORMATION smbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(spos), &smbi,
                                   sizeof(smbi)) != sizeof(smbi)) {
                    break;
                }
                const std::uintptr_t srb = reinterpret_cast<std::uintptr_t>(smbi.BaseAddress);
                const std::size_t srs = static_cast<std::size_t>(smbi.RegionSize);
                if (srs == 0) break;
                const std::uintptr_t sre = srb + srs;
                if (sre <= spos) break;
                const bool sok = (smbi.State == MEM_COMMIT) && ((smbi.Protect & PAGE_GUARD) == 0) &&
                                 ((smbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(smbi.Protect);
                if (sok) {
                    std::uintptr_t sc = srb;
                    while (sc + 4 <= sre && (TickMs() - sstart) < 5000) {
                        if (!reader_.ReadBytes(sc, sbuf.data(), sbuf.size())) break;
                        for (std::size_t i = 8; i + 32 <= sbuf.size(); i += 4) {
                            std::uint32_t v = 0;
                            std::memcpy(&v, sbuf.data() + i, 4);

                            // H1: Gerekli EXP (nadir) -> dizi basi i-8
                            if (want_nexp != 0u && v == want_nexp) {
                                const int sc1 = score_at(sbuf.data() + i - 8, 400);
                                if (sc1 > -1000000) {
                                    ++hits1;
                                    const long long a_ll = static_cast<long long>(sc + i - 8);
                                    const long long b_ll = static_cast<long long>(position_base_);
                                    int sc2 = sc1;
                                    if (b_ll > 0 && a_ll >= b_ll && a_ll < b_ll + 0x20000) sc2 += 30;
                                    if (sc2 > best_score) { best_score = sc2; best_addr = sc + i - 8; }
                                }
                            }

                            if (v < 1u || v > 130u) continue;
                            const bool exact = (v == want_lvl);
                            const bool lvl_near = (v + 5u >= want_lvl && v <= want_lvl + 5u);
                            if (!exact && !lvl_near) continue;
                            const int base = exact ? 200 : 0;
                            const int sc1 = score_at(sbuf.data() + i, base);
                            if (sc1 <= -1000000) continue;
                            if (exact) ++hits2; else ++hits3;
                            const long long a_ll = static_cast<long long>(sc + i);
                            const long long b_ll = static_cast<long long>(position_base_);
                            int sc2 = sc1;
                            if (b_ll > 0 && a_ll >= b_ll && a_ll < b_ll + 0x20000) sc2 += 30;
                            if (sc2 > best_score) { best_score = sc2; best_addr = sc + i; }
                        }
                        sc += sbuf.size();
                    }
                }
                spos = sre;
            }
            // KODLAMA TARAMASI: Gerekli EXP / HP / SP degerleri farkli tiplerde olabilir.
            // Bulunan kodlamaya gore LEVEL adresi ve okuma bicimi belirlenir.
            if (k_level_addr == 0 && k_level_off < 0 && k_anchor_nexp != 0u) {
                const float want_nexp_f = static_cast<float>(k_anchor_nexp);
                const float want_hp_f = (want_hp != 0u) ? static_cast<float>(want_hp) : 0.0F;
                std::vector<std::uint8_t> ebuf(0x10000, 0);
                std::uintptr_t epos = 0x10000;
                const std::uint64_t estart = TickMs();
                while (epos < 0x7FFE0000u && k_level_addr == 0 && (TickMs() - estart) < 4000) {
                    MEMORY_BASIC_INFORMATION embi{};
                    if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(epos), &embi,
                                       sizeof(embi)) != sizeof(embi)) {
                        break;
                    }
                    const std::uintptr_t erb = reinterpret_cast<std::uintptr_t>(embi.BaseAddress);
                    const std::size_t ers = static_cast<std::size_t>(embi.RegionSize);
                    if (ers == 0) break;
                    const std::uintptr_t ere = erb + ers;
                    if (ere <= epos) break;
                    const bool eok = (embi.State == MEM_COMMIT) && ((embi.Protect & PAGE_GUARD) == 0) &&
                                     ((embi.Protect & PAGE_NOACCESS) == 0) &&
                                     MemoryReader::IsWritableProtection(embi.Protect);
                    if (eok) {
                        std::uintptr_t ec = erb;
                        while (ec + 4 <= ere && k_level_addr == 0 && (TickMs() - estart) < 4000) {
                            if (!reader_.ReadBytes(ec, ebuf.data(), ebuf.size())) break;
                            for (std::size_t i = 16; i + 16 <= ebuf.size(); i += 4) {
                                std::uint32_t u = 0;
                                float f = 0.0F;
                                std::uint64_t u64 = 0;
                                std::memcpy(&u, ebuf.data() + i, 4);
                                std::memcpy(&f, ebuf.data() + i, 4);
                                std::memcpy(&u64, ebuf.data() + i - 8, 8);

                                const bool is_nexp32 = (u == k_anchor_nexp);
                                const bool is_nexpf = (want_nexp_f > 0.0F && f == want_nexp_f);
                                const bool is_nexp64 = (u64 == static_cast<std::uint64_t>(k_anchor_nexp));
                                if (is_nexp32 || is_nexpf) {
                                    // LEVEL 8 bayt geride, ayni kodlamada
                                    std::uint32_t lu = 0;
                                    float lf = 0.0F;
                                    std::memcpy(&lu, ebuf.data() + i - 8, 4);
                                    std::memcpy(&lf, ebuf.data() + i - 8, 4);
                                    const std::uint32_t lv = is_nexp32 ? lu
                                                        : ((lf >= 1.0F && lf <= 130.0F && lf == static_cast<float>(static_cast<int>(lf)))
                                                               ? static_cast<std::uint32_t>(lf) : 0u);
                                    if (lv >= 1u && lv <= 130u) {
                                        k_level_addr = ec + i - 8;
                                        k_level_read = is_nexp32 ? 0 : 2;
                                        k_encoding = is_nexp32 ? 1 : 2;
                                    }
                                }
                                if (k_level_addr == 0 && is_nexp64) {
                                    std::uint32_t lu = 0;
                                    std::memcpy(&lu, ebuf.data() + i - 16, 4);
                                    if (lu >= 1u && lu <= 130u) {
                                        k_level_addr = ec + i - 16;
                                        k_level_read = 1;
                                        k_encoding = 3;
                                    }
                                }
                                if (k_level_addr == 0 && want_hp_f > 0.0F && f == want_hp_f) {
                                    std::uint32_t lu = 0;
                                    std::memcpy(&lu, ebuf.data() + i - 12, 4);
                                    if (lu >= 1u && lu <= 130u) {
                                        k_level_addr = ec + i - 12;
                                        k_level_read = 0;
                                        k_encoding = 4;
                                    }
                                }
                            }
                            ec += ebuf.size();
                        }
                    }
                    epos = ere;
                }
            }
            // Yedek: kodlama taramasi bos donduyse puanlamaya don (yeterli kanit sart)
            if (k_level_addr == 0 && best_addr != 0 && best_score >= 50) k_level_addr = best_addr;
            k_shape_hits = hits1;
            k_anchor_hits = hits2;
            k_near_hits = hits3;
        }

        if (!k_m7_busy && k_level_addr == 0 && k_try < 8 && now >= k_next && player.hp_valid &&
            player.hp > 0) {
            ++k_try;
            k_next = now + 6000;
            const std::uint32_t want_hp = static_cast<std::uint32_t>(player.hp);
            const float want_hp_f = static_cast<float>(player.hp);
            const std::uint64_t start = TickMs();
            std::vector<std::uint8_t> buf(0x10000, 0);
            std::uintptr_t cur = 0x10000;
            int hits = 0;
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
                            float f0 = 0.0F;
                            std::memcpy(&v0, buf.data() + i, 4);
                            std::memcpy(&f0, buf.data() + i, 4);
                            const bool is_dword = (v0 == want_hp);
                            const bool is_float = (f0 == want_hp_f);
                            if (!is_dword && !is_float) continue;
                            if (c + i < 0x20) continue;
                            // HP adayinin gerisine bak: -16 / -12 / -8 / -20
                            // ANKRAJ TAM ESLESIRSE (seviye 31) dogrudan kabul.
                            static const int kBacks[4] = {-16, -12, -8, -20};
                            std::uint32_t lvl = 0;
                            bool lvl_ok = false;
                            bool lvl_exact = false;
                            bool lvl_semi = false;
                            std::uintptr_t lvl_addr = 0;
                            for (int q = 0; q < 4; ++q) {
                                const long long a2 = static_cast<long long>(c + i) + kBacks[q];
                                if (a2 < 0x10000) continue;
                                std::uint32_t tv = 0;
                                if (!reader_.Read(static_cast<std::uintptr_t>(a2), tv)) continue;
                                if (tv == k_anchor_lvl) {
                                    lvl = tv;
                                    lvl_ok = true;
                                    lvl_exact = true;
                                    lvl_addr = static_cast<std::uintptr_t>(a2);
                                    break;
                                }
                                const bool semi = (tv + 5u >= k_anchor_lvl && tv <= k_anchor_lvl + 5u);
                                if (!lvl_ok && semi && tv >= 1u && tv <= 130u) {
                                    lvl = tv;
                                    lvl_ok = true;
                                    lvl_addr = static_cast<std::uintptr_t>(a2);
                                    lvl_semi = true;
                                }
                            }
                            if (!lvl_ok) continue;
                            if (lvl_exact) {
                                ++hits;
                                k_level_addr = lvl_addr;
                                k_level_read = 0;
                                k_level_mode = is_dword ? 1 : 2;
                                break;   // kesin eslesme: aramayi bitir
                            }
                            std::uint32_t mhp = 0;
                            float mhp_f = 0.0F;
                            if (!reader_.Read(c + i + 4, mhp)) continue;
                            std::memcpy(&mhp_f, &mhp, 4);
                            const bool max_ok = is_dword ? (mhp >= want_hp && mhp <= want_hp * 200u)
                                                         : (mhp_f >= want_hp_f &&
                                                            mhp_f <= want_hp_f * 200.0F);
                            ++hits;
                            const long long k_base_ll = static_cast<long long>(position_base_);
                            const long long k_a_ll = static_cast<long long>(c + i);
                            const bool k_self_hit = (k_base_ll > 0 && k_a_ll >= k_base_ll &&
                                                     k_a_ll < k_base_ll + 0x4000);
                            if (k_self_hit) k_self_hp_off = static_cast<int>(k_a_ll - k_base_ll);
                            if (hits <= 2) {
                                const long long base_ll = k_base_ll;
                                const long long a_ll = k_a_ll;
                                for (int q = 0; q < 6 && k_probe_n < 12; ++q) {
                                    static const int kRel[6] = {-16, -12, -8, -4, 4, 8};
                                    std::uint32_t pv = 0;
                                    if (reader_.Read(static_cast<std::uintptr_t>(a_ll + kRel[q]), pv)) {
                                        k_probe[k_probe_n++] = pv;
                                    }
                                }
                            }
                            if (!max_ok && !k_self_hit) continue;
                            if (lvl_semi) {
                                if (k_semi_addr == 0) k_semi_addr = lvl_addr;
                            } else if (k_fb_addr == 0) {
                                k_fb_addr = lvl_addr;   // en zayif yedek
                            }
                        }
                        c += buf.size();
                    }
                }
                cur = re;
            }
            if (k_level_addr == 0 && k_semi_addr != 0) {
                k_level_addr = k_semi_addr;
                k_level_read = 0;
            }
            if (k_level_addr == 0 && k_fb_addr != 0) {
                k_level_addr = k_fb_addr;
                k_level_read = 0;
            }
            k_hp_hits = hits;
        }

        if (k_race_off == 0 && position_base_ != 0 && frame.entities.size() >= 8) {
            std::vector<std::uint8_t> pbuf(0x1400, 0);
            if (reader_.ReadBytes(position_base_, pbuf.data(), pbuf.size())) {
                int best = -1;
                int best_score = -1000000;
                const int total = static_cast<int>(frame.entities.size());
                for (std::uint32_t off = 0x10; off + 4 <= 0x1400; off += 4) {
                    std::uint32_t pv = 0;
                    std::memcpy(&pv, pbuf.data() + off, 4);
                    if (pv > 8) continue;
                    int big = 0;
                    std::uint32_t distinct[24] = {};
                    int distinct_count = 0;
                    bool read_ok = true;
                    for (const Entity& e : frame.entities) {
                        std::uint32_t ev = 0;
                        if (e.address == 0 ||
                            !reader_.Read(e.address + static_cast<std::uintptr_t>(off), ev)) {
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
                        }
                    }
                    if (!read_ok) continue;
                    if (big * 2 < total) continue;
                    if (distinct_count < 2) continue;
                    const int score = big * 4 - distinct_count * 3;
                    if (score > best_score) {
                        best_score = score;
                        best = static_cast<int>(off);
                    }
                }
                if (best >= 0) k_race_off = static_cast<std::uint32_t>(best);
            }
        }

        if (k_level_off >= 0) {
            std::uint32_t lv = 0;
            if (reader_.Read(position_base_ + static_cast<std::uintptr_t>(k_level_off), lv) &&
                lv >= 1 && lv <= 130) {
                player.level = lv;
            }
        } else if (k_level_addr != 0) {
            std::uint32_t lv = 0;
            if (k_level_read == 2) {
                float lf = 0.0F;
                if (reader_.Read(k_level_addr, lf) && lf >= 1.0F && lf <= 130.0F) {
                    lv = static_cast<std::uint32_t>(lf);
                }
            } else if (k_level_read == 1) {
                std::uint64_t l64 = 0;
                if (reader_.Read(k_level_addr, l64) && l64 >= 1 && l64 <= 130) {
                    lv = static_cast<std::uint32_t>(l64);
                }
            } else if (reader_.Read(k_level_addr, lv) && lv >= 1 && lv <= 130) {
                // dword
            }
            if (lv >= 1 && lv <= 130) player.level = lv;
        }
        if (k_race_off != 0) {
            std::uint32_t race = 0;
            if (reader_.Read(position_base_ + static_cast<std::uintptr_t>(k_race_off), race) &&
                race <= 8) {
                static const char* kJobs[5] = {"Savasci", "Ninja", "Sura", "Saman", "Lycan"};
                player.job = (race == 8) ? kJobs[4] : kJobs[race % 4];
            }
        }

        if (false) {
            char probe[128] = {};
            int used = 0;
            if (k_name_off != 0) {
                used = std::snprintf(probe, sizeof(probe), "%s ", player.name.c_str());
            }
            if (k_self_hp_off >= 0) {
                used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                      "N%X L%X h%d R%X P%X", k_name_off,
                                      static_cast<unsigned int>(k_level_addr), k_hp_hits,
                                      k_race_off, static_cast<unsigned int>(k_self_hp_off));
                used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                      " V%X", static_cast<unsigned int>(k_level_off));
                used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                      " S%d/%d/%d E%d H%d/%d", k_shape_hits, k_anchor_hits, k_near_hits,
                                      k_encoding, k_hp_seen, k_sp_near);
            used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                  " C%d/%d", k_hlist_n, k_cal_found);
            } else {
                used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                      "N%X L%X h%d R%X", k_name_off,
                                      static_cast<unsigned int>(k_level_addr), k_hp_hits,
                                      k_race_off);
            }
            for (int q = 0; q < k_probe_n && used < 96; ++q) {
                used += std::snprintf(probe + used, sizeof(probe) - static_cast<std::size_t>(used),
                                      " %u", k_probe[q] < 100000u ? k_probe[q] : 0u);
            }
            player.name = std::string(probe);
        }

        if (player.level >= 1 && player.level != k_anchor_lvl) {
            k_anchor_lvl = player.level;
            // yeni Gerekli EXP degerini de ankraj yap (level atlayinca degisir)
            std::uint32_t nexp = 0;
            const std::uintptr_t lvl_addr = (k_level_off >= 0)
                ? position_base_ + static_cast<std::uintptr_t>(k_level_off)
                : k_level_addr;
            if (lvl_addr != 0 && reader_.Read(lvl_addr + 8, nexp) && nexp >= 1000u &&
                nexp <= 2000000000u) {
                k_anchor_nexp = nexp;
            }
            k_cfg_saved = false;
        }
        if (!k_cfg_saved && (k_name_off != 0 || k_level_off >= 0 || k_lvl_delta != 0)) {
            k_cfg_saved = true;
            HANDLE hw = CreateFileA(kCfgPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            if (hw != INVALID_HANDLE_VALUE) {
                char cb[128] = {};
                const int n = std::snprintf(cb, sizeof(cb), "name=%X\nlvl=%X\nlvlv=%X\nnexp=%X\nlvldelta=%s%lX\n", k_name_off,
                                            static_cast<unsigned int>(k_level_off < 0 ? 0 : k_level_off),
                                            k_anchor_lvl, k_anchor_nexp,
                                            (k_lvl_delta < 0 ? "-" : ""),
                                            static_cast<unsigned long>(k_lvl_delta < 0 ? -k_lvl_delta : k_lvl_delta));
                DWORD wr = 0;
                if (n > 0) WriteFile(hw, cb, static_cast<DWORD>(n), &wr, nullptr);
                CloseHandle(hw);
            }
        }

        {
            char status[160] = {};
            std::snprintf(status, sizeof(status), " | N:0x%X L:0x%X(m%d,h%d) R:0x%X hp:%d",
                          k_name_off, static_cast<unsigned int>(k_level_addr), k_level_mode,
                          k_hp_hits, k_race_off, player.hp);
            char extra[96] = {};
            std::snprintf(extra, sizeof(extra), " | D%d:%d/%d L%X h%d R%X",
                          k_diff_phase, k_diff_survivors, static_cast<int>(k_diff_cand.size()),
                          static_cast<unsigned int>(k_level_addr), k_hp_hits, k_race_off);
            frame.connection_text = std::string("Bagli") + status + extra;
        }
    }
