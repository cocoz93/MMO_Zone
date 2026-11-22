# Rebuild zone_assign_drafts_v2 HTML->PNG. ASCII only.
$dir = $PSScriptRoot

$chrome = "C:\Program Files\Google\Chrome\Application\chrome.exe"
if (-not (Test-Path $chrome)) { $chrome = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe" }
if (-not (Test-Path $chrome)) { throw "Chrome/Edge not found" }

$targets = @(
  @{ n = "v2_1_number_space_line"; w = 1140; h = 520; dsf = 3 },
  @{ n = "v2_2_channel_fill_reuse"; w = 1140; h = 500; dsf = 3 },
  @{ n = "v2_3_zone_move_simple";  w = 1140; h = 490; dsf = 3 },
  @{ n = "v2_4_reading_map";       w = 1140; h = 500; dsf = 3 }
)

$render     = Join-Path $env:TEMP "ig-render-zav2"
$profileDir = Join-Path $env:TEMP ("ig-prof-" + [Guid]::NewGuid().ToString('N').Substring(0,8))
if (Test-Path $render) { Remove-Item $render -Recurse -Force }
New-Item -ItemType Directory -Path $render -Force | Out-Null
Copy-Item (Join-Path $dir "*.html") $render -Force
Copy-Item (Join-Path $dir "fonts")  $render -Recurse -Force

foreach ($t in $targets) {
  $png = Join-Path $render ($t.n + ".png")
  $url = "file:///" + ($render -replace '\\','/') + "/" + $t.n + ".html"
  $chromeArgs = @(
    '--headless=new','--disable-gpu','--hide-scrollbars','--allow-file-access-from-files',
    "--user-data-dir=$profileDir","--force-device-scale-factor=$($t.dsf)",
    "--screenshot=$png","--window-size=$($t.w),$($t.h)",$url
  )
  Start-Process -FilePath $chrome -ArgumentList $chromeArgs -NoNewWindow -Wait
  if (-not (Test-Path $png)) { throw "render failed: $($t.n)" }
  Copy-Item $png (Join-Path $dir ("..\" + $t.n + ".png")) -Force
  Write-Host "built ..\$($t.n).png"
}
Remove-Item $render -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item $profileDir -Recurse -Force -ErrorAction SilentlyContinue
