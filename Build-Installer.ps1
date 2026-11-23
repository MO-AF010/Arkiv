param(
    [switch]$Clean,
    [switch]$Run
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Root)) { $Root = (Get-Location).Path }
Set-Location $Root

function Write-Step([string]$msg) {
    Write-Host "`n==> $msg" -ForegroundColor Cyan
}

# 1. تهيئة بيئة المترجم لـ 64-بت (x64) تلقائياً
Write-Step "1/5: Configuring 64-bit Visual Studio C++ Environment..."
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vsWhere) {
    $vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if ($vsPath -and (Test-Path "$vsPath\Common7\Tools\Launch-VsDevShell.ps1")) {
    & "$vsPath\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
}

# 2. إعداد وبناء نواة البرنامج الرئيسية (Arkiv.exe)
Write-Step "2/5: Building Arkiv C++ Core (x64-Release)..."
$
buildDir = Join-Path $Root "out\build\x64-release"
if ($Clean -and (Test-Path $buildDir)) {
    Remove-Item -Recurse -Force $buildDir
}

if (Test-Path (Join-Path $Root "Arkiv.rc")) {
    (Get-Item (Join-Path $Root "Arkiv.rc")).LastWriteTime = Get-Date
}

$vcpkgCandidates = @(
    $(if ($vsPath) { "$vsPath\VC\vcpk









g\scripts\buildsystems\vcpkg.cmake" }),
    "C:\vcpkg\scripts\buildsystems\vcpkg.cmake",
    "$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake",
    "$env:USERPROFILE\vcpkg\scripts\buildsystems\vcpkg.cmake"
) | Where-Object { $_ -and (Test-Path $_) }

$vcpkgFile = $vcpkgCandidates | Select-Object -First 1







if (!(Test-Path (Join-Path $buildDir "build.ninja"))) {
    if ($vcpkgFile) {
        cmake -B $buildDir -S $Root -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_TOOLCHAIN_FILE=$vcpkgFile" -DVCPKG_TARGET_TRIPLET=x64-windows-static
 




   } else {
        cmake --preset x64-release
    }
    if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed." }
}






cmake --build $buildDir --config Release
if ($LASTEXITCODE -ne 0 -or !(Test-Path (Join-Path $buildDir "Arkiv.exe"))) {
    throw "C++ build failed: Arkiv.exe was not generated."
}





# 3. بناء وتوقيع حزمة قائمة السياق لـ Windows 11 (MSIX)
Write-Step "3/5: Building & Signing Windows 11 Shell Extension (MSIX)..."
$



shellScript = Join-Path $Root "Build-ShellPackage.ps1"
if (Test-Path $shellScript) {
    powershell -ExecutionPolicy Bypass -File $shellScript
 


   if ($LASTEXITCODE -ne 0) { throw "MSIX Shell Extension build failed." }
}

#


 4. تجميع محرك التثبيت الداخلي عبر Inno Setup
Write-Step "4/5: Compiling Inno Setup Core Installer..."
$iscc = @(
 


   "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "${env:Pro

gramFiles}\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1



if (!$iscc) { throw "Inno Setup 6 (ISCC.exe) was not found." }
&

 $iscc (Join-Path $Root "Arkiv.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup compilation failed." }



# 5. بناء وتغليف المثبّت النهائي بواجهة WPF الحديثة
W

rite-Step "5/5: Publishing Final WPF Setup Executable..."
Get-Process -Name "ArkivSetup" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
R

emove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $Root "ArkivSetupUI\bin"), (Join-Path $Root "ArkivSetupUI\obj")

$

outRelease = Join-Path $Root "installer\release"
dotnet publish (Join-Path $Root "ArkivSetupUI\ArkivSetupUI.csproj") -c Release -r win-x64 -o $outRelease
i

f ($LASTEXITCODE -ne 0) { throw "WPF Setup publish failed." }

$

finalExe = Join-Path $outRelease "ArkivSetup.exe"
Write-Host "`n==========================================" -ForegroundColor Green
W

rite-Host "BUILD SUCCEEDED!" -ForegroundColor Green
Write-Host "Final Installer: $finalExe" -ForegroundColor Yellow
W

rite-Host "==========================================" -ForegroundColor Green

i

f ($Run) {
    Start-Process $finalExe
}

