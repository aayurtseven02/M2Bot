# GMBKimlikFix.ps1
# Seviye: HP/MAX_HP/SP/MAX_SP DWORD dortlusunden olculur (LEVEL = dizi - 16 bayt).
# Sinif : oyuncu nesnesindeki irk alani olculur, job = race % 4.
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.IO.Compression
$b64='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'
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$blok=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd().TrimEnd()
if($blok.Length -lt 1500){ throw 'payload bozuk' }
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$anchor='    frame.player = player;'
if($t.IndexOf($anchor) -lt 0){ throw 'frame.player kopya noktasi yok' }
Copy-Item $f "$f.bak_kimlik_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
if($t.IndexOf('// GMB_KIMLIK_V1') -lt 0){
  $s=$t.IndexOf($anchor)
  $t=$t.Insert($s,$blok+"`r`n"+"`r`n")
  [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
  Write-Host 'kimlik blogu eklendi' -ForegroundColor Green
} else { Write-Host 'zaten ekli' -ForegroundColor DarkGray }
$t=[IO.File]::ReadAllText($f)
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$c1=([regex]::Matches($t,'// GMB_KIMLIK_V1')).Count
Write-Host "kimlik=$c1 denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
