# GMBAgacFix.ps1
# CPythonCharacterManager std::map agacindan varlik listesi + gercek isim + tur.
# Agac bulunamazsa mevcut vtable modu aynen calismaya devam eder.
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.IO.Compression
$b64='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'
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$blok=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd().TrimEnd()
if($blok.Length -lt 2000){ throw 'payload bozuk' }
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$mk='    // GMB_VTABLE_RADAR_V1'
if($t.IndexOf($mk) -lt 0){ throw 'V2 marker yok' }
Copy-Item $f "$f.bak_agac_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
if($t.IndexOf('// GMB_AGAC_V1') -lt 0){
  $m=$t.IndexOf($mk)
  $t=$t.Insert($m,$blok+"`r`n"+"`r`n")
  [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
  Write-Host 'agac blogu eklendi' -ForegroundColor Green
} else { Write-Host 'zaten ekli' -ForegroundColor DarkGray }
$t=[IO.File]::ReadAllText($f)
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$c1=([regex]::Matches($t,'// GMB_AGAC_V1')).Count
Write-Host "agac=$c1 denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
