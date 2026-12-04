    // GMB_ENTITY_NAME_V1
    // Varlik nesnelerinde ISIM ve TUR alanlarini OLCEREK bulur (varsayim yok).
    // Dogrulama: oyuncunun kendi nesnesinde ayni ofsette frame.player.name cikmali.
    // Cikti: C:\GMB\alan_testi.txt ve C:\GMB\isim_onizleme.txt
    {
        static int v1_done = 0;
        static int v1_try = 0;
        static std::uint64_t v1_next = 0;
        if (v1_done == 0 && v1_try < 6 && frame.player.position_valid &&
            module_.base != 0 && TickMs() >= v1_next) {
            ++v1_try;
            const std::uint64_t v1_t0 = TickMs();
            v1_next = v1_t0 + 8000;

            const std::uint32_t v1_vt = 0x60A348u;
            const std::uint32_t v1_pvt = 0x5FCDB0u;
            const std::uintptr_t v1_end = 0x7FFF0000u;
            const std::size_t v1_objsz = 0x600;
            HANDLE v1_h = reader_.Handle();

            std::vector<std::uintptr_t> v1_obj;
            std::vector<std::uintptr_t> v1_ply;
            std::vector<std::uint8_t> v1_chunk(0x10040, 0);
            std::vector<std::uint8_t> v1_one(0x40, 0);

            std::size_t v1_scanned = 0;
            const std::size_t v1_budget = 3000ull * 1024ull * 1024ull;
            std::uintptr_t v1_a = 0x10000;

            while (v1_a < v1_end && v1_obj.size() < 400 && v1_scanned < v1_budget &&
                   (TickMs() - v1_t0) < 9000) {
                MEMORY_BASIC_INFORMATION v1_mbi{};
                if (VirtualQueryEx(v1_h, reinterpret_cast<LPCVOID>(v1_a), &v1_mbi,
                                   sizeof(v1_mbi)) != sizeof(v1_mbi)) {
                    break;
                }
                const std::uintptr_t v1_rb = reinterpret_cast<std::uintptr_t>(v1_mbi.BaseAddress);
                const std::size_t v1_rs = static_cast<std::size_t>(v1_mbi.RegionSize);
                if (v1_rs == 0) break;
                const std::uintptr_t v1_re = v1_rb + v1_rs;
                if (v1_re <= v1_a) break;
                const bool v1_ok = (v1_mbi.State == MEM_COMMIT) &&
                                   ((v1_mbi.Protect & PAGE_GUARD) == 0) &&
                                   ((v1_mbi.Protect & PAGE_NOACCESS) == 0) &&
                                   MemoryReader::IsWritableProtection(v1_mbi.Protect);
                if (v1_ok) {
                    std::uintptr_t v1_c = v1_rb;
                    while (v1_c + 4 <= v1_re && v1_obj.size() < 400 &&
                           v1_scanned < v1_budget && (TickMs() - v1_t0) < 9000) {
                        std::size_t v1_n = 0;
                        if (!ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1_c),
                                               v1_chunk.data(), 0x10000, &v1_n) ||
                            v1_n < 4) {
                            break;
                        }
                        v1_scanned += v1_n;
                        for (std::size_t v1_i = 0; v1_i + 4 <= v1_n; v1_i += 4) {
                            const std::uint32_t v1_w =
                                static_cast<std::uint32_t>(v1_chunk[v1_i]) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 1]) << 8) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 2]) << 16) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 3]) << 24);
                            if (v1_w == v1_vt) {
                                v1_obj.push_back(v1_c + v1_i);
                                if (v1_obj.size() >= 400) break;
                            } else if (v1_w == v1_pvt && v1_ply.size() < 8) {
                                v1_ply.push_back(v1_c + v1_i);
                            }
                        }
                        v1_c += v1_n;
                    }
                }
                v1_a = v1_re;
            }

            auto v1_u32 = [](const std::uint8_t* v1_p) -> std::uint32_t {
                return static_cast<std::uint32_t>(v1_p[0]) |
                       (static_cast<std::uint32_t>(v1_p[1]) << 8) |
                       (static_cast<std::uint32_t>(v1_p[2]) << 16) |
                       (static_cast<std::uint32_t>(v1_p[3]) << 24);
            };

            auto v1_f32 = [](std::uint32_t v1_u) -> float {
                union { std::uint32_t u; float f; } v1_cv;
                v1_cv.u = v1_u;
                return v1_cv.f;
            };

            auto v1_sqrt = [](float v1_x) -> float {
                if (v1_x <= 0.0F) return 0.0F;
                float v1_g = v1_x > 1.0F ? v1_x : 1.0F;
                for (int v1_i = 0; v1_i < 24; ++v1_i) v1_g = 0.5F * (v1_g + v1_x / v1_g);
                return v1_g;
            };

            auto v1_chk = [](const std::uint8_t* v1_b, std::size_t v1_cap,
                             char* v1_out) -> bool {
                std::size_t v1_l = 0;
                while (v1_l < v1_cap && v1_b[v1_l] != 0) {
                    const std::uint8_t v1_c = v1_b[v1_l];
                    if (v1_c < 0x20 || v1_c == 0x7F) return false;
                    ++v1_l;
                }
                if (v1_l < 3 || v1_l > 28) return false;
                const std::uint8_t v1_f = v1_b[0];
                const bool v1_al = (v1_f >= 'A' && v1_f <= 'Z') ||
                                   (v1_f >= 'a' && v1_f <= 'z') || v1_f >= 0xC0;
                if (!v1_al) return false;
                int v1_let = 0;
                int v1_dig = 0;
                for (std::size_t v1_k = 0; v1_k < v1_l; ++v1_k) {
                    const std::uint8_t v1_c = v1_b[v1_k];
                    if ((v1_c >= 'A' && v1_c <= 'Z') || (v1_c >= 'a' && v1_c <= 'z')) {
                        ++v1_let;
                    }
                    if (v1_c >= '0' && v1_c <= '9') ++v1_dig;
                }
                if (v1_let < 2 || v1_dig > 2) return false;
                if (v1_l >= 10 && v1_b[0] == 'K' && v1_b[1] == 'a' && v1_b[2] == 'r' &&
                    v1_b[3] == 'a' && v1_b[4] == 'k' && v1_b[5] == 't' && v1_b[6] == 'e' &&
                    v1_b[7] == 'r' && v1_b[8] == ' ') {
                    return false;
                }
                for (std::size_t v1_k = 0; v1_k < v1_l; ++v1_k) {
                    v1_out[v1_k] = static_cast<char>(v1_b[v1_k]);
                }
                v1_out[v1_l] = 0;
                return true;
            };

            std::vector<std::uint8_t> v1_all;
            std::vector<std::uintptr_t> v1_kept;
            for (std::size_t v1_o = 0; v1_o < v1_obj.size(); ++v1_o) {
                std::vector<std::uint8_t> v1_ob(v1_objsz, 0);
                std::size_t v1_got = 0;
                if (!ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1_obj[v1_o]),
                                       v1_ob.data(), v1_objsz, &v1_got) ||
                    v1_got < v1_objsz) {
                    continue;
                }
                v1_all.insert(v1_all.end(), v1_ob.begin(), v1_ob.end());
                v1_kept.push_back(v1_obj[v1_o]);
            }
            const std::size_t v1_n = v1_kept.size();

            std::vector<std::uint8_t> v1_pall;
            std::vector<std::uintptr_t> v1_pkept;
            for (std::size_t v1_o = 0; v1_o < v1_ply.size(); ++v1_o) {
                std::vector<std::uint8_t> v1_ob(v1_objsz, 0);
                std::size_t v1_got = 0;
                if (!ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1_ply[v1_o]),
                                       v1_ob.data(), v1_objsz, &v1_got) ||
                    v1_got < v1_objsz) {
                    continue;
                }
                v1_pall.insert(v1_pall.end(), v1_ob.begin(), v1_ob.end());
                v1_pkept.push_back(v1_ply[v1_o]);
            }

            const std::size_t v1_noff = (v1_objsz / 4) + 1;

            auto v1_res = [&](const std::uint8_t* v1_b, std::size_t v1_off,
                              char* v1_out) -> bool {
                v1_out[0] = 0;
                if (v1_chk(v1_b + v1_off, v1_objsz - v1_off, v1_out)) return true;
                const std::uint32_t v1_pv = v1_u32(v1_b + v1_off);
                if (v1_pv < 0x10000u || v1_pv >= 0x7FFF0000u) return false;
                std::size_t v1_g2 = 0;
                if (!ReadProcessMemory(v1_h,
                        reinterpret_cast<LPCVOID>(static_cast<std::uintptr_t>(v1_pv)),
                        v1_one.data(), 0x40, &v1_g2) || v1_g2 < 8) {
                    return false;
                }
                return v1_chk(v1_one.data(), 0x30, v1_out);
            };

            std::vector<std::uint32_t> v1_hits(v1_noff, 0);
            std::vector<std::uint32_t> v1_uniq(v1_noff, 0);
            std::vector<std::int32_t> v1_slots(v1_noff * 4, -1);
            std::vector<std::uint8_t> v1_pm(v1_noff, 0);
            std::vector<std::string> v1_names;
            char v1_tmp[64];

            for (std::size_t v1_o = 0; v1_o < v1_n; ++v1_o) {
                const std::uint8_t* v1_p = v1_all.data() + v1_o * v1_objsz;
                for (std::size_t v1_k = 0; v1_k < v1_noff; ++v1_k) {
                    if (!v1_res(v1_p, v1_k * 4, v1_tmp)) continue;
                    ++v1_hits[v1_k];
                    const std::string v1_s(v1_tmp);
                    bool v1_seen = false;
                    std::int32_t v1_free = -1;
                    for (int v1_q = 0; v1_q < 4; ++v1_q) {
                        const std::int32_t v1_si = v1_slots[v1_k * 4 + v1_q];
                        if (v1_si < 0) {
                            if (v1_free < 0) v1_free = v1_q;
                        } else if (v1_names[static_cast<std::size_t>(v1_si)] == v1_s) {
                            v1_seen = true;
                        }
                    }
                    if (!v1_seen) {
                        if (v1_free >= 0 && v1_uniq[v1_k] < 99) {
                            v1_slots[v1_k * 4 + v1_free] =
                                static_cast<std::int32_t>(v1_names.size());
                            v1_names.push_back(v1_s);
                        }
                        if (v1_uniq[v1_k] < 99) ++v1_uniq[v1_k];
                    }
                }
            }

            if (v1_pkept.size() > 0 && frame.player.name.size() >= 3) {
                for (std::size_t v1_o = 0; v1_o < v1_pkept.size(); ++v1_o) {
                    const std::uint8_t* v1_p = v1_pall.data() + v1_o * v1_objsz;
                    for (std::size_t v1_k = 0; v1_k < v1_noff; ++v1_k) {
                        if (!v1_res(v1_p, v1_k * 4, v1_tmp)) continue;
                        if (frame.player.name == std::string(v1_tmp)) v1_pm[v1_k] = 1;
                    }
                }
            }

            std::size_t v1_best = 0;
            int v1_bestscore = -1;
            std::uint32_t v1_besthits = 0;
            for (std::size_t v1_k = 0; v1_k < v1_noff; ++v1_k) {
                if (v1_hits[v1_k] < 4) continue;
                int v1_sc = static_cast<int>(v1_hits[v1_k] / 4);
                if (v1_pm[v1_k]) v1_sc += 1000;
                if (v1_uniq[v1_k] >= 2) v1_sc += 100;
                if (v1_uniq[v1_k] > 39) v1_sc -= 500;
                if (v1_sc > v1_bestscore) {
                    v1_bestscore = v1_sc;
                    v1_best = v1_k;
                    v1_besthits = v1_hits[v1_k];
                }
            }
            if (v1_besthits < 4) v1_best = 0;

            std::FILE* v1_fp = std::fopen("C:\\GMB\\alan_testi.txt", "w");
            if (v1_fp) {
                std::fprintf(v1_fp, "OBJ n=%u playerobj=%u tarandi=%.1fMB sure=%llums vt=0x%X\n",
                             static_cast<unsigned>(v1_n),
                             static_cast<unsigned>(v1_pkept.size()),
                             static_cast<double>(v1_scanned) / 1048576.0,
                             static_cast<unsigned long long>(TickMs() - v1_t0), v1_vt);
                std::fprintf(v1_fp, "EN IYI 0x%03X hits=%u uniq=%u playerdogrula=%u\n",
                             static_cast<unsigned>(v1_best * 4), v1_besthits,
                             v1_uniq[v1_best], static_cast<unsigned>(v1_pm[v1_best]));
                std::fprintf(v1_fp, "ISIM adaylari (off hits uniq pm ornek)\n");
                int v1_printed = 0;
                for (std::size_t v1_k = 0; v1_k < v1_noff && v1_printed < 6; ++v1_k) {
                    if (v1_hits[v1_k] < 4) continue;
                    std::fprintf(v1_fp, "  0x%03X %u %u %u ", static_cast<unsigned>(v1_k * 4),
                                 v1_hits[v1_k], v1_uniq[v1_k],
                                 static_cast<unsigned>(v1_pm[v1_k]));
                    for (int v1_q = 0; v1_q < 4; ++v1_q) {
                        const std::int32_t v1_si = v1_slots[v1_k * 4 + v1_q];
                        if (v1_si >= 0) {
                            std::fprintf(v1_fp, "%s|",
                                v1_names[static_cast<std::size_t>(v1_si)].c_str());
                        }
                    }
                    std::fprintf(v1_fp, "\n");
                    ++v1_printed;
                }
                std::fprintf(v1_fp, "TUR adaylari (off uniq degerler)\n");
                int v1_tp = 0;
                for (std::size_t v1_k = 1; v1_k < v1_noff && v1_tp < 8; ++v1_k) {
                    std::uint32_t v1_d[10];
                    int v1_nd = 0;
                    bool v1_okall = true;
                    for (std::size_t v1_o = 0; v1_o < v1_n && v1_okall; ++v1_o) {
                        const std::uint32_t v1_v =
                            v1_u32(v1_all.data() + v1_o * v1_objsz + v1_k * 4);
                        if (v1_v > 0xFFFFu) { v1_okall = false; break; }
                        bool v1_found = false;
                        for (int v1_q = 0; v1_q < v1_nd; ++v1_q) {
                            if (v1_d[v1_q] == v1_v) { v1_found = true; break; }
                        }
                        if (!v1_found) {
                            if (v1_nd >= 10) { v1_okall = false; break; }
                            v1_d[v1_nd] = v1_v;
                            ++v1_nd;
                        }
                    }
                    if (!v1_okall || v1_nd < 2 || v1_nd > 10) continue;
                    std::fprintf(v1_fp, "  0x%03X %d ", static_cast<unsigned>(v1_k * 4), v1_nd);
                    for (int v1_q = 0; v1_q < v1_nd; ++v1_q) {
                        std::fprintf(v1_fp, "%u,", v1_d[v1_q]);
                    }
                    std::fprintf(v1_fp, "\n");
                    ++v1_tp;
                }
                std::fflush(v1_fp);
                std::fclose(v1_fp);
            }

            if (v1_n >= 8 && v1_besthits >= 4) {
                std::FILE* v1_pv2 = std::fopen("C:\\GMB\\isim_onizleme.txt", "w");
                if (v1_pv2) {
                    std::fprintf(v1_pv2, "ISIM OFSETI 0x%03X hits=%u uniq=%u playerdogrula=%u\n",
                                 static_cast<unsigned>(v1_best * 4), v1_besthits,
                                 v1_uniq[v1_best], static_cast<unsigned>(v1_pm[v1_best]));
                    std::vector<float> v1_dst;
                    std::vector<std::string> v1_txt;
                    for (std::size_t v1_o = 0; v1_o < v1_n; ++v1_o) {
                        const std::uint8_t* v1_p = v1_all.data() + v1_o * v1_objsz;
                        char v1_nm[64];
                        if (!v1_res(v1_p, v1_best * 4, v1_nm)) continue;
                        const float v1_x = v1_f32(v1_u32(v1_p + 0x04));
                        const float v1_y = v1_f32(v1_u32(v1_p + 0x08));
                        const float v1_dx = v1_x - frame.player.x;
                        const float v1_dy = v1_y - frame.player.y;
                        char v1_line[160];
                        std::snprintf(v1_line, sizeof(v1_line), "%-22s x=%.0f y=%.0f", v1_nm,
                                      static_cast<double>(v1_x), static_cast<double>(v1_y));
                        v1_dst.push_back(v1_sqrt(v1_dx * v1_dx + v1_dy * v1_dy));
                        v1_txt.push_back(std::string(v1_line));
                    }
                    for (std::size_t v1_i = 0; v1_i < v1_dst.size() && v1_i < 40; ++v1_i) {
                        std::size_t v1_m = v1_i;
                        for (std::size_t v1_j = v1_i + 1; v1_j < v1_dst.size(); ++v1_j) {
                            if (v1_dst[v1_j] < v1_dst[v1_m]) v1_m = v1_j;
                        }
                        if (v1_m != v1_i) {
                            const float v1_td = v1_dst[v1_i];
                            v1_dst[v1_i] = v1_dst[v1_m];
                            v1_dst[v1_m] = v1_td;
                            const std::string v1_ts = v1_txt[v1_i];
                            v1_txt[v1_i] = v1_txt[v1_m];
                            v1_txt[v1_m] = v1_ts;
                        }
                        std::fprintf(v1_pv2, "%3d d=%.0f %s\n", static_cast<int>(v1_i + 1),
                                     static_cast<double>(v1_dst[v1_i]), v1_txt[v1_i].c_str());
                    }
                    std::fflush(v1_pv2);
                    std::fclose(v1_pv2);
                }
                v1_done = 1;
            }
        }
    }
