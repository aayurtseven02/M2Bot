#Requires -Version 5.1
# RadarV2Gecis.ps1 - V2 (vtable +0x04) radar yoluna gecis + radar_debug yazicisi
# cmake ARAMAZ: C:\GMB\build_radar_fix.ps1 dosyasini cagirir (cmake yolunu o bulur).
# Koordinat zincirine (0x7E9FB0 + 0xF4/0xF8/0xFC) DOKUNMAZ.

$ErrorActionPreference = 'Stop'

$Kaynak  = 'C:\GMB\src\host\bridge\external_bridge.cpp'
$Derleme = 'C:\GMB\build_radar_fix.ps1'

if (-not (Test-Path -LiteralPath $Kaynak)) { throw "Kaynak yok: $Kaynak" }
if (-not (Test-Path -LiteralPath $Derleme)) { throw "Derleme betigi yok: $Derleme" }

$t = [System.IO.File]::ReadAllText($Kaynak)
$degisti = $false

# 1) Guard V2 moduna al: 'if (false && profile_.entities.slot_offset' -> 'if (profile_.entities.slot_offset'
$kapali = 'if (false && profile_.entities.slot_offset'
$acik   = 'if (profile_.entities.slot_offset'
if ($t.Contains($kapali)) {
    Copy-Item -LiteralPath $Kaynak -Destination ($Kaynak + '.bak_v2gecis_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    $t = $t.Replace($kapali, $acik)
    $degisti = $true
    Write-Host '[OK] Guard V2 moduna alindi (deneysel blok etkin).' -ForegroundColor Green
}
else {
    Write-Host '[--] Guard zaten V2 modunda.' -ForegroundColor DarkGray
}

# 2) V2 blogunun sonuna salt-okuma debug yazicisi
if ($t.Contains('GMB_VTABLE_RADAR_DEBUG_V1')) {
    Write-Host '[--] V2 debug yazicisi zaten ekli.' -ForegroundColor DarkGray
}
else {
    $i = $t.IndexOf('s_last_found_ms = now;')
    if ($i -lt 0) { throw 'V2 blogu bulunamadi (s_last_found_ms). Dosya degistirilmedi.' }
    $r = $t.IndexOf('return;', $i)
    if ($r -lt 0) { throw 'V2 blogunun return satiri bulunamadi. Dosya degistirilmedi.' }
    $ls = $t.LastIndexOf("`n", [Math]::Max(0, $r - 1)) + 1
    $nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }

    $d = @(
        '        // GMB_VTABLE_RADAR_DEBUG_V1'
        '        {'
        '            static std::uint64_t s_last_vtable_debug_ms = 0;'
        '            const std::uint64_t vtable_debug_now = TickMs();'
        '            if (vtable_debug_now - s_last_vtable_debug_ms >= 1000) {'
        '                s_last_vtable_debug_ms = vtable_debug_now;'
        '                if (std::FILE* fp = std::fopen("C:\\GMB\\radar_debug.txt", "w")) {'
        '                    std::fprintf(fp, "mode=VTABLE entities=%zu\n", frame.entities.size());'
        '                    std::fprintf(fp, "player_valid=%d player=%.3f,%.3f\n",'
        '                                 frame.player.position_valid ? 1 : 0,'
        '                                 frame.player.x, frame.player.y);'
        '                    std::size_t vd = 0;'
        '                    for (const Entity& ve : frame.entities) {'
        '                        if (vd >= 20) break;'
        '                        std::fprintf(fp, "%zu kind=%d x=%.3f y=%.3f d=%.3f name=%s\n",'
        '                                     vd, static_cast<int>(ve.kind), ve.x, ve.y,'
        '                                     ve.distance, ve.name.c_str());'
        '                        ++vd;'
        '                    }'
        '                    std::fclose(fp);'
        '                }'
        '            }'
        '        }'
    ) -join $nl

    if (-not $degisti) {
        Copy-Item -LiteralPath $Kaynak -Destination ($Kaynak + '.bak_v2debug_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    }
    $t = $t.Insert($ls, $d + $nl)
    $degisti = $true
    Write-Host '[OK] V2 debug yazicisi eklendi.' -ForegroundColor Green
}

if ($degisti) {
    [System.IO.File]::WriteAllText($Kaynak, $t, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host '[OK] Kaynak yazildi.' -ForegroundColor Green
}

Write-Host '[..] Derleme: build_radar_fix.ps1 cagriliyor' -ForegroundColor Cyan
& powershell -NoProfile -ExecutionPolicy Bypass -File $Derleme
if ($LASTEXITCODE -ne 0) {
    Write-Host "[HATA] Derleme betigi cikis kodu: $LASTEXITCODE" -ForegroundColor Red
    return
}
Write-Host '[BITTI] Bot yeniden baslatildi.' -ForegroundColor Green
