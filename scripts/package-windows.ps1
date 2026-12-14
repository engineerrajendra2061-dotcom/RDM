<#
.SYNOPSIS
    Builds RDM in Release mode on Windows (MSVC + Ninja), runs CTest, bundles
    Qt 6 + vcpkg runtime DLLs, and packages dist/RDM-Setup.exe via NSIS.
#>
[CmdletBinding()]
param(
    [string]$Version = "0.1.0",
    [string]$Preset = "windows-release",
    [string]$ToolchainFile = "",
    [string]$QtPrefix = "",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false

function Invoke-Checked {
    param(
        [Parameter(Mandatory = $true)][string]$Exe,
        [string[]]$Arguments = @()
    )
    Write-Host "    > $Exe $($Arguments -join ' ')"
    $OutputLines = New-Object System.Collections.Generic.List[string]
    & $Exe @Arguments 2>&1 | ForEach-Object {
        $line = $_.ToString()
        Write-Host $line
        $OutputLines.Add($line)
    }
    if ($LASTEXITCODE -ne 0) {
        $Interesting = $OutputLines | Where-Object {
            $_ -match '(error |ERROR|FAILED|fatal|LNK\d+|C\d{4}|Could NOT find|CMake Error|Expected:|Actual:)'
        } | Select-Object -Last 15
        if ($null -eq $Interesting -or $Interesting.Count -eq 0) {
            $Interesting = $OutputLines | Select-Object -Last 15
        }
        $Summary = ($Interesting -join " | ")
        if ($Summary.Length -gt 1500) {
            $Summary = $Summary.Substring(0, 1500)
        }
        Write-Host "::error::$Exe failed (exit $LASTEXITCODE): $Summary"
        throw "Command failed with exit code ${LASTEXITCODE}: $Exe $($Arguments -join ' ')"
    }
}

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDir = Join-Path $RepoRoot "build\$Preset"
$StageDir = Join-Path $RepoRoot "build\stage-windows"
$DistDir = Join-Path $RepoRoot "dist"

# Auto-detect vcpkg toolchain if not passed explicitly
if ([string]::IsNullOrWhiteSpace($ToolchainFile)) {
    if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_TOOLCHAIN_FILE) -and (Test-Path $env:CMAKE_TOOLCHAIN_FILE)) {
        $ToolchainFile = $env:CMAKE_TOOLCHAIN_FILE
    } elseif (-not [string]::IsNullOrWhiteSpace($env:VCPKG_INSTALLATION_ROOT)) {
        $Candidate = Join-Path $env:VCPKG_INSTALLATION_ROOT "scripts\buildsystems\vcpkg.cmake"
        if (Test-Path $Candidate) {
            $ToolchainFile = $Candidate
        }
    }
}

# Auto-detect Qt prefix if not passed explicitly
if ([string]::IsNullOrWhiteSpace($QtPrefix)) {
    if (-not [string]::IsNullOrWhiteSpace($env:QT_ROOT_DIR) -and (Test-Path $env:QT_ROOT_DIR)) {
        $QtPrefix = $env:QT_ROOT_DIR
    } elseif (-not [string]::IsNullOrWhiteSpace($env:Qt6_DIR) -and (Test-Path $env:Qt6_DIR)) {
        $QtPrefix = $env:Qt6_DIR
    }
}

# Ensure vcpkg runtime DLLs and Qt bin are on PATH during build (gtest_discover_tests) and CTest
$VcpkgBinDir = ""
if (-not [string]::IsNullOrWhiteSpace($env:VCPKG_INSTALLATION_ROOT)) {
    $CandidateBin = Join-Path $env:VCPKG_INSTALLATION_ROOT "installed\x64-windows\bin"
    if (Test-Path $CandidateBin) {
        $VcpkgBinDir = $CandidateBin
        $env:PATH = "$VcpkgBinDir;$env:PATH"
    }
}
if (-not [string]::IsNullOrWhiteSpace($QtPrefix)) {
    $QtBinDir = Join-Path $QtPrefix "bin"
    if (Test-Path $QtBinDir) {
        $env:PATH = "$QtBinDir;$env:PATH"
    }
}

Push-Location $RepoRoot
try {
    Write-Host "==> Configuring CMake preset: $Preset (QtPrefix=$QtPrefix)"
    $ConfigureArgs = @("--preset", $Preset)
    if (-not [string]::IsNullOrWhiteSpace($ToolchainFile)) {
        $ConfigureArgs += "-DCMAKE_TOOLCHAIN_FILE=$ToolchainFile"
        $ConfigureArgs += "-DVCPKG_TARGET_TRIPLET=x64-windows"
    }
    if (-not [string]::IsNullOrWhiteSpace($QtPrefix)) {
        $ConfigureArgs += "-DCMAKE_PREFIX_PATH=$QtPrefix"
    }
    Invoke-Checked -Exe "cmake" -Arguments $ConfigureArgs

    Write-Host "==> Building RDM ($Version)"
    Invoke-Checked -Exe "cmake" -Arguments @("--build", "--preset", $Preset, "--parallel")

    if (-not $SkipTests) {
        Write-Host "==> Running automated CTest suite"
        $env:QT_QPA_PLATFORM = "offscreen"
        Invoke-Checked -Exe "ctest" -Arguments @("--preset", $Preset, "--output-on-failure")
    }

    Write-Host "==> Staging Windows distribution in $StageDir"
    if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
    New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "manifests") | Out-Null
    New-Item -ItemType Directory -Force -Path $DistDir | Out-Null

    Invoke-Checked -Exe "cmake" -Arguments @("--install", $BuildDir, "--prefix", $StageDir)

    # Flatten bin/ contents into install root so rdm.exe and rdm-native-host.exe sit beside runtime DLLs
    $BinDir = Join-Path $StageDir "bin"
    if (Test-Path $BinDir) {
        Copy-Item -Path (Join-Path $BinDir "*") -Destination $StageDir -Force
        Remove-Item -Recurse -Force $BinDir
    }

    foreach ($RequiredExe in @("rdm.exe", "rdm-native-host.exe")) {
        if (-not (Test-Path (Join-Path $StageDir $RequiredExe))) {
            throw "Missing expected binary in staging directory: $RequiredExe"
        }
    }

    # Bundle native dependency DLLs (libcurl, OpenSSL, sqlite3, zlib, etc.) from vcpkg and build output
    if (-not [string]::IsNullOrWhiteSpace($VcpkgBinDir)) {
        Write-Host "==> Bundling vcpkg runtime DLLs from $VcpkgBinDir"
        Get-ChildItem -Path $VcpkgBinDir -Filter "*.dll" | Where-Object {
            $_.Name -notmatch '^(gtest|gmock)'
        } | ForEach-Object {
            Copy-Item -Path $_.FullName -Destination $StageDir -Force
        }
    }

    $AppBuildDir = Join-Path $BuildDir "src\app"
    if (Test-Path $AppBuildDir) {
        Get-ChildItem -Path $AppBuildDir -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
            Copy-Item -Path $_.FullName -Destination $StageDir -Force
        }
    }

    # Deploy Qt 6 runtime plugins, SVG support, and compiler runtime DLLs
    $WinDeployQt = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
    if ($null -eq $WinDeployQt -and -not [string]::IsNullOrWhiteSpace($QtPrefix)) {
        $CandidateWdq = Join-Path $QtPrefix "bin\windeployqt.exe"
        if (Test-Path $CandidateWdq) {
            $WinDeployQt = Get-Command $CandidateWdq
        }
    }
    if ($null -ne $WinDeployQt) {
        Write-Host "==> Running windeployqt on rdm.exe"
        Invoke-Checked -Exe $WinDeployQt.Source -Arguments @(
            "--release",
            "--no-translations",
            "--no-compiler-runtime",
            (Join-Path $StageDir "rdm.exe")
        )
    } else {
        throw "windeployqt.exe not found in PATH or QtPrefix; cannot produce standalone Windows installer."
    }

    # Bundle MSVC C++ runtime DLLs directly for standalone end-user execution
    foreach ($RuntimeDll in @(
        "vcruntime140.dll",
        "vcruntime140_1.dll",
        "msvcp140.dll",
        "msvcp140_1.dll",
        "msvcp140_2.dll"
    )) {
        $SysDll = Join-Path "C:\Windows\System32" $RuntimeDll
        if (Test-Path $SysDll) {
            Copy-Item -Path $SysDll -Destination $StageDir -Force
        }
    }

    # Copy browser extensions (Chrome, Brave, Edge, Firefox) and build ready-to-install Firefox XPI inside installer
    $ShareDir = Join-Path $StageDir "share"
    if (Test-Path $ShareDir) { Remove-Item -Recurse -Force $ShareDir }
    $StageExtDir = Join-Path $StageDir "extensions"
    if (Test-Path $StageExtDir) { Remove-Item -Recurse -Force $StageExtDir }
    Copy-Item -Path (Join-Path $RepoRoot "extensions") -Destination $StageExtDir -Recurse -Force
    $FirefoxExtSrc = Join-Path $RepoRoot "extensions\firefox"
    if (Test-Path $FirefoxExtSrc) {
        $FirefoxZipTmp = Join-Path $StageExtDir "rdm-firefox.zip"
        $FirefoxXpiOut = Join-Path $StageExtDir "rdm-firefox.xpi"
        Compress-Archive -Path (Join-Path $FirefoxExtSrc "*") -DestinationPath $FirefoxZipTmp -Force
        Move-Item -Path $FirefoxZipTmp -Destination $FirefoxXpiOut -Force
    }
    Copy-Item -Path (Join-Path $RepoRoot "LICENSE") -Destination $StageDir -Force

    # Locate NSIS compiler
    $Makensis = Get-Command makensis.exe -ErrorAction SilentlyContinue
    if ($null -eq $Makensis) {
        foreach ($Fallback in @(
            "C:\Program Files (x86)\NSIS\makensis.exe",
            "C:\Program Files\NSIS\makensis.exe"
        )) {
            if (Test-Path $Fallback) {
                $Makensis = Get-Command $Fallback
                break
            }
        }
    }
    if ($null -eq $Makensis) {
        throw "NSIS (makensis.exe) is required to build RDM-Setup.exe."
    }

    Write-Host "==> Building dist/RDM-Setup.exe with NSIS"
    Invoke-Checked -Exe $Makensis.Source -Arguments @(
        "/DPRODUCT_VERSION=$Version",
        (Join-Path $RepoRoot "packaging\windows\rdm.nsi")
    )

    $OutInstaller = Join-Path $DistDir "RDM-Setup.exe"
    if (-not (Test-Path $OutInstaller)) {
        throw "Expected installer was not created: $OutInstaller"
    }
    $SizeMB = [math]::Round((Get-Item $OutInstaller).Length / 1MB, 2)
    Write-Host "==> Packaged successfully: $OutInstaller ($SizeMB MB)"
}
finally {
    Pop-Location
}
