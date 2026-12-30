<#
.SYNOPSIS
  Creates the RomsetBOR release signing key pair (ECDSA P-256).

.DESCRIPTION
  The private key is never stored in the repository. It is saved DPAPI-protected
  for the current Windows user in %USERPROFILE%\RomsetBOR-release-key\release-key.dpapi.
  The public key is also written to release-key-public.txt in that folder and
  into standalone\update_pubkey.h, which turns release signing on for the build.

  An existing private key is never overwritten. The script also refuses to run
  when update_pubkey.h already holds a public key. Run it with Windows PowerShell 5.1:
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_release_key.ps1
#>

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security

$repo    = Split-Path -Parent $PSScriptRoot
$header  = Join-Path $repo 'standalone\update_pubkey.h'
$keyDir  = Join-Path $env:USERPROFILE 'RomsetBOR-release-key'
$privPath = Join-Path $keyDir 'release-key.dpapi'
$pubPath  = Join-Path $keyDir 'release-key-public.txt'
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

if (-not (Test-Path -LiteralPath $header -PathType Leaf)) {
    throw "Missing $header"
}
if (Test-Path -LiteralPath $privPath) {
    throw "A release key already exists at $privPath. It is never overwritten. Move it aside by hand if you really want a new key."
}
if (Test-Path -LiteralPath $pubPath) {
    throw "A public key file already exists at $pubPath. Move it aside by hand first."
}
$headerText = [IO.File]::ReadAllText($header)
if ($headerText -match '#define\s+SU_RELEASE_PUBKEY_HEX\s+"[0-9a-fA-F]+"') {
    throw "update_pubkey.h already holds a public key. Empty the SU_RELEASE_PUBKEY_HEX line by hand before creating a new key."
}

# Ephemeral CNG key (no name, so nothing is left in the Windows key store).
# Plaintext export is allowed only so the blob can be wrapped with DPAPI below.
$cp = New-Object System.Security.Cryptography.CngKeyCreationParameters
$cp.ExportPolicy = [System.Security.Cryptography.CngExportPolicies]::AllowPlaintextExport
$cp.KeyUsage = [System.Security.Cryptography.CngKeyUsages]::Signing
$key = [System.Security.Cryptography.CngKey]::Create([System.Security.Cryptography.CngAlgorithm]::ECDsaP256, $null, $cp)
try {
    $privBlob = $key.Export([System.Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob)
    $pubBlob  = $key.Export([System.Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
} finally {
    $key.Dispose()
}

# ECCPUBLIC_BLOB: magic 'ECS1' (4 bytes), cbKey (uint32 LE = 32), X (32), Y (32).
if ($pubBlob.Length -ne 72 -or $pubBlob[4] -ne 32) {
    throw "Unexpected public key blob layout ($($pubBlob.Length) bytes)."
}
$xHex = [BitConverter]::ToString($pubBlob, 8, 32).Replace('-', '').ToLowerInvariant()
$yHex = [BitConverter]::ToString($pubBlob, 40, 32).Replace('-', '').ToLowerInvariant()
$pubHex = $xHex + $yHex

# Wrap the private blob for the current user only, then clear the plaintext copy.
$protected = [System.Security.Cryptography.ProtectedData]::Protect($privBlob, $null, [System.Security.Cryptography.DataProtectionScope]::CurrentUser)
[Array]::Clear($privBlob, 0, $privBlob.Length)

New-Item -ItemType Directory -Path $keyDir -Force | Out-Null

$fs = New-Object IO.FileStream($privPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try { $fs.Write($protected, 0, $protected.Length) } finally { $fs.Dispose() }

$pubText = "RomsetBOR release signing public key (ECDSA P-256, X||Y hex)`r`n" +
           "SU_RELEASE_PUBKEY_HEX $pubHex`r`n"
$fs = New-Object IO.FileStream($pubPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $bytes = $utf8NoBom.GetBytes($pubText)
    $fs.Write($bytes, 0, $bytes.Length)
} finally { $fs.Dispose() }

$pattern = '#define\s+SU_RELEASE_PUBKEY_HEX\s+"[0-9a-fA-F]*"'
if (-not [regex]::IsMatch($headerText, $pattern)) {
    throw "Could not find the SU_RELEASE_PUBKEY_HEX line in $header. Private key saved; public key is in $pubPath."
}
$newHeader = [regex]::Replace($headerText, $pattern, ('#define SU_RELEASE_PUBKEY_HEX "' + $pubHex + '"'))
[IO.File]::WriteAllText($header, $newHeader, $utf8NoBom)

Write-Host "Release signing key created."
Write-Host "  Private key (DPAPI, this Windows user only): $privPath"
Write-Host "  Public key copy: $pubPath"
Write-Host "  Public key written to: $header"
Write-Host "Rebuild the updater so the public key is compiled in. Sign each release zip with tools\sign_release.ps1."
