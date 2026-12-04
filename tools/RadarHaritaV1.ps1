#Requires -Version 5.1
# RadarHaritaV1.ps1
#   Radar entity listesini vtable sinif tahmini yerine KARAKTER HARITASINDAN
#   (std::map<VID, CInstanceBase*>) okur.
#   Harita, her oturumda oyuncu nesnesi uzerinden kendiliginden bulunur:
#     oyuncu ptr tasiyan map dugumu -> parent zinciri -> sentinel -> kok -> in-order gezinme
#   Sabit vtable / sinif adresi yok. Koordinat zincirine dokunulmaz.
#   cmake ARAMAZ: C:\GMB\build_radar_fix.ps1 cagrilir.

$ErrorActionPreference = 'Stop'
$f   = 'C:\GMB\src\host\bridge\external_bridge.cpp'
$bld = 'C:\GMB\build_radar_fix.ps1'
$NL  = "`r`n"

if (-not (Test-Path -LiteralPath $f)) { throw "Kaynak yok: $f" }
$t = [System.IO.File]::ReadAllText($f)

if ($t.Contains('GMB_MAP_RADAR_V1')) {
    Write-Host '[--] Harita radari zaten ekli.' -ForegroundColor DarkGray
}
else {
    $mk = $t.IndexOf('// GMB_VTABLE_RADAR_V1')
    if ($mk -lt 0) { throw 'V2 radar marker bulunamadi.' }
    $pos = $t.IndexOf('if (profile_.entities.slot_offset == 0x18 && profile_.entities.stride == 0xA4) {', $mk)
    if ($pos -lt 0) { throw 'V2 blok basi bulunamadi.' }
    $ls = $t.LastIndexOf("`n", [Math]::Max(0, $pos - 1)) + 1
    $seg = @'
    // GMB_MAP_RADAR_V1
    // Karakter haritasini (std::map<VID, CInstanceBase*>) oyuncu nesnesinden bulur.
    // Sabit sinif/vtable adresi varsayimi yok: her oturumda kendisi bulur.
    static std::uintptr_t s_map_nil = 0;
    static int s_map_try = 0;
    static std::uint64_t s_map_next_try_ms = 0;
    static std::uint64_t s_map_dbg_ms = 0;

    auto map_validate = [&](std::uintptr_t node, std::uintptr_t& out_nil) -> bool {
        std::uint8_t nb[16]{};
        std::uint32_t key = 0;
        if (!reader_.ReadBytes(node, nb, sizeof(nb))) return false;
        if (nb[12] > 1 || nb[13] != 0) return false;
        if (!reader_.Read(node + 0x10, key)) return false;
        if (key == 0 || key > 100000000u) return false;
        std::uint32_t nl = 0, np = 0, nr = 0;
        std::memcpy(&nl, nb, 4);
        std::memcpy(&np, nb + 4, 4);
        std::memcpy(&nr, nb + 8, 4);
        if (nl < 0x10000 || nl >= 0x7FFE0000u) return false;
        if (np < 0x10000 || np >= 0x7FFE0000u) return false;
        if (nr < 0x10000 || nr >= 0x7FFE0000u) return false;
        std::uintptr_t walk = node;
        for (int depth = 0; depth < 64; ++depth) {
            std::uint32_t up = 0;
            std::uint8_t ph[16]{};
            if (!reader_.Read(walk + 4, up)) return false;
            if (up < 0x10000 || up >= 0x7FFE0000u) return false;
            if (!reader_.ReadBytes(up, ph, sizeof(ph))) return false;
            if (ph[13] == 1) { out_nil = up; return true; }
            if (ph[13] != 0) return false;
            walk = up;
        }
        return false;
    };

    auto map_scan = [&](std::uintptr_t mbase, std::size_t msize) -> bool {
        constexpr std::size_t kMC = 1024 * 1024;
        for (std::size_t moff = 0; moff < msize; moff += kMC) {
            const std::size_t mwant = std::min(kMC, msize - moff);
            std::vector<std::uint8_t> mbuf(mwant);
            if (!reader_.ReadBytes(mbase + moff, mbuf.data(), mbuf.size())) continue;
            for (std::size_t mi = 0; mi + 4 <= mbuf.size(); mi += 4) {
                std::uint32_t mv = 0;
                std::memcpy(&mv, mbuf.data() + mi, 4);
                if (mv != position_base_) continue;
                const std::uintptr_t mat = mbase + moff + mi;
                if (mat < 0x15) continue;
                std::uintptr_t mnil = 0;
                if (!map_validate(mat - 0x14, mnil)) continue;
                s_map_nil = mnil;
                return true;
            }
        }
        return false;
    };

    if (s_map_nil == 0 && position_base_ != 0 && frame.player.position_valid &&
        s_map_try < 12 && TickMs() >= s_map_next_try_ms) {
        ++s_map_try;
        s_map_next_try_ms = TickMs() + 5000;
        bool mfound = false;
        MEMORY_BASIC_INFORMATION pmbi{};
        if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(position_base_),
                           &pmbi, sizeof(pmbi)) == sizeof(pmbi)) {
            mfound = map_scan(reinterpret_cast<std::uintptr_t>(pmbi.BaseAddress),
                              std::min<std::size_t>(static_cast<std::size_t>(pmbi.RegionSize),
                                                    128u * 1024u * 1024u));
        }
        std::size_t mbudget = 256ull * 1024ull * 1024ull;
        std::uintptr_t mcur = 0x10000;
        while (!mfound && mcur < 0x7FFE0000u && mbudget > 0) {
            MEMORY_BASIC_INFORMATION mmbi{};
            if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(mcur),
                               &mmbi, sizeof(mmbi)) != sizeof(mmbi)) {
                break;
            }
            const std::uintptr_t mrb = reinterpret_cast<std::uintptr_t>(mmbi.BaseAddress);
            const std::size_t mrs = static_cast<std::size_t>(mmbi.RegionSize);
            if (mrs == 0 || mrb > std::numeric_limits<std::uintptr_t>::max() - mrs) break;
            const std::uintptr_t mre = mrb + mrs;
            if (mre <= mcur) break;
            if (mmbi.State == MEM_COMMIT && MemoryReader::IsWritableProtection(mmbi.Protect) &&
                mrs >= 4096 && mrs <= 128u * 1024u * 1024u) {
                const std::size_t mavail = std::min<std::size_t>(mre - mcur, mbudget);
                mfound = map_scan(mcur, mavail);
                mbudget -= std::min(mbudget, mavail);
            }
            mcur = mre;
        }
        if (std::FILE* mfp = std::fopen("C:\\GMB\\map_radar.txt", "w")) {
            std::fprintf(mfp, "SEARCH try=%d player_object=0x%llX nil=0x%llX\n",
                         s_map_try, static_cast<unsigned long long>(position_base_),
                         static_cast<unsigned long long>(s_map_nil));
            std::fclose(mfp);
        }
    }

    if (s_map_nil != 0 && frame.player.position_valid) {
        frame.entities.clear();
        std::uint32_t mroot = 0;
        if (reader_.Read(s_map_nil + 4, mroot) && mroot >= 0x10000 && mroot < 0x7FFE0000u) {
            std::vector<std::uintptr_t> mstack;
            std::uintptr_t mnode = mroot;
            int mguard = 0;
            while (mguard < 4096) {
                ++mguard;
                while (mnode >= 0x10000 && mnode < 0x7FFE0000u && mstack.size() < 2048) {
                    mstack.push_back(mnode);
                    std::uint32_t mnx = 0;
                    if (!reader_.Read(mnode, mnx)) { mnode = 0; break; }
                    mnode = mnx;
                }
                if (mstack.empty()) break;
                const std::uintptr_t mvisit = mstack.back();
                mstack.pop_back();
                std::uint32_t mrv = 0;
                reader_.Read(mvisit + 8, mrv);
                mnode = mrv;
                std::uint32_t mvid = 0, mobj = 0;
                reader_.Read(mvisit + 0x10, mvid);
                reader_.Read(mvisit + 0x14, mobj);
                if (mobj < 0x10000 || mobj >= 0x7FFE0000u) continue;
                float mex = 0.0F, mey = 0.0F;
                if (!reader_.ReadBytes(mobj + 0xF4, &mex, sizeof(mex))) continue;
                if (!reader_.ReadBytes(mobj + 0xF8, &mey, sizeof(mey))) continue;
                if (!std::isfinite(mex) || !std::isfinite(mey)) continue;
                if (std::fabs(mex) > 1000000.0F || std::fabs(mey) > 1000000.0F) continue;
                if (mex == 0.0F && mey == 0.0F) continue;
                Entity m_item;
                m_item.id = mvid;
                m_item.kind = EntityKind::Monster;
                m_item.x = mex;
                m_item.y = mey;
                m_item.address = mobj;
                m_item.x_offset = 0xF4;
                m_item.y_offset = 0xF8;
                const float mdx = mex - frame.player.x;
                const float mdy = mey - frame.player.y;
                m_item.distance = std::sqrt(mdx * mdx + mdy * mdy);
                char mnb[25]{};
                std::string mnm;
                if (reader_.ReadBytes(mobj + 0x9B8, mnb, sizeof(mnb) - 1) && mnb[0] != 0) {
                    bool mnok = true;
                    for (std::size_t mci = 0; mci < sizeof(mnb); ++mci) {
                        const unsigned char mcc = static_cast<unsigned char>(mnb[mci]);
                        if (mcc == 0) break;
                        if (mcc < 0x20 || mcc > 0x7E) { mnok = false; break; }
                    }
                    if (mnok) mnm = std::string(mnb);
                }
                if (mnm.empty()) mnm = "Entity #" + std::to_string(mvid);
                m_item.name = mnm;
                frame.entities.push_back(m_item);
            }
        }
        if (frame.entities.size() < 2) {
            s_map_nil = 0;
            s_map_try = 0;
        } else {
            const std::uint64_t mnow = TickMs();
            if (mnow - s_map_dbg_ms >= 1000) {
                s_map_dbg_ms = mnow;
                if (std::FILE* dfp = std::fopen("C:\\GMB\\radar_debug.txt", "w")) {
                    std::fprintf(dfp, "mode=MAP entities=%zu\n", frame.entities.size());
                    std::fprintf(dfp, "player=%.3f,%.3f nil=0x%llX\n",
                                 frame.player.x, frame.player.y,
                                 static_cast<unsigned long long>(s_map_nil));
                    std::size_t mdi = 0;
                    for (const Entity& de : frame.entities) {
                        if (mdi >= 25) break;
                        std::fprintf(dfp, "%zu kind=%d x=%.3f y=%.3f d=%.3f name=%s\n", mdi,
                                     static_cast<int>(de.kind), de.x, de.y, de.distance,
                                     de.name.c_str());
                        ++mdi;
                    }
                    std::fclose(dfp);
                }
            }
            return;
        }
    }
'@
    $seg = $seg.Replace("`r`n", "`n").Replace("`n", $NL)
    if (-not $seg.EndsWith($NL)) { $seg += $NL }

    Copy-Item -LiteralPath $f -Destination ($f + '.bak_harita_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    $t = $t.Insert($ls, $seg)
    [System.IO.File]::WriteAllText($f, $t, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host '[OK] Harita radari eklendi.' -ForegroundColor Green
}

if (Test-Path -LiteralPath $bld) {
    Write-Host '[..] Derleme' -ForegroundColor Cyan
    & powershell -NoProfile -ExecutionPolicy Bypass -File $bld
    if ($LASTEXITCODE -ne 0) { Write-Host "[HATA] Derleme kodu: $LASTEXITCODE" -ForegroundColor Red }
    else { Write-Host '[OK] Derleme basarili. Oyunu ac, 10 sn gez, sonra: Get-Content C:\GMB\radar_debug.txt' -ForegroundColor Yellow }
}
else { Write-Host "[HATA] Derleme betigi yok: $bld" -ForegroundColor Red }
