# Makes the files to hand out: dist\overlay-for-gamer-streamlabs-<version>.zip
# and ...-setup.exe, and dist\SHA256SUMS.txt, which the auto update needs.
# Build first (cmake --build --preset windows-x64).
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot\..").Path
$app = "$root\build_x64\app"
$exe = "$app\OverlayForGamerStreamlabs.exe"
if (-not (Test-Path $exe)) { throw "Not built yet: $exe" }
$version = (Get-Item $exe).VersionInfo.ProductVersion
$name = "overlay-for-gamer-streamlabs-$version"

# Old checksums must not stay next to new files if something fails below.
$sums = "$root\dist\SHA256SUMS.txt"
if (Test-Path $sums) { Remove-Item $sums }

# The folder the user gets. Nothing but these files: no .pdb, no logs.
$staging = "$root\build_x64\package\OverlayForGamerStreamlabs"
if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
New-Item -ItemType Directory -Force "$staging\licenses\obs-studio", "$staging\licenses\obs-deps", "$root\dist" | Out-Null
Copy-Item $exe, "$app\*.dll" $staging
Copy-Item "$app\data", "$app\plugin" $staging -Recurse
Copy-Item "$PSScriptRoot\README.txt", "$PSScriptRoot\README-en.txt" $staging
Copy-Item "$root\LICENSE" "$staging\LICENSE.txt"

# Licences of everything that is included.
$main = (Select-String -Path "$root\build_x64\CMakeCache.txt" -Pattern "^OFG_MAIN_DIR:PATH=(.+)$").Matches[0].Groups[1].Value
$obs = (Resolve-Path "$main\.deps\obs-studio-*").Path
$deps = (Resolve-Path "$main\.deps\obs-deps-*-x64\licenses").Path
$licenses = "$staging\licenses"
Copy-Item "$PSScriptRoot\THIRD-PARTY.txt", "$PSScriptRoot\GPL-3.0.txt" $licenses
Copy-Item "$obs\COPYING" "$licenses\obs-studio\COPYING.txt"
Copy-Item "$obs\deps\w32-pthreads\COPYING.LIB" "$licenses\obs-studio\w32-pthreads-COPYING.LIB.txt"
Copy-Item "$obs\deps\json11\LICENSE.txt" "$licenses\obs-studio\json11.txt"
foreach ($part in "FFmpeg", "x264", "srt", "librist", "zlib", "aom", "svt-av1", "libvpx", "opus", "lame", "libogg",
	"libtheora", "libvorbis", "mbedtls", "jansson", "uthash", "simde") {
	Copy-Item "$deps\$part" "$licenses\obs-deps" -Recurse
}
Copy-Item "$root\build_x64\_deps\spout2-src\LICENSE" "$licenses\Spout2.txt"
Copy-Item "$main\build_x64\_deps\sdl3-src\LICENSE.txt" "$licenses\SDL3.txt"
$nanosvg = Get-Content "$main\deps\nanosvg\nanosvg.h" -Raw
$nanosvg.Substring(0, $nanosvg.IndexOf("*/") + 2) | Set-Content "$licenses\nanosvg.txt" -Encoding ASCII

# Only the free skins may be handed out with the app.
$free = (Get-ChildItem "$main\data\skins" -Directory).Name | Sort-Object
$packed = (Get-ChildItem "$staging\plugin\overlay-for-gamer\skins" -Directory).Name | Sort-Object
if (Compare-Object $free $packed) { throw "The packed skins are not exactly the free skins of the main project." }

$zip = "$root\dist\$name.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $staging -DestinationPath $zip
Write-Host "zip:       $zip"

$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") |
	Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 was not found, so only the zip was made." }
& $iscc /Q "/DAppVersion=$version" "/DStagingDir=$staging" "/DOutputDir=$root\dist" "$PSScriptRoot\installer.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)." }
Write-Host "installer: $root\dist\$name-setup.exe"

# The form of sha256sum: UTF-8 without BOM, LF, lower case, two spaces.
$lines = foreach ($file in "$name-setup.exe", "$name.zip") {
	(Get-FileHash "$root\dist\$file" -Algorithm SHA256).Hash.ToLowerInvariant() + "  $file`n"
}
[IO.File]::WriteAllText($sums, -join $lines, (New-Object Text.UTF8Encoding $false))
Write-Host "checksums: $sums"
