#Requires -Version 5.1
# RadarYakinFiltre.ps1
#  1) V2 radarinda oyuncudan 30.000 birimden uzak adaylari eler (512 tavani
#     gercek yakin varliklarla dolsun).
#  2) radar_debug.txt'ye "en yakin 15 varlik" + mesafe kumeleri ekler.
#
# cmake ARAMAZ: C:\GMB\build_radar_fix.ps1 dosyasini cagirir.
# Koordinat zincirine (0x7E9FB0 + 0xF4/0xF8/0xFC) DOKUNMAZ.

$ErrorActionPreference = 'Stop'

$Kaynak  = 'C:\GMB\src\host\bridge\external_bridge.cpp'
$Derleme = 'C:\GMB\build_radar_fix.ps1'

if (-not (Test-Path -LiteralPath $Kaynak)) { throw "Kaynak yok: $Kaynak" }

$t = [System.IO.File]::ReadAllText($Kaynak)
$NL = "`r`n"
$degisti = $false

$mk = $t.IndexOf('// GMB_VTABLE_RADAR_V1')
if ($mk -lt 0) { throw 'V2 radar blogu bulunamadi.' }

# --- 1) yakin filtre -----------------------------------------------------------
if ($t.Contains('GMB_VTABLE_RADAR_NEAR_V1')) {
    Write-Host '[--] Yakin filtre zaten ekli.' -ForegroundColor DarkGray
}
else {
    $p1 = $t.IndexOf('(x == 0.0F && y == 0.0F)) {', $mk)
    if ($p1 -lt 0) { throw 'Koordinat dogrulama blogu bulunamadi.' }
    $p2 = $t.IndexOf('for (const Entity& existing : frame.entities) {', $p1)
    if ($p2 -lt 0) { throw 'Tekrar kontrol dongusu bulunamadi.' }
    $ls1 = $t.LastIndexOf("`n", [Math]::Max(0, $p2 - 1)) + 1

    $blkA = @(
        '                    // GMB_VTABLE_RADAR_NEAR_V1'
        '                    if (frame.player.position_valid) {'
        '                        const float near_dx = x - frame.player.x;'
        '                        const float near_dy = y - frame.player.y;'
        '                        if (std::fabs(near_dx) > 30000.0F || std::fabs(near_dy) > 30000.0F) continue;'
        '                    }'
    ) -join $NL

    $t = $t.Insert($ls1, $blkA + $NL)
    $degisti = $true
    Write-Host '[OK] Yakin filtre eklendi.' -ForegroundColor Green
}

# --- 2) debug: en yakin 15 + mesafe kumeleri -----------------------------------
if ($t.Contains('GMB_VTABLE_RADAR_BANDS_V1')) {
    Write-Host '[--] Bant raporu zaten ekli.' -ForegroundColor DarkGray
}
else {
    $d  = $t.IndexOf('GMB_VTABLE_RADAR_DEBUG_V1')
    if ($d -lt 0) { throw 'V2 debug blogu bulunamadi.' }
    $fc = $t.IndexOf('std::fclose(fp);', $d)
    if ($fc -lt 0) { throw 'Debug kapanis satiri bulunamadi.' }
    $ls2 = $t.LastIndexOf("`n", [Math]::Max(0, $fc - 1)) + 1

    $blkB = @(
        '                    // GMB_VTABLE_RADAR_BANDS_V1'
        '                    {'
        '                        std::vector<const Entity*> near_list;'
        '                        for (const Entity& ne : frame.entities) near_list.push_back(&ne);'
        '                        std::sort(near_list.begin(), near_list.end(),'
        '                                  [](const Entity* a, const Entity* b) { return a->distance < b->distance; });'
        '                        std::fprintf(fp, "nearest:\n");'
        '                        for (std::size_t qi = 0; qi < near_list.size() && qi < 12; ++qi) {'
        '                            std::fprintf(fp, "  d=%.1f x=%.1f y=%.1f name=%s\n",'
        '                                         near_list[qi]->distance, near_list[qi]->x,'
        '                                         near_list[qi]->y, near_list[qi]->name.c_str());'
        '                        }'
        '                        int band1 = 0, band2 = 0, band3 = 0, band4 = 0;'
        '                        for (const Entity& be : frame.entities) {'
        '                            if (be.distance <= 1000.0F) ++band1;'
        '                            else if (be.distance <= 3000.0F) ++band2;'
        '                            else if (be.distance <= 10000.0F) ++band3;'
        '                            else ++band4;'
        '                        }'
        '                        std::fprintf(fp, "bands 1k:%d 3k:%d 10k:%d >10k:%d\n", band1, band2, band3, band4);'
        '                    }'
    ) -join $NL

    $t = $t.Insert($ls2, $blkB + $NL)
    $degisti = $true
    Write-Host '[OK] Bant raporu eklendi.' -ForegroundColor Green
}

if ($degisti) {
    Copy-Item -LiteralPath $Kaynak -Destination ($Kaynak + '.bak_yakin_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    [System.IO.File]::WriteAllText($Kaynak, $t, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host '[OK] Kaynak yazildi.' -ForegroundColor Green
}

if (Test-Path -LiteralPath $Derleme) {
    Write-Host '[..] Derleme: build_radar_fix.ps1' -ForegroundColor Cyan
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Derleme
    if ($LASTEXITCODE -ne 0) { Write-Host "[HATA] Derleme kodu: $LASTEXITCODE" -ForegroundColor Red }
}
else {
    Write-Host "[HATA] Derleme betigi yok: $Derleme" -ForegroundColor Red
}
