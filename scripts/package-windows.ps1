<#
.SYNOPSIS
    Builds RDM in Release mode on Windows, runs CTest, deploys Qt 6 runtime DLLs,
    generates native messaging manifests, and packages dist/RDM-Setup.exe via NSIS.
#>
[CmdletBinding()]
param(
    [string]$Version = "0.1.0",
    [string]$Preset = "windows-release",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDir = Join-Path $RepoRoot "build\$Preset"
$StageDir = Join-Path $RepoRoot "build\stage-windows"
$DistDir = Join-Path $RepoRoot "dist"

Write-Host "==> Configuring CMake preset: $Preset"
cmake --preset $Preset

Write-Host "==> Building RDM ($Version)"
cmake --build --preset $Preset --parallel

if (-not $SkipTests) {
    Write-Host "==> Running automated CTest suite"
    ctest --preset $Preset --output-on-failure
}

Write-Host "==> Staging Windows distribution in $StageDir"
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "manifests") | Out-Null
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null

cmake --install $BuildDir --prefix $StageDir

# Flatten bin/ contents into install root so rdm.exe and rdm-native-host.exe sit beside Qt DLLs
$BinDir = Join-Path $StageDir "bin"
if (Test-Path $BinDir) {
    Copy-Item -Path (Join-Path $BinDir "*") -Destination $StageDir -Force
    Remove-Item -Recurse -Force $BinDir
}

# Deploy Qt 6 runtime plugins and DLLs
$WinDeployQt = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
if ($null -ne $WinDeployQt) {
    Write-Host "==> Running windeployqt on rdm.exe"
    & $WinDeployQt.Source --release --no-translations (Join-Path $StageDir "rdm.exe")
} else {
    Write-Warning "windeployqt.exe not found in PATH; ensure Qt 6 DLLs are bundled before shipping."
}

# Copy browser extensions
Copy-Item -Path (Join-Path $RepoRoot "extensions") -Destination (Join-Path $StageDir "extensions") -Recurse -Force
Copy-Item -Path (Join-Path $RepoRoot "LICENSE") -Destination $StageDir -Force

# Generate native messaging host manifests referencing installed rdm-native-host.exe
$HostPath = '$INSTDIR\\rdm-native-host.exe'
$ChromeManifest = @{
    name = "org.rdm.native_host"
    description = "RDM Rapid Download Manager Native Messaging Host"
    path = "C:\\Program Files\\RDM\\rdm-native-host.exe"
    type = "stdio"
    allowed_origins = @("chrome-extension://rdmextensionidplaceholder0000000/")
} | ConvertTo-Json -Depth 4
Set-Content -Path (Join-Path $StageDir "manifests\chrome_org.rdm.native_host.json") -Value $ChromeManifest -Encoding UTF8
Set-Content -Path (Join-Path $StageDir "manifests\edge_org.rdm.native_host.json") -Value $ChromeManifest -Encoding UTF8

$FirefoxManifest = @{
    name = "org.rdm.native_host"
    description = "RDM Rapid Download Manager Native Messaging Host"
    path = "C:\\Program Files\\RDM\\rdm-native-host.exe"
    type = "stdio"
    allowed_extensions = @("rdm-extension@rdm.org")
} | ConvertTo-Json -Depth 4
Set-Content -Path (Join-Path $StageDir "manifests\firefox_org.rdm.native_host.json") -Value $FirefoxManifest -Encoding UTF8

$Makensis = Get-Command makensis.exe -ErrorAction SilentlyContinue
if ($null -eq $Makensis) {
    throw "NSIS (makensis.exe) is required to build RDM-Setup.exe."
}

Write-Host "==> Building dist/RDM-Setup.exe with NSIS"
& $Makensis.Source "/DPRODUCT_VERSION=$Version" (Join-Path $RepoRoot "packaging\windows\rdm.nsi")

Write-Host "==> Packaged successfully: $(Join-Path $DistDir 'RDM-Setup.exe')"
