    // GMB_OYUNCU_ALAN_V1
    // Oyuncu nesnesini (vtable 0x5FCDB0) bulur, isimle dogrular ve alanlarini OLCER:
    //   - konum: 8 saniye boyunca 60 kez ornek alir; gercek konum her ornekte degisir,
    //     "hedef konum" ise adim adim atlar (degisim az, delta buyuk).
    //   - isim: frame.player.name nesnede bulunur.
    //   - seviye / sinif: 1..120 ve 0..12 arasi ayrik deger alan alanlar.
    // Cikti: C:\GMB\oyuncu_alani.txt
    {
        static int v1_phase = 0;
        static int v1_try = 0;
        static std::uint64_t v1_next = 0;
        static std::uintptr_t v1_obj = 0;
        static int v1_smp = 0;
        static std::uint64_t v1_t0 = 0;
        static std::uint32_t v1_nam = 0;
        static std::uint32_t v1_namptr = 0;

        const std::size_t v1_objsz = 0x600;
        const int v1_maxsmp = 60;
        const int v1_noff = 0x180;

        struct V1St {
            std::uint32_t chg;
            std::uint32_t dir;
            std::uint32_t bad;
            float sum;
            float mxd;
            float vmin;
            float vmax;
            float last;
            float first;
        };
        static V1St v1_st[0x180];
        static float v1_hist[3][0x180];

        HANDLE v1_h = reader_.Handle();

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
        auto v1_fin = [](float v1_f) -> bool {
            return v1_f == v1_f && v1_f < 1.0e7F && v1_f > -1.0e7F;
        };
        std::vector<std::uint8_t> v1_buf(v1_objsz, 0);
        std::vector<std::uint8_t> v1_one(0x40, 0);

        if (v1_phase == 0 && v1_try < 5 && frame.player.position_valid &&
            module_.base != 0 && TickMs() >= v1_next) {
            ++v1_try;
            v1_next = TickMs() + 8000;
            const std::uint64_t v1_s0 = TickMs();
            const std::uint32_t v1_pvt = 0x5FCDB0u;
            const bool v1_want = frame.player.name.size() >= 3;
            std::vector<std::uint8_t> v1_chunk(0x10040, 0);
            std::uintptr_t v1_a = 0x10000;
            const std::uintptr_t v1_end = 0x7FFF0000u;
            std::size_t v1_scan = 0;

            while (v1_a < v1_end && v1_obj == 0 && v1_scan < 3000ull * 1024ull * 1024ull &&
                   (TickMs() - v1_s0) < 9000) {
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
                const bool v1_okp = (v1_mbi.State == MEM_COMMIT) &&
                                    ((v1_mbi.Protect & PAGE_GUARD) == 0) &&
                                    ((v1_mbi.Protect & PAGE_NOACCESS) == 0) &&
                                    MemoryReader::IsWritableProtection(v1_mbi.Protect);
                if (v1_okp) {
                    std::uintptr_t v1_c = v1_rb;
                    while (v1_c + 4 <= v1_re && v1_obj == 0 &&
                           (TickMs() - v1_s0) < 9000) {
                        std::size_t v1_n = 0;
                        if (!ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1_c),
                                               v1_chunk.data(), 0x10000, &v1_n) || v1_n < 4) {
                            break;
                        }
                        v1_scan += v1_n;
                        for (std::size_t v1_i = 0; v1_i + 4 <= v1_n; v1_i += 4) {
                            const std::uint32_t v1_w =
                                static_cast<std::uint32_t>(v1_chunk[v1_i]) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 1]) << 8) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 2]) << 16) |
                                (static_cast<std::uint32_t>(v1_chunk[v1_i + 3]) << 24);
                            if (v1_w != v1_pvt) continue;
                            const std::uintptr_t v1_cand = v1_c + v1_i;
                            std::size_t v1_g = 0;
                            std::vector<std::uint8_t> v1_ob(v1_objsz, 0);
                            if (!ReadProcessMemory(v1_h,
                                    reinterpret_cast<LPCVOID>(v1_cand),
                                    v1_ob.data(), v1_objsz, &v1_g) || v1_g < v1_objsz) {
                                continue;
                            }
                            bool v1_nf = false;
                            std::uint32_t v1_noff2 = 0;
                            std::uint32_t v1_nptr = 0;
                            if (frame.player.name.size() >= 3) {
                                for (int v1_k = 0; v1_k < 0x180 && !v1_nf; ++v1_k) {
                                    const std::uint8_t* v1_p = v1_ob.data() + v1_k * 4;
                                    std::size_t v1_l = 0;
                                    while (v1_l < 40 && v1_p[v1_l] != 0 &&
                                           v1_p[v1_l] >= 0x20) {
                                        ++v1_l;
                                    }
                                    if (v1_l == frame.player.name.size() &&
                                        v1_p[0] == static_cast<std::uint8_t>(frame.player.name[0])) {
                                        bool v1_eq = true;
                                        for (std::size_t v1_q = 0; v1_q < v1_l; ++v1_q) {
                                            if (v1_p[v1_q] !=
                                                static_cast<std::uint8_t>(frame.player.name[v1_q])) {
                                                v1_eq = false;
                                                break;
                                            }
                                        }
                                        if (v1_eq) {
                                            v1_nf = true;
                                            v1_noff2 = static_cast<std::uint32_t>(v1_k * 4);
                                        }
                                    }
                                    if (v1_nf) break;
                                    const std::uint32_t v1_pv = v1_u32(v1_p);
                                    if (v1_pv < 0x10000u || v1_pv >= 0x7FFF0000u) continue;
                                    std::size_t v1_g2 = 0;
                                    if (!ReadProcessMemory(v1_h,
                                            reinterpret_cast<LPCVOID>(
                                                static_cast<std::uintptr_t>(v1_pv)),
                                            v1_one.data(), 0x40, &v1_g2) || v1_g2 < 8) {
                                        continue;
                                    }
                                    std::size_t v1_l2 = 0;
                                    while (v1_l2 < 32 && v1_one[v1_l2] != 0 &&
                                           v1_one[v1_l2] >= 0x20) {
                                        ++v1_l2;
                                    }
                                    if (v1_l2 == frame.player.name.size() &&
                                        v1_one[0] == static_cast<std::uint8_t>(frame.player.name[0])) {
                                        bool v1_eq2 = true;
                                        for (std::size_t v1_q = 0; v1_q < v1_l2; ++v1_q) {
                                            if (v1_one[v1_q] !=
                                                static_cast<std::uint8_t>(frame.player.name[v1_q])) {
                                                v1_eq2 = false;
                                                break;
                                            }
                                        }
                                        if (v1_eq2) {
                                            v1_nf = true;
                                            v1_noff2 = static_cast<std::uint32_t>(v1_k * 4);
                                            v1_nptr = v1_pv;
                                        }
                                    }
                                }
                            }
                            if (!v1_want || v1_nf) {
                                v1_obj = v1_cand;
                                v1_nam = v1_noff2;
                                v1_namptr = v1_nptr;
                                break;
                            }
                        }
                        v1_c += v1_n;
                    }
                }
                v1_a = v1_re;
            }

            if (v1_obj != 0) {
                v1_phase = 1;
                v1_smp = 0;
                v1_t0 = TickMs() + 3000;
                for (int v1_k = 0; v1_k < v1_noff; ++v1_k) {
                    v1_st[v1_k].chg = 0;
                    v1_st[v1_k].dir = 0;
                    v1_st[v1_k].bad = 0;
                    v1_st[v1_k].sum = 0.0F;
                    v1_st[v1_k].mxd = 0.0F;
                    v1_st[v1_k].vmin = 1.0e7F;
                    v1_st[v1_k].vmax = -1.0e7F;
                    v1_st[v1_k].last = 0.0F;
                    v1_st[v1_k].first = 0.0F;
                    for (int v1_c2 = 0; v1_c2 < 3; ++v1_c2) v1_hist[v1_c2][v1_k] = 0.0F;
                }
            }
        } else if (v1_phase == 1 && v1_obj != 0) {
            if (TickMs() >= v1_t0) {
                std::size_t v1_g = 0;
                if (ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1_obj),
                                      v1_buf.data(), v1_objsz, &v1_g) && v1_g >= v1_objsz) {
                    for (int v1_k = 0; v1_k < v1_noff; ++v1_k) {
                        const float v1_v = v1_f32(v1_u32(v1_buf.data() + v1_k * 4));
                        V1St& v1_s = v1_st[v1_k];
                        if (!v1_fin(v1_v)) {
                            ++v1_s.bad;
                            continue;
                        }
                        if (v1_smp == 0) {
                            v1_s.first = v1_v;
                            v1_s.last = v1_v;
                            v1_s.vmin = v1_v;
                            v1_s.vmax = v1_v;
                        } else {
                            const float v1_d = v1_v - v1_s.last;
                            if (v1_d != 0.0F) {
                                ++v1_s.chg;
                                const float v1_ad = v1_d < 0.0F ? -v1_d : v1_d;
                                v1_s.sum += v1_ad;
                                if (v1_ad > v1_s.mxd) v1_s.mxd = v1_ad;
                            }
                            if (v1_v > v1_s.vmax) v1_s.vmax = v1_v;
                            if (v1_v < v1_s.vmin) v1_s.vmin = v1_v;
                            v1_s.last = v1_v;
                        }
                        if (v1_smp >= 2) {
                            for (int v1_c2 = 2; v1_c2 > 0; --v1_c2) {
                                v1_hist[v1_c2][v1_k] = v1_hist[v1_c2 - 1][v1_k];
                            }
                            v1_hist[0][v1_k] = v1_v;
                            const float v1_d1 = v1_hist[0][v1_k] - v1_hist[1][v1_k];
                            const float v1_d2 = v1_hist[1][v1_k] - v1_hist[2][v1_k];
                            if (v1_d1 != 0.0F && v1_d2 != 0.0F &&
                                ((v1_d1 > 0.0F) != (v1_d2 > 0.0F))) {
                                ++v1_s.dir;
                            }
                        }
                    }
                    ++v1_smp;
                }
                v1_t0 = TickMs() + 120;

                if (v1_smp >= v1_maxsmp) {
                    v1_phase = 3;
                    std::FILE* v1_fp = std::fopen("C:\\GMB\\oyuncu_alani.txt", "w");
                    if (v1_fp) {
                        std::fprintf(v1_fp, "OBJ 0x%llX isim_off=0x%03X isim_ptr=0x%X isim=%s smp=%d\n",
                                     static_cast<unsigned long long>(v1_obj), v1_nam, v1_namptr,
                                     frame.player.name.c_str(), v1_smp);
                        std::fprintf(v1_fp,
                            "KONUM ADAYLARI (off chg dir ortDelta maxDelta valueMin max last first)\n");
                        int v1_done2 = 0;
                        while (v1_done2 < 10) {
                            int v1_best = -1;
                            for (int v1_k = 0; v1_k < v1_noff; ++v1_k) {
                                if (v1_st[v1_k].chg < 5) continue;
                                if (v1_st[v1_k].vmin < -200000.0F ||
                                    v1_st[v1_k].vmax > 200000.0F) {
                                    continue;
                                }
                                if (!(v1_st[v1_k].last > 500.0F ||
                                      v1_st[v1_k].last < -500.0F)) {
                                    continue;
                                }
                                if (v1_best < 0) { v1_best = v1_k; continue; }
                                const float v1_ab = v1_st[v1_best].sum /
                                    static_cast<float>(v1_st[v1_best].chg);
                                const float v1_ak = v1_st[v1_k].sum /
                                    static_cast<float>(v1_st[v1_k].chg);
                                const bool v1_s1 = v1_st[v1_best].dir >= 3;
                                const bool v1_s2 = v1_st[v1_k].dir >= 3;
                                if (v1_s2 != v1_s1) {
                                    if (v1_s2) v1_best = v1_k;
                                    continue;
                                }
                                if (v1_ak < v1_ab) v1_best = v1_k;
                                else if (v1_ak == v1_ab && v1_st[v1_k].chg > v1_st[v1_best].chg) {
                                    v1_best = v1_k;
                                }
                            }
                            if (v1_best < 0) break;
                            const V1St& v1_s = v1_st[v1_best];
                            std::fprintf(v1_fp, " 0x%03X %u %u %.1f %.1f %.1f %.1f %.1f%s\n",
                                         static_cast<unsigned>(v1_best * 4), v1_s.chg, v1_s.dir,
                                         static_cast<double>(v1_s.chg > 0 ?
                                             v1_s.sum / static_cast<float>(v1_s.chg) : 0.0F),
                                         static_cast<double>(v1_s.mxd),
                                         static_cast<double>(v1_s.vmin),
                                         static_cast<double>(v1_s.last),
                                         static_cast<double>(v1_s.first),
                                         v1_best * 4 == 0xF4 ? "  <-- SIMDIKI" : "");
                            v1_st[v1_best].chg = 0;
                            ++v1_done2;
                        }
                        std::fprintf(v1_fp, "SEVIYE adaylari (off deger)\n");
                        {
                            int v1_pc = 0;
                            for (int v1_k = 1; v1_k < v1_noff && v1_pc < 8; ++v1_k) {
                                const std::uint32_t v1_iv =
                                    v1_u32(v1_buf.data() + v1_k * 4);
                                if (v1_iv < 1 || v1_iv > 130) continue;
                                std::fprintf(v1_fp, "  0x%03X %u\n",
                                             static_cast<unsigned>(v1_k * 4), v1_iv);
                                ++v1_pc;
                            }
                        }
                        std::fprintf(v1_fp, "SINIF adaylari (off deger)\n");
                        {
                            int v1_pc2 = 0;
                            for (int v1_k = 1; v1_k < v1_noff && v1_pc2 < 8; ++v1_k) {
                                const std::uint32_t v1_iv2 =
                                    v1_u32(v1_buf.data() + v1_k * 4);
                                if (v1_iv2 == 0) continue;
                                if (v1_iv2 > 12) continue;
                                std::fprintf(v1_fp, "  0x%03X %u\n",
                                             static_cast<unsigned>(v1_k * 4), v1_iv2);
                                ++v1_pc2;
                            }
                        }
                        std::fflush(v1_fp);
                        std::fclose(v1_fp);
                    }
                }
            }
        } else if (v1_phase == 3 && v1_obj != 0) {
            v1_phase = 4;
            std::vector<std::uint8_t> v1b_chunk(0x10040, 0);
            std::vector<std::uintptr_t> v1b_hit;
            const std::uint64_t v1b_t0 = TickMs();
            const std::uintptr_t v1b_modend = module_.base +
                static_cast<std::uintptr_t>(module_.size > 0 ? module_.size : 0x1800000u);
            std::uintptr_t v1b_a = 0x10000;
            const std::uintptr_t v1b_end = 0x7FFF0000u;
            while (v1b_a < v1b_end && v1b_hit.size() < 64 && (TickMs() - v1b_t0) < 9000) {
                MEMORY_BASIC_INFORMATION v1b_mbi{};
                if (VirtualQueryEx(v1_h, reinterpret_cast<LPCVOID>(v1b_a), &v1b_mbi,
                                   sizeof(v1b_mbi)) != sizeof(v1b_mbi)) {
                    break;
                }
                const std::uintptr_t v1b_rb =
                    reinterpret_cast<std::uintptr_t>(v1b_mbi.BaseAddress);
                const std::size_t v1b_rs = static_cast<std::size_t>(v1b_mbi.RegionSize);
                if (v1b_rs == 0) break;
                const std::uintptr_t v1b_re = v1b_rb + v1b_rs;
                if (v1b_re <= v1b_a) break;
                const bool v1b_okp = (v1b_mbi.State == MEM_COMMIT) &&
                                     ((v1b_mbi.Protect & PAGE_GUARD) == 0) &&
                                     ((v1b_mbi.Protect & PAGE_NOACCESS) == 0) &&
                                     MemoryReader::IsWritableProtection(v1b_mbi.Protect);
                if (v1b_okp) {
                    std::uintptr_t v1b_c = v1b_rb;
                    while (v1b_c + 4 <= v1b_re && v1b_hit.size() < 64 &&
                           (TickMs() - v1b_t0) < 9000) {
                        std::size_t v1b_n = 0;
                        if (!ReadProcessMemory(v1_h, reinterpret_cast<LPCVOID>(v1b_c),
                                               v1b_chunk.data(), 0x10000, &v1b_n) || v1b_n < 4) {
                            break;
                        }
                        for (std::size_t v1b_i = 0; v1b_i + 4 <= v1b_n; v1b_i += 4) {
                            const std::uint32_t v1b_w =
                                static_cast<std::uint32_t>(v1b_chunk[v1b_i]) |
                                (static_cast<std::uint32_t>(v1b_chunk[v1b_i + 1]) << 8) |
                                (static_cast<std::uint32_t>(v1b_chunk[v1b_i + 2]) << 16) |
                                (static_cast<std::uint32_t>(v1b_chunk[v1b_i + 3]) << 24);
                            if (static_cast<std::uintptr_t>(v1b_w) != v1_obj) continue;
                            v1b_hit.push_back(v1b_c + v1b_i);
                            if (v1b_hit.size() >= 64) break;
                        }
                        v1b_c += v1b_n;
                    }
                }
                v1b_a = v1b_re;
            }
            std::FILE* v1b_fp = std::fopen("C:\\GMB\\oyuncu_alani.txt", "a");
            if (v1b_fp) {
                std::fprintf(v1b_fp, "ISARETCI obj=0x%llX adet=%u sure=%llums\n",
                             static_cast<unsigned long long>(v1_obj),
                             static_cast<unsigned>(v1b_hit.size()),
                             static_cast<unsigned long long>(TickMs() - v1b_t0));
                for (std::size_t v1b_q = 0; v1b_q < v1b_hit.size(); ++v1b_q) {
                    const std::uintptr_t v1b_p = v1b_hit[v1b_q];
                    const bool v1b_mod = v1b_p >= module_.base && v1b_p < v1b_modend;
                    if (v1b_mod) {
                        std::fprintf(v1b_fp, "  0x%llX MODUL rva=0x%llX\n",
                                     static_cast<unsigned long long>(v1b_p),
                                     static_cast<unsigned long long>(v1b_p - module_.base));
                    } else {
                        std::fprintf(v1b_fp, "  0x%llX\n",
                                     static_cast<unsigned long long>(v1b_p));
                    }
                }
                std::fflush(v1b_fp);
                std::fclose(v1b_fp);
            }
        }
    }
