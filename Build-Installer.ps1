param(
    [switch]$Clean,
    [switch]$Run
)

$ErrorActionPreference = "Stop"
$Root = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
Set-Location $Root

function Step([string]$m) { Write-Host "`n==> $m" -ForegroundColor Cyan }

Step "1/5: Configuring 64-bit Visual Studio C++ Environment..."
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vsWhere) {
    $vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if ($vsPath -and (Test-Path "$vsPath\Common7\Tools\Launch-VsDevShell.ps1")) {
    & "$vsPath\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
}

Step "2/5: Building Arkiv C++ Core (x64-Release)..."
$buildDir = Join-Path $Root "out\build\x64-release"
if ($Clean -and (Test-Path $buildDir)) { Remove-Item -Recurse -Force $buildDir }
if (Test-Path "$Root\Arkiv.rc") { (Get-Item "$Root\Arkiv.rc").LastWriteTime = Get-Date }

$vcpkg = @(
    $(if ($vsPath) { "$vsPath\VC\vcpkg\scripts\buildsystems\vcpkg.cmake" }),
    "C:\vcpkg\scripts\buildsystems\vcpkg.cmake",
    "$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake",
    "$env:USERPROFILE\vcpkg\scripts\buildsystems\vcpkg.cmake"
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1

if (!(Test-Path "$buildDir\build.ninja")) {
    if ($vcpkg) {
        cmake -B $buildDir -S $Root -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_TOOLCHAIN_FILE=$vcpkg" -DVCPKG_TARGET_TRIPLET=x64-windows-static
    } else {
        cmake --preset x64-release
    }
    if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed." }
}

cmake --build $buildDir --config Release
if ($LASTEXITCODE -ne 0 -or !(Test-Path "$buildDir\Arkiv.exe")) { throw "C++ build failed." }

Step "3/5: Building & Signing Windows 11 Shell Extension (MSIX)..."
if (Test-Path "$Root\Build-ShellPackage.ps1") {
    powershell -ExecutionPolicy Bypass -File "$Root\Build-ShellPackage.ps1"
    if ($LASTEXITCODE -ne 0) { throw "MSIX build failed." }
}

Step "4/5: Compiling Inno Setup Core Installer..."
$iscc = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles}\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1

if (!$iscc) { throw "ISCC.exe not found." }
& $iscc "$Root\Arkiv.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed." }

$verMatch = Select-String -Path "$Root\Arkiv.iss" -Pattern '#define AppVersion "([^"]+)"'
$ver = if ($verMatch) { $verMatch.Matches[0].Groups[1].Value } else { "1.6.0" }
Copy-Item (Join-Path $Root "installer\ArkivSetup-$ver.exe") (Join-Path $Root "installer\ArkivSetupCore.exe") -Force

Step "5/5: Publishing Final WPF Setup Executable..."
Get-Process -Name "ArkivSetup" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue "$Root\ArkivSetupUI\bin", "$Root\ArkivSetupUI\obj"

$outRelease = Join-Path $Root "installer\release"
dotnet publish "$Root\ArkivSetupUI\ArkivSetupUI.csproj" -c Release -r win-x64 -o $outRelease
if ($LASTEXITCODE -ne 0) { throw "WPF publish failed." }

$finalExe = Join-Path $Root "installer\ArkivSetup-$ver.exe"
Copy-Item (Join-Path $outRelease "ArkivSetup.exe") $finalExe -Force
Write-Host "`nBUILD SUCCEEDED: $finalExe" -ForegroundColor Green
if ($Run) { Start-Process $finalExe }
