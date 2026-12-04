# GMBKimlik6.ps1
#  - ISIM: karakter adi (C4L4NTOR) bellekte aranir; adres oyuncu nesnesinin icindeyse
#          ofset = adres - nesne (satir ici), degilse nesnedeki isaretci eslesir
#  - SEVIYE: oyuncu nesnesi icinde bulunan HP adayinin -16/-12/-20 gerisi LEVEL
#  - SINIF: irk alani (race % 4)
#  - eksik alan varsa Nick alaninda teshis: N<ofset> L<adres> h<eslesme> R<irk> P<hp ofseti>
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
Copy-Item $f "$f.bak_kimlik6_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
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
$c2=([regex]::Matches($t,'k_cal_done')).Count
$bad=([regex]::Matches($t,'Gm\(\)\.name_off')).Count
Write-Host "kimlik=$c1 kalibre=$([int]($c2 -gt 0)) gm=$bad denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $bad -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
