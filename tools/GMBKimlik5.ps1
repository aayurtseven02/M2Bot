# GMBKimlik5.ps1
#  - isim/irk tarama araligi 0x1400 (irk 0x5D4 cikan istemci icin)
#  - oyuncu nesnesi icinde HP bulunursa LEVEL kabul edilir (max kontrolu aranmaz)
#  - eksik alan varsa Nick alaninda teshis: N<ofset> L<adres> h<hp eslesme> R<irk> P<oyuncu ici hp ofseti> + cevre sayilar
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
Copy-Item $f "$f.bak_kimlik5_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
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
$r14=([int]($t.IndexOf('0x1400') -gt 0))
Write-Host "kimlik=$c1 isimoy=$([int]($c2 -gt 0)) gm=$bad yeni=$r14 denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $bad -ne 0 -or $r14 -lt 1 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
