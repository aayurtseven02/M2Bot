# RadarSinifSayim.ps1  (kopyala-yapistir)
# Oyuncunun gercek vtable'i + 7 aday sinifin nesne sayimi -> C:\GMB\sinif_sayim.txt
# Tek gecis, salt okuma. Radar davranisini degistirmez.
Add-Type -AssemblyName System.IO.Compression
$b64='H4sIAAAAAAAC/6VYbW/iOBD+ftL9By9Se8lC2dDSlr5QibJwh66UHlS9rdpVZILT9RISlBcK1+1/P4/tBMgLhF2rIok9fjwznnk8LkIIffqE/uxe64PObaetDxqPna7+UPn9NySGeovANgI7sNELcQ0yRjMfDy3yB0VFdIrwCC+QR21qUhvZxLMJ8vCCTihSfCb7QgzqqeUIrDHBxjkaYxePfeKGEynq3TRb/dbfaBhYEzyW8m/iAc3zsU8NRG0fGZ4OXwTVkXaRkPD80fl5wOROqjqXtcncj4lSEylLFDaG9vfR1PGoTx1bH2KP6OiD7DZdPCHlqYUXxC1HMjNs0REbXmJCu6fGuOspKrqqhyurq0ZAW9G+cpEYkspGQEV0pLEWE4xsPDoUNk5ncROhuQSPiKuX++yprJtXkrPUbcjG0+lXBv2mlVD87z2pvvGkgbTAThuuwLDYKd3Ann+5tuCVMnFGgUX0MijJjNfmJ1rrrNoM1DSww93BGkfVWjrY0e5gx5VahmbV3cGOPp9o6WDHu4M1teNqOtjJT2h2pqWAObbHAuQbdj/yuJ3IOCnc3TQeW/1CCRVg4+AJPocnuAueYCk8QUn+zfAL8WCyHPtF/IDatp8/DCODpr4rYtibTNl04ce3uHjIKPbmFVLW8Oh/RCwwDEYvBDKwoh1WA8tCH5NvW7U0AhdyeF5JSfjXb9QinLNA6pJJnbbbLRAMgKOWKlwhLcE40Lqtbq//qF83Bp2m3rlt9/rdxn2ndwtTJ0Oa8ErIkg/U9QNs/RMQd9GaKyGj/IXtkUUUtcQ4htlA3KlLfBFPN3fNh17n85VUVi0lgVPavtCjhMCpjqmIT1UFGo53vaUjDply4xQz3pNdIniTW+AO2Q4kLFqXu5KKlK9ZhjRGI5d4nnqxcY1loLheWvaJ8Qi4T14YTw9Yp5qxKxKpDpudZXamjUQQNLO1KFTasAhBl3UZm9krSWFQfRCeqCze9Gav2+3cJw7JKCTJxHEXfR5R5+cd71+X8rriznV8YsBRFaLKHjUTSviDHbpV7exEJgTrYLpXDmtBmIPhMzOCYpuFZ5hafL9Y94Taic1i7jmQ3iktczBt01LQHdNMObKTCQ9yl5E6mbpnhtwrtv1MI8Af0i2lpckHUr8sSyJrZmxXHHeZIDWGKRzB0xWW3oQBgbNao1wvfOKFJFeUSkjPmuUR9jEwjvwEExRV3egQaKbjIiXmE8o9L96KqCqDfIkaDrGA2oqfWjXNNmxtYuKETIzpQgEKnMWsFV5gtFhVc6DJRJyxeFk7xn/8EDqxBEkc75Waxo8RFaLHp3ZAcizEfSoPznHkyzFb9/QCFYvwnstva0p/EEzzBLO/7qQONL4q1Al8+sVOa7Ozn89i+h/n1jus5VltwSc/rQDJGng1jOVOXuQH5xaFiDnnvecTy2LyHeE2DG8YCv1RD9kpQ5H3TK6Xtc7BktWUqHdJY2rOWiCsvDihx+a8xws/iBi+aLtz0+KVrzkN2dV0psRWCs3z52d2m35+5ndbnV+Gy/7ch1L3tZBOWGL+1GU5xZnTnDJhcefUneF3RrN1bb5nWV+Q7BRXcOj8Ajm9PlrfK1fMEvw824Vt9ddqNRLYHn2xyWhZfV/F7o1qeHH8VdhVItpaI67dweel9e9F2kb/CkOlbkbzpjFAex6a+cLphhPYfp05fQQ+llcgnqqlFRoroVVWyuLwVWW9SFlPHPsRA0hCyFsBrBV9jojvdbLaRCqm5WBRBIE+Za0tDqbVj/nqx0J+bIBc+28E1wnOH00WHuruM2tCp91ntsWa85+YKdZcbK2M4uGDEEvjMEuLWpWnKHupyZd22NMWPTkSN2+mgfIibbFwmDB+syHvubhTmGpYjkeEpWqSP2Ov7PE/dY9ftHIUAAA='
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$ins=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd()
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
if($t.Contains('GMB_SINIF_SAYIM_V1')){
  Write-Host 'zaten ekli' -ForegroundColor DarkGray
}else{
  $i=$t.IndexOf('    // GMB_VTABLE_RADAR_V1')
  if($i -lt 0){ throw 'V2 marker bulunamadi' }
  Copy-Item $f "$f.bak_sayim_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
  [IO.File]::WriteAllText($f, $t.Insert($i,$ins), (New-Object Text.UTF8Encoding($false)))
  Write-Host 'YAMA OK' -ForegroundColor Green
}
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1
