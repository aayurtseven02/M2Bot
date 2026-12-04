# RadarYakinSiralama.ps1
#   Olculen sorun: vtable sinifi DOGRU (en yakin gercek mob d=1342).
#   Sorun sira: 512 slot mesafeye gore siralanmadan doluyordu; 481 tanesi >10k idi.
#   Cozum: her tarama sonunda mesafeye gore sirala, en yakin 96 tanesini tut.
#   Harita denemesi (GMB_MAP_RADAR_V1) kaynakta varsa aramasi kapatilir.
#   Koordinat zincirine dokunulmaz. cmake ARAMAZ.

$ErrorActionPreference = 'Stop'
$f   = 'C:\GMB\src\host\bridge\external_bridge.cpp'
$bld = 'C:\GMB\build_radar_fix.ps1'
$NL  = "`r`n"

if (-not (Test-Path -LiteralPath $f)) { throw "Kaynak yok: $f" }
$t = [System.IO.File]::ReadAllText($f)
$d = $false

$blk = @'
        // GMB_RADAR_SORT_V1
        {
            std::sort(frame.entities.begin(), frame.entities.end(),
                      [](const Entity& a, const Entity& b) { return a.distance < b.distance; });
            constexpr std::size_t kRadarKeep = 96;
            if (frame.entities.size() > kRadarKeep) {
                frame.entities.resize(kRadarKeep);
            }
        }
'@
$blk = $blk.Replace("`r`n", "`n").Replace("`n", $NL)
if (-not $blk.EndsWith($NL)) { $blk += $NL }

if ($t.Contains('static int s_map_try = 0;')) {
    $t = $t.Replace('static int s_map_try = 0;', 'static int s_map_try = 12;')
    $d = $true
    Write-Host '[OK] Harita aramasi kapatildi.' -ForegroundColor Green
}

if ($t.Contains('GMB_RADAR_SORT_V1')) {
    Write-Host '[--] Siralama zaten ekli.' -ForegroundColor DarkGray
}
else {
    $i = $t.IndexOf('        // GMB_VTABLE_RADAR_DEBUG_V1')
    if ($i -lt 0) { throw 'Debug blogu bulunamadi.' }
    $ls = $t.LastIndexOf("`n", [Math]::Max(0, $i - 1)) + 1
    $t = $t.Insert($ls, $blk)
    $d = $true
    Write-Host '[OK] Mesafe siralamasi + en yakin 96 eklendi.' -ForegroundColor Green
}

if ($d) {
    Copy-Item -LiteralPath $f -Destination ($f + '.bak_sort_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    [System.IO.File]::WriteAllText($f, $t, (New-Object System.Text.UTF8Encoding($false)))
}

if (Test-Path -LiteralPath $bld) {
    Write-Host '[..] Derleme' -ForegroundColor Cyan
    & powershell -NoProfile -ExecutionPolicy Bypass -File $bld
    if ($LASTEXITCODE -ne 0) { Write-Host "[HATA] Derleme kodu: $LASTEXITCODE" -ForegroundColor Red }
    else { Write-Host '[OK] Derleme basarili. Oyunu ac, 10 sn gez, sonra: Get-Content C:\GMB\radar_debug.txt' -ForegroundColor Yellow }
}
else { Write-Host "[HATA] Derleme betigi yok: $bld" -ForegroundColor Red }
