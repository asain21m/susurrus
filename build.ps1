# Builds Susurrus (VST3 + Standalone) in Release.
# Requires Visual Studio 2026/2022 with the "Desktop development with C++" workload, and CMake.
param(
    [string]$Config = "Release",
    [switch]$Install   # copy the VST3 to C:\Program Files\Common Files\VST3 (needs admin)
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$generator = "Visual Studio 18 2026"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs2022 = & $vswhere -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
$vs2026 = & $vswhere -products * -version "[18.0,19.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
if (-not $vs2026 -and $vs2022) { $generator = "Visual Studio 17 2022" }
if (-not $vs2026 -and -not $vs2022) {
    Write-Error "No MSVC C++ toolset found. Install the 'Desktop development with C++' workload in Visual Studio Installer."
}

cmake -S . -B build -G $generator -A x64
cmake --build build --config $Config --parallel

$vst3 = Join-Path $PSScriptRoot "build\VibeFX_artefacts\$Config\VST3\Susurrus.vst3"
$exe  = Join-Path $PSScriptRoot "build\VibeFX_artefacts\$Config\Standalone\Susurrus.exe"
Write-Host ""
Write-Host "VST3:       $vst3"
Write-Host "Standalone: $exe"

if ($Install) {
    $dest = "C:\Program Files\Common Files\VST3"
    Copy-Item $vst3 $dest -Recurse -Force
    Write-Host "Installed to $dest"
}
