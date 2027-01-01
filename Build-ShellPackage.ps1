# Run once on the DEVELOPER machine (not on end users' machines), before compiling Arkiv.iss.
# Requires the Windows 10/11 SDK (makeappx.exe + signtool.exe) and a Release build of the project.
#
# Reads:
#   AppxManifest.xml                          (project root; Identity Publisher="CN=Arkiva")
#   Assets\linux\hicolor\256x256\apps\arkiv.png & arkiv-48.png   (logos referenced by the manifest)
#   <BuildDir>\ArkivShell.dll                 (built by the ArkivShell CMake target)
# Produces (same layout the old Arkiva scripts used):
#   Arkiv.ShellExtension\package\             (manifest + Assets, packed into the msix)
#   Arkiv.ShellExtension\ArkivShell.dll
#   Arkiv.ShellExtension\Arkiv.Shell.msix     (signed)
#   Arkiv.ShellExtension\Arkiva.cer

param(
    [string]$BuildDir = (Join-Path $PSScriptRoot 'out\build\x64-release')
)

$ErrorActionPreference = 'Stop'
$ext      = Join-Path $PSScriptRoot 'Arkiv.ShellExtension'
$pkgDir   = Join-Path $ext 'package'
$msix     = Join-Path $ext 'Arkiv.Shell.msix'
$cer      = Join-Path $ext 'Arkiva.cer'
$pfx      = Join-Path $ext 'Arkiva.pfx'
$subject  = 'CN=Arkiva'                       # must equal Publisher in AppxManifest.xml
$rng      = [System.Security.Cryptography.RandomNumberGenerator]::Create()
$pwdBytes = New-Object byte[] 32
$rng.GetBytes($pwdBytes)
$rng.Dispose()
$pfxPlain = [BitConverter]::ToString($pwdBytes).Replace('-', '')
$pfxPass  = ConvertTo-SecureString $pfxPlain -AsPlainText -Force

function Find-SdkTool($name) {
    $hit = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter $name -ErrorAction SilentlyContinue |
           Where-Object { $_.FullName -match '\\x64\\' } |
           Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $hit) { throw "$name not found. Install the Windows SDK." }
    $hit.FullName
}

# 0) Stage the package folder and the DLL
$dll = Join-Path $BuildDir 'ArkivShell.dll'
if (-not (Test-Path $dll)) { throw "Missing $dll. Build the Release preset first (ARKIV_BUILD_SHELL_EXTENSION=ON)." }
$pkgPngDir = Join-Path $pkgDir 'Assets\png'
if (Test-Path $pkgDir) { Remove-Item $pkgDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $pkgPngDir | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'AppxManifest.xml') $pkgDir -Force
Copy-Item (Join-Path $PSScriptRoot 'Assets\linux\hicolor\256x256\apps\arkiv.png') (Join-Path $pkgPngDir 'arkiv-256.png') -Force
Copy-Item (Join-Path $PSScriptRoot 'Assets\linux\hicolor\48x48\apps\arkiv.png')  (Join-Path $pkgPngDir 'arkiv-48.png') -Force
Copy-Item $dll (Join-Path $ext 'ArkivShell.dll') -Force

# 1) Certificate (created once, then reused)
$cert = Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject } | Select-Object -First 1
if (-not $cert) {
    $cert = New-SelfSignedCertificate -Type Custom -Subject $subject -KeyUsage DigitalSignature `
        -FriendlyName 'Arkiva' -CertStoreLocation Cert:\CurrentUser\My `
        -NotAfter (Get-Date).AddYears(10) `
        -TextExtension @('2.5.29.37={text}1.3.6.1.6.0.7.3.3', '2.5.29.19={text}')
}
Export-Certificate    -Cert $cert -FilePath $cer | Out-Null
Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $pfxPass | Out-Null

# 2) Pack (/nv because Arkiv.exe lives outside the package: sparse package)
if (Test-Path $msix) { Remove-Item $msix -Force }
& (Find-SdkTool 'makeappx.exe') pack /d $pkgDir /p $msix /nv
if ($LASTEXITCODE) { throw 'makeappx failed' }

# 3) Sign
& (Find-SdkTool 'signtool.exe') sign /fd SHA256 /f $pfx /p $pfxPlain $msix
if ($LASTEXITCODE) { throw 'signtool failed' }

Write-Host "Done: $msix" -ForegroundColor Green




