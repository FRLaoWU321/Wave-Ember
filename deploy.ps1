<#
  Deploy Wave Ember to the system-wide VST3 folder scanned by Cubase,
  FL Studio and most other hosts:

    C:\Program Files\Common Files\VST3\Wave Ember.vst3

  That destination lives under Program Files and therefore requires
  Administrator. Run deploy.bat (which self-elevates), or right-click this file
  -> Run with PowerShell from an elevated terminal.

  Design notes:
  - A complete replacement is staged and verified before the installed bundle
    is moved aside. A failed swap restores the previous bundle when possible.
  - Every copied file is hashed and compared against the source. The script exits
    non-zero if anything mismatches, so a silent partial copy cannot look like
    success.
  - Deployment is attempted even while a DAW is running. Windows may still
    refuse to move an in-use module; that failure is reported by the swap.
#>

[CmdletBinding()]
param(
    [ValidateSet('Release','Debug')]
    [string] $Configuration = 'Release',
    [switch] $Force, # accepted for compatibility; deployment always attempts the swap
    [string] $ArtefactRoot = '',
    [string] $DestinationRoot = 'C:\Program Files\Common Files\VST3',
    [switch] $SkipAdminCheck
)

$ErrorActionPreference = 'Stop'

function Write-Head([string] $text) { Write-Host "`n$text" -ForegroundColor Cyan }
function Write-Ok  ([string] $text) { Write-Host "  OK    $text" -ForegroundColor Green }
function Write-Bad ([string] $text) { Write-Host "  FAIL  $text" -ForegroundColor Red }
function Write-Warn([string] $text) { Write-Host "  WARN  $text" -ForegroundColor Yellow }

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$src = if ($ArtefactRoot) {
    [IO.Path]::GetFullPath($ArtefactRoot)
} else {
    Join-Path $root "build\WaveEmber_artefacts\$Configuration"
}
$vst3Src = Join-Path $src 'VST3\Wave Ember.vst3'

$destinationParent = [IO.Path]::GetFullPath($DestinationRoot)
$vst3Dst = Join-Path $destinationParent 'Wave Ember.vst3'

# --- preconditions ---------------------------------------------------------

$isAdmin = if ($SkipAdminCheck) {
    $true
} else {
    ([Security.Principal.WindowsPrincipal] `
        [Security.Principal.WindowsIdentity]::GetCurrent()
    ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

Write-Head 'Wave Ember deployment'
Write-Host "  source      $src"
Write-Host "  elevated    $isAdmin"

if (-not $isAdmin) {
    Write-Bad 'Administrator rights are required to write to Program Files.'
    Write-Host '  Right-click deploy.bat and choose "Run as administrator",' -ForegroundColor Yellow
    Write-Host '  or launch an elevated PowerShell and re-run deploy.ps1.' -ForegroundColor Yellow
    exit 1
}

if (-not (Test-Path -LiteralPath $vst3Src)) {
    Write-Bad "VST3 artefact not found: $vst3Src"
    Write-Host '  Run build.bat first.' -ForegroundColor Yellow
    exit 1
}

# --- helpers ---------------------------------------------------------------

function Copy-FileVerified {
    param([string] $From, [string] $To)

    $dir = Split-Path -Parent $To
    if (-not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    Copy-Item -LiteralPath $From -Destination $To -Force

    $hFrom = (Get-FileHash -LiteralPath $From -Algorithm SHA256).Hash
    $hTo   = (Get-FileHash -LiteralPath $To   -Algorithm SHA256).Hash
    if ($hFrom -ne $hTo) { throw "hash mismatch after copy: $To" }

    $len = (Get-Item -LiteralPath $To).Length
    Write-Ok ("{0}  ({1:N0} bytes, sha256 {2})" -f $To, $len, $hFrom.Substring(0, 12))
}

$failed = $false

# --- VST3 ------------------------------------------------------------------

Write-Head 'VST3'
$staging = "$vst3Dst.new-$PID"
$backup = "$vst3Dst.previous-$PID"

try {
    $installParent = Split-Path -Parent $vst3Dst
    $stagingName = Split-Path -Leaf $staging
    $backupName = Split-Path -Leaf $backup

    if ((Split-Path -Parent $staging) -ne $installParent -or
        (Split-Path -Parent $backup) -ne $installParent -or
        $stagingName -notlike 'Wave Ember.vst3.new-*' -or
        $backupName -notlike 'Wave Ember.vst3.previous-*') {
        throw 'Refusing to operate outside the expected VST3 install directory.'
    }

    # Build and verify the complete replacement beside the installed bundle
    # first. The old bundle is only hidden after every staged file matches its
    # source, so a copy failure leaves the previous working install untouched.
    New-Item -ItemType Directory -Path $staging -Force | Out-Null

    foreach ($file in Get-ChildItem -LiteralPath $vst3Src -Recurse -File) {
        $rel = $file.FullName.Substring($vst3Src.Length).TrimStart('\')
        Copy-FileVerified -From $file.FullName -To (Join-Path $staging $rel)
    }

    $hadPrevious = Test-Path -LiteralPath $vst3Dst

    if ($hadPrevious) {
        # PowerShell Move-Item can partially copy a directory before failing
        # on a locked DLL. Both paths share a parent, so use an atomic rename.
        [IO.Directory]::Move($vst3Dst, $backup)
        Write-Host '  moved previous bundle aside'
    }

    try {
        [IO.Directory]::Move($staging, $vst3Dst)
    } catch {
        if ($hadPrevious -and -not (Test-Path -LiteralPath $vst3Dst) -and
            (Test-Path -LiteralPath $backup)) {
            [IO.Directory]::Move($backup, $vst3Dst)
            Write-Warn 'restored the previous bundle after the swap failed'
        }

        throw
    }

    if ($hadPrevious -and (Test-Path -LiteralPath $backup)) {
        try {
            Remove-Item -LiteralPath $backup -Recurse -Force
            Write-Host '  removed previous bundle after verified swap'
        } catch {
            Write-Warn "new bundle installed; previous bundle is still in use at $backup"
            Write-Warn 'close the host before removing that old backup'
        }
    }
} catch {
    if (Test-Path -LiteralPath $staging) {
        Remove-Item -LiteralPath $staging -Recurse -Force
    }

    if (-not (Test-Path -LiteralPath $vst3Dst) -and (Test-Path -LiteralPath $backup)) {
        [IO.Directory]::Move($backup, $vst3Dst)
        Write-Warn 'restored the previous bundle after deployment failed'
    }

    Write-Bad $_.Exception.Message
    $failed = $true
}

# --- result ----------------------------------------------------------------

Write-Head 'Result'
if ($failed) {
    Write-Bad 'Deployment incomplete. If Windows locked the installed VST3, close the host and retry.'
    exit 1
}

Write-Host "  Wave Ember is installed at $vst3Dst" -ForegroundColor Green
Write-Host '  Rescan plugins in your DAW (FL Studio: Options > Manage plugins).'
exit 0


