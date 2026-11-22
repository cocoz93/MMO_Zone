# Rebuild prototype PNGs from HTML sources. ASCII only.
$dir = $PSScriptRoot

$chrome = "C:\Program Files\Google\Chrome\Application\chrome.exe"
if (-not (Test-Path $chrome)) { $chrome = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe" }
if (-not (Test-Path $chrome)) { throw "Chrome/Edge not found" }

$targets = @(
  @{ n = "draft_1_blueprint"; w = 1140; h = 620 },
  @{ n = "draft_2_spatial_map"; w = 1160; h = 640 },
  @{ n = "draft_3_calc_spawn_minimal"; w = 1140; h = 580 }
)

$render     = Join-Path $env:TEMP "ig-render-drafts"
$profileDir = Join-Path $env:TEMP ("ig-prof-" + [Guid]::NewGuid().ToString('N').Substring(0,8))
if (Test-Path $render) { Remove-Item $render -Recurse -Force }
New-Item -ItemType Directory -Path $render -Force | Out-Null
Copy-Item (Join-Path $dir "*.html") $render -Force
Copy-Item (Join-Path $dir "fonts") $render -Recurse -Force

foreach ($t in $targets) {
  $html = Join-Path $render ($t.n + ".html")
  $png  = Join-Path $render ($t.n + ".png")
  $url  = "file:///" + ($render -replace '\\','/') + "/" + $t.n + ".html"
  $chromeArgs = @(
    '--headless=new','--disable-gpu','--hide-scrollbars','--allow-file-access-from-files',
    "--user-data-dir=$profileDir",'--force-device-scale-factor=3',
    "--screenshot=$png","--window-size=$($t.w),$($t.h)",$url
  )
  Start-Process -FilePath $chrome -ArgumentList $chromeArgs -NoNewWindow -Wait
  if (-not (Test-Path $png)) { throw "render failed: $($t.n)" }
  Copy-Item $png (Join-Path $dir ("..\" + $t.n + ".png")) -Force
  Write-Host "built ..\$($t.n).png"
}
Remove-Item $render -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item $profileDir -Recurse -Force -ErrorAction SilentlyContinue
