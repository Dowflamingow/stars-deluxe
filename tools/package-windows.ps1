# package-windows.ps1 [-Version V] [-Plugin path.3gx]: a portable Windows build of Stars Deluxe in
# dist/ (git-ignored). Takes the self-built azahar.exe (emulator/README.md, "Desktop (Windows)
# build"), bundles Qt (windeployqt, incl. the Qt Multimedia backend for the title theme), adds the
# HD font, the title logo, the title theme and the plugin next to the exe (stars_overlay.cpp looks
# beside the executable first), and zips it.
param(
    [string]$Version = "0.1.0-beta.2",
    [string]$Plugin = ""
)
$ErrorActionPreference = "Stop"
$R = Split-Path -Parent $PSScriptRoot
Set-Location $R
$B = ".local/azahar-win-build"
$Src = ".local/azahar-src"
$Out = "dist/StarsDeluxe-$Version-windows"
$Zip = "dist/StarsDeluxe-$Version-windows.zip"
function Die($m) { Write-Error "package-windows: $m"; exit 1 }

$exe = Get-ChildItem -Path "$B/bin" -Recurse -Filter azahar.exe | Select-Object -First 1
if (-not $exe) { Die "no azahar.exe under $B/bin (build it first)" }
if (-not $Plugin) {
    if (Test-Path plugin/usum-onescreen.3gx) { $Plugin = "plugin/usum-onescreen.3gx" }
    else { $Plugin = ".local/release/usum-onescreen-$Version.3gx" }
}
if (-not (Test-Path $Plugin)) { Die "no plugin at $Plugin (build it, or download it from the release)" }

Remove-Item -Recurse -Force $Out, $Zip -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Out | Out-Null
# Everything the build put next to the exe (Qt and SDL DLLs, plug-in folders).
Copy-Item -Recurse "$($exe.DirectoryName)/*" $Out
Rename-Item "$Out/azahar.exe" "Stars Deluxe.exe"
Get-ChildItem $Out -Include *.pdb, *.ilk, *.lib, *.exp -Recurse | Remove-Item -Force

# Azahar's build already deploys Qt into bin/Release (plugins/ + qt.conf); windeployqt only fills gaps.
$deploy = if (Test-Path "$Out/qt.conf") { $null } else { Get-ChildItem -Path "$B/externals/qt" -Recurse -Filter windeployqt.exe -ErrorAction SilentlyContinue | Select-Object -First 1 }
if ($deploy) {
    & $deploy.FullName --release --no-translations --no-compiler-runtime "$Out/Stars Deluxe.exe" | Out-Null
    if ($LASTEXITCODE -ne 0) { Die "windeployqt failed" }
}
# The Visual C++ runtime, app-local, so it starts on a PC without the VC++ Redistributable.
$vs = & "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -property installationPath
$crt = Get-ChildItem "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory -ErrorAction SilentlyContinue |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { Die "no VC++ runtime in $vs/VC/Redist (install the VS C++ workload)" }
Copy-Item "$($crt.FullName)/*.dll" $Out
# The title theme is decoded and played through Qt Multimedia: its backend plugin must be in.
if (-not (Get-ChildItem "$Out/multimedia", "$Out/plugins/multimedia" -Filter *.dll -ErrorAction SilentlyContinue)) {
    Die "no Qt Multimedia plugin bundled (title theme)"
}

Copy-Item art/logo/stars-deluxe-logo.png "$Out/title-logo.png"
Copy-Item art/music/stars-deluxe-title.m4a "$Out/title-theme.m4a"
Copy-Item "$Src/src/android/app/src/main/assets/fonts/Nunito.ttf" "$Out/Nunito.ttf"
Copy-Item $Plugin "$Out/usum-onescreen.3gx"
# The menu translations (but en.json: English is built into the plugin); the app installs them
# into the plugin folder's lang/ (stars_overlay.cpp InstallBundledLang).
New-Item -ItemType Directory -Force "$Out/lang" | Out-Null
Get-ChildItem plugin/lang/*.json -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne "en.json" } | ForEach-Object { Copy-Item $_.FullName "$Out/lang/" }

Copy-Item LICENSE "$Out/LICENSE-StarsDeluxe.txt"
Copy-Item docs/PLAYING.md "$Out/PLAYING.md"
New-Item -ItemType Directory -Force "$Out/licenses" | Out-Null
Copy-Item licenses/* "$Out/licenses/"
Copy-Item plugin/THIRD-PARTY.md "$Out/licenses/THIRD-PARTY.md"

Compress-Archive -Path $Out -DestinationPath $Zip
"package-windows: $Zip ({0:N1} MB)" -f ((Get-Item $Zip).Length / 1MB)
