# Terbitkan NRO hasil build sebagai release GitHub (yang diambil tombol
# "Update game" di Switch).
#
#   powershell -ExecutionPolicy Bypass -File tools\publish-release.ps1
#   ... -Notes "perbaikan fps"      catatan rilis
#
# Versi diambil dari switch\basara3-nx\nro.ini (tag v<versi>); NRO dari
# output\switch\basara3-nx\. Login memakai kredensial GitHub yang sudah disimpan
# git (Git Credential Manager); token tidak dicetak dan tidak disimpan di sini.
#
# NRO berisi kode game Capcom hasil terjemahan: skrip ini MENOLAK mengunggah ke
# repo yang publik.
param(
    [string]$Repo = 'aryajf/basara-3-nx',
    [string]$Notes = ''
)
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$root = Split-Path $PSScriptRoot
$nro = Join-Path $root 'output\switch\basara3-nx\basara3-nx.nro'
if (-not (Test-Path -LiteralPath $nro)) { throw "NRO belum ada: $nro (build dulu)" }
$ini = Get-Content -LiteralPath (Join-Path $root 'switch\basara3-nx\nro.ini')
$version = ($ini | Where-Object { $_ -match '^version\s*=' }) -replace '^version\s*=\s*', ''
$version = "$version".Trim()
if (-not $version) { throw 'versi tidak ada di nro.ini' }
$tag = "v$version"

# Versi di dalam NRO harus sama dengan tag (build sesudah nro.ini diubah).
$bytes = [IO.File]::ReadAllBytes($nro)
$aset = [BitConverter]::ToUInt32($bytes, 0x18)
$nacp = $aset + [BitConverter]::ToUInt64($bytes, $aset + 0x18)
$inside = [Text.Encoding]::ASCII.GetString($bytes, [int]$nacp + 0x3060, 16).Split([char]0)[0]
if ($inside -ne $version) { throw "NRO berversi $inside, nro.ini $version : build ulang dulu" }

$env:GIT_TERMINAL_PROMPT = '0'
# (PowerShell 5.1 can put a byte order mark before what it pipes to a program,
# and git then does not see "protocol": plain ASCII, one line each)
$OutputEncoding = New-Object System.Text.ASCIIEncoding
[Console]::InputEncoding = New-Object System.Text.ASCIIEncoding
$filled = "protocol=https", "host=github.com", "" | git credential fill
$token = ($filled | Where-Object { $_ -like 'password=*' }) -replace '^password=', ''
if (-not $token) { throw 'tidak ada kredensial GitHub tersimpan: jalankan "git push" sekali dan login' }
$headers = @{
    Authorization          = "Bearer $token"
    Accept                 = 'application/vnd.github+json'
    'User-Agent'           = 'basara3-nx'
    'X-GitHub-Api-Version' = '2022-11-28'
}
$api = "https://api.github.com/repos/$Repo"

$info = Invoke-RestMethod -Uri $api -Headers $headers
if (-not $info.private) { throw "$Repo PUBLIK: NRO tidak boleh diunggah. Jadikan private dulu." }

$release = $null
try { $release = Invoke-RestMethod -Uri "$api/releases/tags/$tag" -Headers $headers } catch {
    if ($_.Exception.Response.StatusCode.value__ -ne 404) { throw }
}
if ($release) { throw "release $tag sudah ada: naikkan version di nro.ini, build, lalu jalankan lagi" }

$body = @{ tag_name = $tag; name = $tag; body = $Notes; target_commitish = 'main' } | ConvertTo-Json
$release = Invoke-RestMethod -Method Post -Uri "$api/releases" -Headers $headers -Body ([Text.Encoding]::UTF8.GetBytes($body)) -ContentType 'application/json'
$upload = ($release.upload_url -replace '\{.*$', '') + '?name=basara3-nx.nro'
$ProgressPreference = 'SilentlyContinue'
$asset = Invoke-RestMethod -Method Post -Uri $upload -Headers $headers -InFile $nro -ContentType 'application/octet-stream'
$size = (Get-Item -LiteralPath $nro).Length
if ($asset.size -ne $size) { throw "ukuran di GitHub ($($asset.size)) beda dengan lokal ($size)" }
$sha = (Get-FileHash -LiteralPath $nro -Algorithm SHA256).Hash.ToLower()
"terbit: $($release.html_url)"
"  basara3-nx.nro $size byte, sha256 $sha"
if ($asset.digest) { "  digest GitHub: $($asset.digest)" }
