# Pasang distro WSL2 Ubuntu untuk build basara3-nx (sekali per PC), lalu
# jalankan tools/setup-wsl.sh di dalamnya (paket apt, devkitPro, .NET 8,
# toolkit nx-mod + patch, UAM, wiinx-disc).
#
#   powershell -ExecutionPolicy Bypass -File tools\install-wsl.ps1 [-Location D:\WSL\Ubuntu] [-User arya]
#
# Sebelumnya (butuh admin, lalu restart Windows):
#   winget install --id Microsoft.WSL --source winget
#   dism /online /enable-feature /featurename:VirtualMachinePlatform /all /norestart
# Batas RAM/CPU/swap WSL diatur di %USERPROFILE%\.wslconfig.
param(
    [string]$Distro = 'Ubuntu-24.04',
    [string]$Name = 'Ubuntu',
    [string]$Location = 'D:\WSL\Ubuntu',
    [string]$User = 'arya',
    [switch]$SkipSetup
)
$ErrorActionPreference = 'Stop'
$env:WSL_UTF8 = '1'   # keluaran wsl.exe dalam UTF-8, bukan UTF-16

$repo = Split-Path -Parent $PSScriptRoot
$names = (wsl.exe --list --quiet) -split "`r?`n" | Where-Object { $_ -ne '' }
if ($names -notcontains $Name) {
    New-Item -ItemType Directory -Force $Location | Out-Null
    Write-Host "== pasang $Distro sebagai '$Name' di $Location"
    wsl.exe --install $Distro --name $Name --location $Location --no-launch
    if ($LASTEXITCODE -ne 0) { throw "wsl --install gagal ($LASTEXITCODE)" }
} else {
    Write-Host "== distro '$Name' sudah ada"
}

Write-Host "== user '$User' (sudo tanpa password), systemd"
$init = @"
set -e
id -u $User >/dev/null 2>&1 || useradd -m -s /bin/bash -G sudo $User
echo '$User ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/90-$User
chmod 440 /etc/sudoers.d/90-$User
printf '[user]\ndefault=$User\n[boot]\nsystemd=true\n[interop]\nappendWindowsPath=false\n' > /etc/wsl.conf
"@
wsl.exe -d $Name -u root --exec bash -c ($init -replace "`r", '')
if ($LASTEXITCODE -ne 0) { throw "inisialisasi distro gagal" }
wsl.exe --terminate $Name | Out-Null

if ($SkipSetup) { exit 0 }
$linuxRepo = (wsl.exe -d $Name --exec wslpath -a ($repo -replace '\\', '/')).Trim()
Write-Host "== tools/setup-wsl.sh ($linuxRepo)"
wsl.exe -d $Name --exec bash -lc "cd '$linuxRepo' && tools/setup-wsl.sh"
if ($LASTEXITCODE -ne 0) { throw "setup-wsl.sh gagal ($LASTEXITCODE)" }
