$ErrorActionPreference = 'Stop'
# Render _src/<name>.html to PNG with headless Chrome (DSF 3). Clone of img/1 (SendQ) flat style - needs Pretendard via file://.
# ASCII temp work dir avoids path splitting; a fresh profile per run avoids attaching to a running Chrome.
# Usage: powershell -ExecutionPolicy Bypass -File render.ps1 name[=WxH] ...   (default 1160x560)
$root   = $PSScriptRoot
$chrome = 'C:\Program Files\Google\Chrome\Application\chrome.exe'
$work   = Join-Path $env:TEMP 'dbrt1119-render'
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item (Join-Path $root '_src\*') $work -Recurse -Force

$profiles = @()
foreach ($spec in $args) {
    $parts = $spec -split '='
    $name  = $parts[0]
    $size  = if ($parts.Count -gt 1) { $parts[1] -replace 'x', ',' } else { '1160,560' }
    $prof = Join-Path $env:TEMP ('dbrt1119-prof-' + [guid]::NewGuid().ToString('N'))
    $profiles += $prof
    $out  = Join-Path $work ($name + '.png')
    if (Test-Path $out) { Clear-Content -Path $out -ErrorAction SilentlyContinue }
    $url  = 'file:///' + ($work -replace '\\','/') + '/' + $name + '.html'
    $chromeArgs = @('--headless=new','--disable-gpu','--hide-scrollbars','--allow-file-access-from-files',
                    '--force-device-scale-factor=3', "--window-size=$size", "--user-data-dir=$prof", "--screenshot=$out", $url)
    Start-Process -FilePath $chrome -ArgumentList $chromeArgs -Wait -WindowStyle Hidden
    Get-CimInstance Win32_Process -Filter "Name='chrome.exe'" |
        Where-Object { $_.CommandLine -like "*$prof*" } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Copy-Item $out (Join-Path $root ($name + '.png')) -Force
}
Start-Sleep -Milliseconds 500
foreach ($p in $profiles) { if (Test-Path $p) { Remove-Item $p -Recurse -Force -ErrorAction SilentlyContinue } }
Get-ChildItem (Join-Path $root '*.png') | Select-Object Name, Length, LastWriteTime
