#Requires -Version 5.1
<#
.SYNOPSIS
    GMB Radar Statik Onarim - oturumlar arasi SABIT kalan radar blogunu devreye alir.

.DESCRIPTION
    KANIT (C:\GMB dokumunden, varsayim yok):

      1) OTURUM 1 kodu : src\host\bridge\external_bridge.cpp.bak_radar_live_v2 (2.785 satir)
         OTURUM 2 kodu : src\host\bridge\external_bridge.cpp          (3.991 satir)
         Iki dosyadaki CANLI RADAR BLOGU birebir ayni: 272 satir, diff = 0.
         => "Statik radar kodu" bu bloktur (oturum degisince degismeyen tek blok).

      2) Bu statik blok entity agacini sabit ofsetlerle okur:
           0x54 / 0x58  -> int32 X / Y
           0x34         -> tur bayti   0x14/0x24/0x28 -> isim isaretcisi/uzunluk/kapasite
           0xC4?        -> self (C4L4NTOR) bulununca koordinat hizalama (GMB_RADAR_COORDINATE_FIX_V2)

      3) AKTIF dosyada bu blogun ONUNDE "GMB_VTABLE_RADAR_V1" deneysel blogu var ve
         kosul saglandiginda `return;` ediyor. Bu yuzden statik blok HIC CALISMIYOR.
         (Kanit: radar_debug.txt / radar_nodes.txt ciktilari deneysel taramadan geliyor,
          statik blok kapali oldugu icin entity'ler x=0.000 y=-4.000 gibi cop deger tasiyor.)

    YAPILAN ISLEM
      - GMB_VTABLE_RADAR_V1 guard'i  ->  if (false && ...)  yapilir. KOD SILINMEZ, geri alinabilir.
      - KOORDINAT KODUNA DOKUNULMAZ: position_chain 0x7E9FB0 ve 0xF4/0xF8/0xFC ofsetleri,
        position_x_offset/position_y_offset alanlari hic degistirilmez.
      - Once zaman damgali yedek alinir, sonra dosya notepad'de acilir, sonra derlenir.

.PARAMETER Kaynak
    Yamalanacak kaynak dosya. Varsayilan: C:\GMB\src\host\bridge\external_bridge.cpp

.PARAMETER BuildDizini
    CMake build klasoru. Varsayilan: C:\GMB\build

.PARAMETER GeriAl
    Yamayi geri alir (if (false && ...) -> if (...)), yedegi de bildirir.

.PARAMETER Manuel
    Dosyaya YAZMAZ; sadece dogru satirda notepad acar (elle duzenleme icin).

.PARAMETER DerlemeYok
    Derlemeyi atlar.

.PARAMETER Rapor
    Sadece kanit/karsilastirma raporunu yazar, dosyaya dokunmaz.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\RadarStatikOnarim.ps1 -Rapor

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\RadarStatikOnarim.ps1 -Mod Statik

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\RadarStatikOnarim.ps1 -Mod V2
#>
[CmdletBinding()]
param(
    [string]$Kaynak = 'C:\GMB\src\host\bridge\external_bridge.cpp',
    [string]$Config = 'C:\GMB\config\offsets_default.json',
    [string]$BuildDizini = 'C:\GMB\build',
    [ValidateSet('Statik', 'V2')]
    [string]$Mod = 'Statik',
    [switch]$GeriAl,
    [switch]$Manuel,
    [switch]$V2Debug,
    [switch]$TaniKapat,
    [switch]$TaniAcik,
    [switch]$DerlemeYok,
    [switch]$BaslatmaYok,
    [switch]$Rapor
)

if ($GeriAl) { $Mod = 'V2' }

$ErrorActionPreference = 'Stop'

$marker        = '// GMB_VTABLE_RADAR_V1'
$guard         = 'if (profile_.entities.slot_offset == 0x18 && profile_.entities.stride == 0xA4)'
$guardPatched  = 'if (false && profile_.entities.slot_offset == 0x18 && profile_.entities.stride == 0xA4)'
$staticHint    = 'GMB_RADAR_COORDINATE_FIX_V2'
$posChainHint  = '0x7E9FB0'   # stabil calisan statik koordinat zinciri - DOKUNULMAZ

# Radardan ONCE calisan, 512 MB bellek taramasi + Sleep iceren tani bloklari.
# Bunlar kapatilmadigi surece statik radar ilk karede dakikalarca bloke kalir.
$diagNames = @(
    's_radar_truth_scan_done',
    's_radar_class_scan_v2_done',
    's_radar_owner_scan_done',
    's_radar_target_scan_done'
)

function Write-Baslik($metin) {
    Write-Host ''
    Write-Host ('=' * 72) -ForegroundColor DarkCyan
    Write-Host " $metin" -ForegroundColor Cyan
    Write-Host ('=' * 72) -ForegroundColor DarkCyan
}

function Get-SatirNo([string]$text, [int]$index) {
    if ($index -le 0) { return 1 }
    return (($text.Substring(0, $index) -split "`n").Count)
}

function Show-Rapor([string]$text) {
    $markerIndex = $text.IndexOf($marker)
    $graduCount  = ([regex]::Matches($text, [regex]::Escape($guard))).Count
    $patchedCount = ([regex]::Matches($text, [regex]::Escape($guardPatched))).Count
    $staticCount = ([regex]::Matches($text, [regex]::Escape($staticHint))).Count
    $read54      = ([regex]::Matches($text, 'ru\(0x54\)')).Count
    $read58      = ([regex]::Matches($text, 'ru\(0x58\)')).Count
    $diagAcik    = 0
    $diagVar     = 0
    foreach ($name in $diagNames) {
        if ($text.Contains("static bool $name = ")) { ++$diagVar }
        if ($text.Contains("static bool $name = false;")) { ++$diagAcik }
    }

    # Koordinat zinciri kaynak kodda degil, config dosyasinda durur.
    $cfgOk = 'config yok'
    if (Test-Path -LiteralPath $Config) {
        $cfg = [System.IO.File]::ReadAllText($Config)
        $cfgOk = 'HAYIR'
        $hasChain = $cfg.Contains($posChainHint)
        $hasX     = $cfg -match '"position_x_offset"\s*:\s*244'
        $hasY     = $cfg -match '"position_y_offset"\s*:\s*248'
        if ($hasChain -and $hasX -and $hasY) { $cfgOk = 'EVET (0x7E9FB0 + 0xF4/0xF8/0xFC)' }
    }

    Write-Host ("  Statik radar blok isareti (GMB_RADAR_COORDINATE_FIX_V2) : {0}" -f $staticCount)
    Write-Host ("  Entity X/Y okuma  ru(0x54)={0}  ru(0x58)={1}" -f $read54, $read58)
    Write-Host ("  GMB_VTABLE_RADAR_V1 blogu var mi                     : {0}" -f ($markerIndex -ge 0))
    if ($markerIndex -ge 0) {
        Write-Host ("  ... satiri                                           : {0}" -f (Get-SatirNo $text $markerIndex))
    }
    Write-Host ("  Entity guard sayisi (tek satir)                      : {0}" -f $graduCount)
    Write-Host ("  FALSE'a cevrilmis (yama uygulanmis) guard sayisi      : {0}" -f $patchedCount)
    Write-Host ("  Koordinat zinciri bozulmamis mi (config)             : {0}" -f $cfgOk) -ForegroundColor Green
    $v2DebugVar = $text.Contains('GMB_VTABLE_RADAR_DEBUG_V1')
    Write-Host ("  Radar onundeki agir tani taramalari acik              : {0} / {1}" -f $diagAcik, $diagVar)
    Write-Host ("  V2 radar debug yazicisi (radar_debug.txt)             : {0}" -f $v2DebugVar)
    Write-Host ''
    if ($patchedCount -gt 0) {
        Write-Host '  DURUM: Statik radar blogu DEVREDE (deneysel blok devre disi).' -ForegroundColor Green
    } else {
        Write-Host '  DURUM: Deneysel blok hala erken return ediyor; statik radar KAPALI.' -ForegroundColor Yellow
    }
}

# ------------------------------------------------------------------ kontroller
if (-not (Test-Path -LiteralPath $Kaynak)) {
    throw "Kaynak dosya bulunamadi: $Kaynak"
}

$text = [System.IO.File]::ReadAllText($Kaynak)

Write-Baslik 'GMB RADAR STATIK ONARIM'
Write-Host "  Kaynak : $Kaynak"
Write-Host ("  Boyut  : {0:N0} bayt" -f (Get-Item -LiteralPath $Kaynak).Length)
Show-Rapor $text

if ($Rapor) {
    Write-Host '  (-Rapor) Dosyaya dokunulmadi.' -ForegroundColor DarkGray
    return
}

# ------------------------------------------------------------------- yamalama
$markerIndex = $text.IndexOf($marker)
if ($markerIndex -lt 0) {
    throw "Isaret bulunamadi: '$marker'. Dosya beklenen surum degil, islem yapilmadi."
}

$guardIndex = $text.IndexOf($guard, $markerIndex)
$patchedIndex = $text.IndexOf($guardPatched, $markerIndex)

if ($Manuel) {
    $satir = Get-SatirNo $text $markerIndex
    Write-Baslik 'MANUEL DUZENLEME'
    Write-Host "  Notepad aciliyor. Git -> satir: $satir" -ForegroundColor Yellow
    Write-Host "  Yapilacak: 'if (profile_.entities...' satirini 'if (false && profile_.entities...' yap." -ForegroundColor Yellow
    Start-Process notepad.exe -ArgumentList "`"$Kaynak`""
    return
}

$degisti = $false
$yedekAlindi = $false

function New-Yedek([string]$etiket) {
    $script:yedek = "$Kaynak.bak_$etiket" + "_" + (Get-Date -Format 'yyyyMMdd_HHmmss')
    Copy-Item -LiteralPath $Kaynak -Destination $script:yedek -Force
    Write-Host "  Yedek alindi: $script:yedek" -ForegroundColor Green
}

# --- 1) Guard: statik radar blogunu ac / kapat ---------------------------------
if ($Mod -eq 'V2') {
    if ($patchedIndex -lt 0) {
        Write-Host '  Guard zaten V2 modunda.' -ForegroundColor DarkGray
    }
    else {
        New-Yedek 'radar_v2'
        # 'if (false && ' -> 'if (' : 'if (' sonrasi 4. karakterden itibaren 9 karakter silinir
        $text = $text.Remove($patchedIndex + 4, 'false && '.Length)
        $degisti = $true
        Write-Host '  Guard V2 moduna dondu: deneysel blok etkin, statik blok kapali.' -ForegroundColor Yellow
    }
}
elseif ($patchedIndex -ge 0) {
    Write-Host '  Guard zaten Statik modda (statik radar acik).' -ForegroundColor DarkGray
}
else {
    if ($guardIndex -lt 0) {
        throw 'Statik guard satiri bulunamadi. Dosya elle degistirilmis olabilir.'
    }
    New-Yedek 'radar_statik'
    # 'if (' -> 'if (false && '  (guardIndex + 4 = '(' sonrasi)
    $text = $text.Insert($guardIndex + 4, 'false && ')
    $degisti = $true
    Write-Host ("  Guard Statik moda alindi: satir {0} -> if (false && ...)" -f (Get-SatirNo $text $guardIndex)) -ForegroundColor Green
}

# --- 2) Tani taramalari: VARSAYILAN OLARAK DOKUNULMAZ ---------------------------
# Bu bloklar bilincli tani amaclidir. Kapatmak davranisi degistirir; bu yuzden
# yalnizca -TaniKapat acikca verilirse kapatilir, -TaniAcik ile geri acilir.
$taniDegisim = 0
if ($TaniKapat) {
    $kapatilan = @()
    foreach ($name in $diagNames) {
        $acik = "static bool $name = true;"
        $kapali = "static bool $name = false;"
        if ($text.Contains($kapali)) {
            $text = $text.Replace($kapali, $acik)
            $kapatilan += $name
            ++$taniDegisim
        }
    }
    if ($taniDegisim -gt 0) {
        New-Yedek 'tani_kapat'
        Write-Host ("  {0} tani taramasi kapatildi: {1}" -f $taniDegisim, ($kapatilan -join ', ')) -ForegroundColor Yellow
        $degisti = $true
    }
    else {
        Write-Host '  Kapatilacak tani taramasi yok (hepsi zaten kapali).' -ForegroundColor DarkGray
    }
}
elseif ($TaniAcik) {
    $acilan = @()
    foreach ($name in $diagNames) {
        $acik = "static bool $name = true;"
        $kapali = "static bool $name = false;"
        if ($text.Contains($acik)) {
            $text = $text.Replace($acik, $kapali)
            $acilan += $name
            ++$taniDegisim
        }
    }
    if ($taniDegisim -gt 0) {
        New-Yedek 'tani_acik'
        Write-Host ("  {0} tani taramasi yeniden acildi: {1}" -f $taniDegisim, ($acilan -join ', ')) -ForegroundColor Green
        $degisti = $true
    }
    else {
        Write-Host '  Acilacak tani taramasi yok (hepsi zaten acik).' -ForegroundColor DarkGray
    }
}
else {
    Write-Host '  Tani taramalarina DOKUNULMADI (varsayilan). Kapatmak icin: -TaniKapat' -ForegroundColor DarkGray
}

# --- 3) V2 radar debug yazicisi (istege bagli) ----------------------------------
# radar_debug.txt'yi simdiye kadar yalnizca statik agac blogu yaziyordu. V2 modunda
# ne uretildigini gormek icin V2 blogunun sonuna sadece OKUMA yapan bir yazici eklenir.
if ($V2Debug) {
    if ($text.Contains('GMB_VTABLE_RADAR_DEBUG_V1')) {
        Write-Host '  V2 debug yazicisi zaten ekli.' -ForegroundColor DarkGray
    }
    else {
        $setIndex = $text.IndexOf('s_last_found_ms = now;')
        if ($setIndex -lt 0) {
            Write-Host '  UYARI: V2 blogu icindeki s_last_found_ms satiri bulunamadi; debug eklenmedi.' -ForegroundColor Yellow
        }
        else {
            $retIndex = $text.IndexOf('return;', $setIndex)
            if ($retIndex -lt 0) {
                Write-Host '  UYARI: V2 blogunun return satiri bulunamadi; debug eklenmedi.' -ForegroundColor Yellow
            }
            else {
                if (-not $degisti) { New-Yedek 'v2_debug' }
                $nl = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
                $dbg = @(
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
                    '                    std::size_t vtable_debug_index = 0;'
                    '                    for (const Entity& vtable_debug_entity : frame.entities) {'
                    '                        if (vtable_debug_index >= 20) break;'
                    '                        std::fprintf(fp, "%zu kind=%d x=%.3f y=%.3f d=%.3f name=%s\n",'
                    '                                     vtable_debug_index,'
                    '                                     static_cast<int>(vtable_debug_entity.kind),'
                    '                                     vtable_debug_entity.x, vtable_debug_entity.y,'
                    '                                     vtable_debug_entity.distance,'
                    '                                     vtable_debug_entity.name.c_str());'
                    '                        ++vtable_debug_index;'
                    '                    }'
                    '                    std::fclose(fp);'
                    '                }'
                    '            }'
                    '        }'
                ) -join $nl
                # 'return;' satirinin BASINA ekle (girinti kaymasin)
                $lineStart = $text.LastIndexOf("`n", [Math]::Max(0, $retIndex - 1)) + 1
                $text = $text.Insert($lineStart, $dbg + $nl)
                $degisti = $true
                Write-Host ("  V2 debug yazicisi eklendi (satir {0})." -f (Get-SatirNo $text $lineStart)) -ForegroundColor Green
            }
        }
    }
}

if ($degisti) {
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($Kaynak, $text, $utf8NoBom)
    $text = [System.IO.File]::ReadAllText($Kaynak)
    Write-Baslik 'YAMA SONRASI DURUM'
    Show-Rapor $text

    $satir = Get-SatirNo $text ($text.IndexOf($marker))
    Write-Host "  Notepad'de aciliyor (Git -> satir $satir)..." -ForegroundColor Yellow
    Start-Process notepad.exe -ArgumentList "`"$Kaynak`""
    Write-Host '  Kontrol ettikten sonra bu pencereye donup ENTER`a basin.' -ForegroundColor Yellow
    Read-Host '  Devam etmek icin ENTER' | Out-Null
}

# --------------------------------------------------------------------- derleme
if ($DerlemeYok) {
    Write-Host '  (-DerlemeYok) Derleme atlandi.' -ForegroundColor DarkGray
    return
}

# cmake.exe genelde PATH'te olmaz; C:\GMB\build_radar_fix.ps1 ile ayni mantik:
# once CMakeCache.txt icindeki CMAKE_COMMAND, sonra bilinen kurulum yollari.
function Find-CMake {
    $Candidates = @()

    $Command = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($Command -and $Command.Source) {
        $Candidates += $Command.Source
    }

    $Cache = Join-Path $BuildDizini 'CMakeCache.txt'
    if (Test-Path -LiteralPath $Cache) {
        $CommandEntry = Select-String -Path $Cache -Pattern '^CMAKE_COMMAND:INTERNAL=(.+)$' | Select-Object -First 1
        if ($CommandEntry) {
            $Candidates += $CommandEntry.Matches[0].Groups[1].Value.Trim()
        }
        $RootEntry = Select-String -Path $Cache -Pattern '^CMAKE_ROOT:INTERNAL=(.+)$' | Select-Object -First 1
        if ($RootEntry) {
            $CMakeRoot = $RootEntry.Matches[0].Groups[1].Value.Trim()
            $Candidates += Join-Path (Split-Path -Parent (Split-Path -Parent $CMakeRoot)) 'bin\cmake.exe'
        }
    }

    $Candidates += "$env:ProgramFiles\CMake\bin\cmake.exe"
    $Candidates += "${env:ProgramFiles(x86)}\CMake\bin\cmake.exe"
    $Candidates += "$env:LOCALAPPDATA\Programs\CMake\bin\cmake.exe"
    $Candidates += 'C:\GMB\cmake\bin\cmake.exe'
    $Candidates += 'C:\GMB\tools\cmake\bin\cmake.exe'

    foreach ($Candidate in $Candidates) {
        if (-not [string]::IsNullOrWhiteSpace($Candidate) -and
            (Test-Path -LiteralPath $Candidate -PathType Leaf)) {
            return $Candidate
        }
    }

    $VsPatterns = @(
        "$env:ProgramFiles\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    )
    foreach ($Pattern in $VsPatterns) {
        $Found = Get-ChildItem -Path $Pattern -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($Found) { return $Found.FullName }
    }

    return $null
}

Write-Baslik 'DERLEME'

if (-not (Test-Path -LiteralPath $BuildDizini)) {
    Write-Host "  HATA: Build klasoru yok: $BuildDizini" -ForegroundColor Red
    Write-Host '        Kaynak dosya yamalandi ama derlenmedi.' -ForegroundColor Red
    return
}

$CMake = Find-CMake
if (-not $CMake) {
    Write-Host '  HATA: cmake.exe bulunamadi.' -ForegroundColor Red
    Write-Host ('  Aranan yer: {0}\CMakeCache.txt icindeki CMAKE_COMMAND satiri' -f $BuildDizini) -ForegroundColor Yellow
    Write-Host '  Cozum: C:\GMB\build_radar_fix.ps1 dosyasini kullanin (cmake yolunu kendisi bulur).' -ForegroundColor Yellow
    return
}
Write-Host "  CMake : $CMake" -ForegroundColor DarkGray

# Calisan uygulama EXE'yi kilitler; derleme oncesi kapatilir.
$calisan = Get-Process -Name 'GameMemoryBridgeHost' -ErrorAction SilentlyContinue
if ($calisan) {
    Write-Host '  GameMemoryBridgeHost kapatiliyor...' -ForegroundColor DarkGray
    $calisan | Stop-Process -Force
    Start-Sleep -Milliseconds 700
}

Write-Host "  Derleniyor: --build `"$BuildDizini`" --target GameMemoryBridgeHost --config Release" -ForegroundColor DarkGray
& $CMake --build $BuildDizini --target GameMemoryBridgeHost --config Release
if ($LASTEXITCODE -ne 0) {
    Write-Host ("  HATA: Derleme basarisiz (cikis kodu {0})." -f $LASTEXITCODE) -ForegroundColor Red
    Write-Host '  Geri almak icin: .\RadarStatikOnarim.ps1 -GeriAl' -ForegroundColor Yellow
    return
}

$exe = Join-Path $BuildDizini 'bin\GameMemoryBridgeHost.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
    Write-Host "  HATA: Derleme bitti ama EXE yok: $exe" -ForegroundColor Red
    return
}

$info = Get-Item -LiteralPath $exe
Write-Host ("  EXE   : {0}" -f $info.FullName) -ForegroundColor Green
Write-Host ("  Tarih : {0}" -f $info.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')) -ForegroundColor Green

if (-not $BaslatmaYok) {
    Write-Host "  Baslatiliyor: $exe" -ForegroundColor Green
    Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe)
}

Write-Baslik 'BITTI'
Write-Host ("  Aktif mod: {0} | tani taramalari: {1}" -f $Mod, $(if ($TaniKapat) { 'kapatildi' } elseif ($TaniAcik) { 'acildi' } else { 'dokunulmadi' })) -ForegroundColor Cyan
Write-Host '  Test: oyunu ac, botu calistir, C:\GMB\radar_debug.txt dosyasina bak.' -ForegroundColor Cyan
Write-Host '  Beklenen (Statik mod): has_self=1, x/y 40000-60000, isimler Canavar/Metin/OKCU gibi.' -ForegroundColor Cyan
Write-Host '  Not (V2 mod): radar_debug.txt GUNCELLENMEZ; debug yazici statik blogun icindedir.' -ForegroundColor Cyan
Write-Host '' -ForegroundColor Cyan
Write-Host '  Mod degistirmek icin:' -ForegroundColor Cyan
Write-Host '    .\RadarStatikOnarim.ps1 -Mod V2        (deneysel +0x04 yolu)' -ForegroundColor Cyan
Write-Host '    .\RadarStatikOnarim.ps1 -Mod Statik    (oturumlar arasi sabit blok)' -ForegroundColor Cyan
