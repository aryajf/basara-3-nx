<#
Fase 1: verifikasi dan ekstrak disc Sengoku Basara 3 Utage (S3HJ08) di Windows.

    powershell -ExecutionPolicy Bypass -File tools\extract-disc.ps1 `
        -Iso "C:\path\Sengoku Basara 3 Utage.iso" -Out output

Memakai DolphinTool (Dolphin portable 2609). Kalau <Out>\dolphin belum ada,
dipakai Dolphin dari proyek basara-2-nx di sebelah folder ini, atau diunduh.
  1. DolphinTool header     -> pastikan Game ID S3HJ08
  2. DolphinTool verify     -> cek hash tree partisi (lewati dengan -SkipVerify)
  3. DolphinTool extract -g -> <Out>\disc (sys\main.dol, files\...)
Pembaca disc libdol-nx belum bisa mendekripsi partisi Wii, jadi bagian ini di Windows.
#>
param(
    [Parameter(Mandatory = $true)][string]$Iso,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Name = 'disc',
    [switch]$SkipVerify
)
$ErrorActionPreference = 'Stop'
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
$GameId = 'S3HJ08'

$dolphinVersion = '2609'
New-Item -ItemType Directory -Force $Out | Out-Null
$tool = Join-Path $Out 'dolphin\Dolphin-x64\DolphinTool.exe'
if (-not (Test-Path $tool)) {
    $sibling = Join-Path $PSScriptRoot '..\..\basara-2-nx\output\dolphin\Dolphin-x64\DolphinTool.exe'
    if (Test-Path $sibling) {
        $tool = (Resolve-Path $sibling).Path
    } else {
        $archive = Join-Path $Out "dolphin-$dolphinVersion-x64.7z"
        Write-Host "== unduh Dolphin $dolphinVersion"
        Invoke-WebRequest -Uri "https://dl.dolphin-emu.org/releases/$dolphinVersion/dolphin-$dolphinVersion-x64.7z" -OutFile $archive
        $sevenZip = (Get-Command 7z -ErrorAction SilentlyContinue).Source
        if (-not $sevenZip) { $sevenZip = 'C:\Program Files\7-Zip\7z.exe' }
        if (-not (Test-Path $sevenZip)) { throw '7-Zip tidak ditemukan: pasang 7-Zip lalu ulangi' }
        & $sevenZip x -y "-o$(Join-Path $Out 'dolphin')" $archive | Out-Null
    }
}
Write-Host "   DolphinTool: $tool"

Write-Host '== header'
$header = & $tool header -i $Iso
$header | ForEach-Object { Write-Host "   $_" }
if (-not ($header -match "Game ID: $GameId")) { throw "Ini bukan Sengoku Basara 3 Utage ($GameId)" }

if (-not $SkipVerify) {
    Write-Host '== verify (beberapa menit)'
    $verify = & $tool verify -u (Join-Path $Out 'dolphin-user') -i $Iso
    $verify | ForEach-Object { Write-Host "   $_" }
    $verify | Set-Content -Encoding utf8 (Join-Path $Out 'verify.txt')
    # Image hasil rebuild/trim (tanpa partisi update, partisi fakesigned, ukuran
    # tak lazim) hanya mendapat Severity: Low dari Dolphin; isinya tetap utuh.
    # Yang menolak dump hanya masalah Medium/High (hash blok rusak, dst.).
    if ($verify -match 'Severity: (Medium|High)') { throw 'Dolphin menemukan masalah serius pada dump ini' }
    if (-not ($verify -match 'Problems Found: No')) { Write-Warning 'Dump bukan 1:1 Redump (hanya masalah Low): tetap dipakai' }
}

$disc = Join-Path $Out $Name
if (Test-Path (Join-Path $disc 'sys\main.dol')) {
    Write-Host "== disc sudah diekstrak: $disc"
} else {
    Write-Host "== ekstrak partisi game ke $disc"
    & $tool extract -g -q -i $Iso -o $disc
    $data = Join-Path $disc 'DATA'
    if (Test-Path $data) {
        Get-ChildItem -Force $data | Move-Item -Destination $disc
        Remove-Item $data
    }
}

$sha = (Get-FileHash -Algorithm SHA256 (Join-Path $disc 'sys\main.dol')).Hash.ToLower()
Write-Host "   main.dol SHA-256: $sha"
$pinned = $null
$toml = Join-Path $PSScriptRoot '..\switch\basara3-nx\game.toml'
if (Test-Path $toml) {
    $m = Select-String -Path $toml -Pattern '^dol_sha256 = "([0-9a-f]+)"' | Select-Object -First 1
    if ($m) { $pinned = $m.Matches[0].Groups[1].Value }
}
if ($pinned -and $sha -ne $pinned) { Write-Warning 'main.dol berbeda dari versi yang sudah diuji' }
Write-Host "Selesai. Di WSL: tools/build-basara3.sh /mnt/$($disc.Substring(0,1).ToLower())/$($disc.Substring(3).Replace('\','/'))"
