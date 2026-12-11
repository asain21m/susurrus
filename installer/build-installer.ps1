# Builds the release binaries in build-dist and packs them into dist\Susurrus-Setup-<version>.exe.
# Needs Inno Setup 6.3+ (winget install JRSoftware.InnoSetup) and the same toolchain as build.ps1.
#   .\installer\build-installer.ps1               # build + pack
#   .\installer\build-installer.ps1 -SkipBuild    # pack what is already in build-dist
#   .\installer\build-installer.ps1 -Version 0.2.0
# Formats: VST3, CLAP and Standalone.
param(
    [switch]$SkipBuild,
    [string]$Version     # default: project(VERSION) from CMakeLists.txt
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$buildDir = Join-Path $root "build-dist"
$artefacts = Join-Path $buildDir "VibeFX_artefacts\Release"

if (-not $Version) {
    $m = Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\s*\(\s*\w+\s+VERSION\s+([0-9.]+)'
    if (-not $m) { throw "Could not read the version from CMakeLists.txt; pass -Version." }
    $Version = $m.Matches[0].Groups[1].Value
}

if (-not $SkipBuild) {
    $generator = "Visual Studio 18 2026"
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs2026 = & $vswhere -products * -version "[18.0,19.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    $vs2022 = & $vswhere -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    if (-not $vs2026 -and $vs2022) { $generator = "Visual Studio 17 2022" }
    if (-not $vs2026 -and -not $vs2022) { throw "No MSVC C++ toolset found." }

    # static CRT: users need no Visual C++ Redistributable
    cmake -S $root -B $buildDir -G $generator -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DVIBEFX_AVX2=ON
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }
    cmake --build $buildDir --config Release --parallel
    if ($LASTEXITCODE -ne 0) { throw "Build failed." }
}

foreach ($f in "VST3\Susurrus.vst3\Contents\x86_64-win\Susurrus.vst3", "Standalone\Susurrus.exe") {
    if (-not (Test-Path (Join-Path $artefacts $f))) { throw "Missing $f in $artefacts - build first." }
}

$iscc = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 not found. Install it: winget install JRSoftware.InnoSetup" }

& $iscc /Q "/DAppVersion=$Version" "/DSourceDir=$artefacts" (Join-Path $PSScriptRoot "Susurrus.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed." }

$out = Join-Path $root "dist\Susurrus-Setup-$Version.exe"
Write-Host ""
Write-Host "Installer: $out ($([math]::Round((Get-Item $out).Length / 1MB, 1)) MB)"
