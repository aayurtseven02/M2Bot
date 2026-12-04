#Requires -Version 5.1
# RadarHeapFiltre.ps1 - V2 radarindaki "statik hayalet varlik" sorununu keser.
#
# Teshis (C:\GMB guncel kaynak dokumu uzerinden):
#   GMB_VTABLE_RADAR_V1/V2 blogu, vtable degerini (module_.base + 0x60E94C) TUM
#   yazilabilir bolgelerde ariyor. Modul imajinin .data bolumu de yazilabilir
#   oldugu icin, oradaki statik vtable kopyalari da "varlik" saniliyor:
#     - koordinatlar hic degismiyor (sabit)
#     - hepsi ayni sinif oldugu icin hepsi "Canavar" gorunuyor
#   Cozum: yalnizca MEM_PRIVATE (gercek heap) bolgelerinde ara.
#
# cmake ARAMAZ: C:\GMB\build_radar_fix.ps1 dosyasini cagirir.

$ErrorActionPreference = 'Stop'

$Kaynak  = 'C:\GMB\src\host\bridge\external_bridge.cpp'
$Derleme = 'C:\GMB\build_radar_fix.ps1'

if (-not (Test-Path -LiteralPath $Kaynak)) { throw "Kaynak yok: $Kaynak" }

$t = [System.IO.File]::ReadAllText($Kaynak)

if ($t.Contains('mbi.Type == MEM_PRIVATE')) {
    Write-Host '[--] Heap filtresi zaten ekli, kaynak degistirilmedi.' -ForegroundColor DarkGray
}
else {
    $mk = '// GMB_VTABLE_RADAR_V1'
    $i = $t.IndexOf($mk)
    if ($i -lt 0) { throw 'V2 radar blogu bulunamadi. Dosya degistirilmedi.' }

    # 1) Tam tarama: modul imaji / mapped bolgeler elenir
    $c = 'if (mbi.State == MEM_COMMIT &&'
    $j = $t.IndexOf($c, $i)
    if ($j -lt 0) { throw 'Tarama kosulu bulunamadi. Dosya degistirilmedi.' }

    # 2) add_region: imaj bolgesi onbellege alinmaz
    $k = $t.IndexOf('auto add_region', $i)
    if ($k -lt 0) { throw 'add_region bulunamadi. Dosya degistirilmedi.' }
    $vq = $t.IndexOf('if (VirtualQueryEx(', $k)
    $b = $t.IndexOf('{', $vq)
    if ($vq -lt 0 -or $b -lt 0) { throw 'add_region govdesi bulunamadi. Dosya degistirilmedi.' }

    Copy-Item -LiteralPath $Kaynak -Destination ($Kaynak + '.bak_heap_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) -Force
    Write-Host '[OK] Yedek alindi.' -ForegroundColor Green

    $t = $t.Insert($j + $c.Length, "`r`n                    mbi.Type == MEM_PRIVATE &&")
    $t = $t.Insert($b + 1, "`r`n                if (mbi.Type != MEM_PRIVATE) return;")

    [System.IO.File]::WriteAllText($Kaynak, $t, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host '[OK] Heap filtresi eklendi (2 nokta).' -ForegroundColor Green
}

if (Test-Path -LiteralPath $Derleme) {
    Write-Host '[..] Derleme: build_radar_fix.ps1' -ForegroundColor Cyan
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Derleme
    if ($LASTEXITCODE -ne 0) { Write-Host "[HATA] Derleme kodu: $LASTEXITCODE" -ForegroundColor Red }
}
else {
    Write-Host "[HATA] Derleme betigi yok: $Derleme" -ForegroundColor Red
}
