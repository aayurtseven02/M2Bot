# GMBHizliBaglanti.ps1
# 'Oyun araniyor' ekraninda kalma sorunu: otomatik baglanma yalnizca tek istemci varsa calisiyordu.
# Yeni kural: tercih edilen PID -> tek istemci -> penceresi olan ve en son acilan (buyuk PID).
# Ayrica istemci tarama araligi 1000ms -> 300ms, yeniden baglanma 500ms -> 250ms.
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.IO.Compression
$b64='H4sIAAAAAAAC/8VUQW+CMBS+L9l/eFwITRbj3E2Ry05LdjDZbstCEB6umbamLXGb8t/XgkpVRFxmfBdKy3vf9773UYAyaAqeisQEVTinCQyH0AXXBYlKUTaRnShTPIw5YxgrAsvbG7BCqqTfn/L4M5xkkUj84n2WKfwKwGx7xTokg900gzkXPEYpUYYdSX/QIwb6/gDBhE0PrLxUcKY80tEHewA54FTiGgdTFAITkx+Co/urBdEtSgWmW0h5xgxU0U1KWRLS1OY7xgllHrmzuSBL9M5h2VPx5r57JfSoLPY4pciUC3HxrKXaJgSqTLB1lc56srtaDM6vnJOaJKNyKZkzPJCE7E+vgUFeveql7/svo+en1yAIqv1rudWx+5rN1bfpbFmvRVvHXdF1l3Te5dx31IH/6sI9J55w3hnX2N+usvZ0joIWjsooUw+9UMEYZZHT0wy6R8Qccz4tP1xoI/IFGrpppO/UIwkpF9DkJuhb3TZaqyxSELCwnbWV4o9IRLFCsfkLG2xkJLKaNQNbrcDbVtXTc3Z6JPq82ZVVsi63q4/r2nYPKpnJyT/JnkhVY9AiyVJos2xIy+uP8hZW3VI87U77Fv8FuXo8D2UIAAA='
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$p=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd()
$parts=$p -split '<<<SPLIT>>>'
if($parts.Count -ne 2){ throw 'payload bozuk' }
$old=$parts[0].TrimEnd(); $new=$parts[1].TrimEnd()
$f='C:\GMB\src\host\bot\bot_controller.cpp'
$t=[IO.File]::ReadAllText($f)
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$cOld=([regex]::Matches($t,[regex]::Escape($old))).Count
$cNew=([regex]::Matches($t,'best_pid2')).Count
Write-Host "eski blok=$cOld yeni=$([int]($cNew -gt 0))" -ForegroundColor Cyan
Copy-Item $f "$f.bak_baglanti_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
if($cNew -gt 0){ Write-Host 'zaten uygulanmis' -ForegroundColor DarkGray }
elseif($cOld -ne 1){ Write-Host 'HEDEF BLOK BULUNAMADI (1 kez bulunmali)' -ForegroundColor Red; return }
else { $t=$t.Replace($old,$new); [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false))); Write-Host 'otomatik baglanma duzeltildi' -ForegroundColor Green }
$t=[IO.File]::ReadAllText($f)
$t2=$t.Replace('constexpr std::uint64_t kProcessScanIntervalMs = 1000;','constexpr std::uint64_t kProcessScanIntervalMs = 300;').Replace('constexpr std::uint64_t kReconnectIntervalMs = 500;','constexpr std::uint64_t kReconnectIntervalMs = 250;')
if($t2 -ne $t){ [IO.File]::WriteAllText($f,$t2,(New-Object Text.UTF8Encoding($false))); Write-Host 'tarama araligi 300ms / 250ms yapildi' -ForegroundColor Green }
$t=[IO.File]::ReadAllText($f)
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
Write-Host "denge=$($open -eq $close) ($open -> $close)" -ForegroundColor Cyan
if($open -ne $close){ Write-Host 'PARANTEZ DENGESI BOZUK' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
