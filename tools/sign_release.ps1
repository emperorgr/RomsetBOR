<#
.SYNOPSIS
  Writes <zip>.sig: a raw 64-byte ECDSA P-256 signature (r||s) over the SHA-256 of the zip.

.DESCRIPTION
  Loads the DPAPI-protected private key from %USERPROFILE%\RomsetBOR-release-key\release-key.dpapi,
  checks that it matches the public key in standalone\update_pubkey.h, then signs.
  An existing <zip>.sig is replaced. Run with Windows PowerShell 5.1:
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\sign_release.ps1 <path-to-zip>
#>
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Zip
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security

$repo    = Split-Path -Parent $PSScriptRoot
$header  = Join-Path $repo 'standalone\update_pubkey.h'
$privPath = Join-Path $env:USERPROFILE 'RomsetBOR-release-key\release-key.dpapi'
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

if (-not (Test-Path -LiteralPath $Zip -PathType Leaf)) {
    throw "Zip not found: $Zip"
}
$zipPath = (Resolve-Path -LiteralPath $Zip).Path
$sigPath = $zipPath + '.sig'

if (-not (Test-Path -LiteralPath $privPath -PathType Leaf)) {
    throw "No release key at $privPath. Run tools\make_release_key.ps1 first."
}
$headerText = [IO.File]::ReadAllText($header)
$m = [regex]::Match($headerText, '#define\s+SU_RELEASE_PUBKEY_HEX\s+"([0-9a-fA-F]{128})"')
if (-not $m.Success) {
    throw "update_pubkey.h has no public key. Refusing to sign."
}
$wantPub = $m.Groups[1].Value.ToLowerInvariant()

$protected = [IO.File]::ReadAllBytes($privPath)
$privBlob = [System.Security.Cryptography.ProtectedData]::Unprotect($protected, $null, [System.Security.Cryptography.DataProtectionScope]::CurrentUser)
$key = [System.Security.Cryptography.CngKey]::Import($privBlob, [System.Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob)
[Array]::Clear($privBlob, 0, $privBlob.Length)
$ecdsa = New-Object System.Security.Cryptography.ECDsaCng -ArgumentList $key
try {
    $pubBlob = $key.Export([System.Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
    $havePub = ([BitConverter]::ToString($pubBlob, 8, 64)).Replace('-', '').ToLowerInvariant()
    if ($havePub -ne $wantPub) {
        throw "The release key does not match the public key in update_pubkey.h. Nothing was signed."
    }

    $data = [IO.File]::ReadAllBytes($zipPath)
    # CNG returns the signature as IEEE P1363 r||s, which is what the C verifier expects.
    $sig = $ecdsa.SignData($data, [System.Security.Cryptography.HashAlgorithmName]::SHA256)
    if ($sig.Length -ne 64) {
        throw "Unexpected signature length $($sig.Length) (expected 64 raw bytes)."
    }
    if (-not $ecdsa.VerifyData($data, $sig, [System.Security.Cryptography.HashAlgorithmName]::SHA256)) {
        throw "Self-check failed: the new signature does not verify. Nothing was written."
    }
    [IO.File]::WriteAllBytes($sigPath, $sig)
} finally {
    $ecdsa.Dispose()
    $key.Dispose()
}

Write-Host "Wrote $sigPath (64 bytes, raw r||s)."
