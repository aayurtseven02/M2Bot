# GMBKimlik4.ps1
#  - isim: varlik oylamasi, esik %50'ye indi (en iyi aday secilir)
#  - seviye: HP adayinin -16/-12/-20 gerisi LEVEL olabilir
#  - sinif: irk alani (race % 4)
#  - eksik alan varsa NICK yerine teshis yazilir: N<ofset> L<adres> h<hp eslesme> R<irk>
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
$mk='    // GMB_KIMLIK_V1'
if($t.IndexOf($anchor) -lt 0){ throw 'frame.player kopya noktasi yok' }
Copy-Item $f "$f.bak_kimlik4_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$i=$t.IndexOf($mk)
$j=$t.IndexOf($anchor)
if($i -ge 0 -and $i -lt $j){
  $t=$t.Remove($i,$j-$i).Insert($i,$blok+"`r`n"+"`r`n")
  Write-Host 'eski kimlik blogu degistirildi' -ForegroundColor Green
} elseif($j -ge 0){
  $t=$t.Insert($j,$blok+"`r`n"+"`r`n")
  Write-Host 'kimlik blogu eklendi' -ForegroundColor Green
}
[IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
$t=[IO.File]::ReadAllText($f)
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$c1=([regex]::Matches($t,'// GMB_KIMLIK_V1')).Count
$c2=([regex]::Matches($t,'k_name_read')).Count
$bad=([regex]::Matches($t,'Gm\(\)\.name_off')).Count
Write-Host "kimlik=$c1 isimoy=$([int]($c2 -gt 0)) gm=$bad denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $bad -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
