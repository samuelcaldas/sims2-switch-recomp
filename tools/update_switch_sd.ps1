<#
.SYNOPSIS
    Updates a local Switch SD folder (default switch\sims2 next to this script) from the verified
    kit on the build host.

.DESCRIPTION
    Reads MANIFEST.sha256 from the kit folder on the build host (build/switch-hw-kit/switch/sims2,
    produced by tools/package_switch_sdcard.py and checked by tools/check_hw_kit_ready.py), then copies
    only the files whose SHA-256 differs: sims2_m3.nro and README.txt. Every download goes to a
    temporary .new file, is verified against the manifest, and only then replaces the target, so a
    failed transfer never damages the current file.

    Never touched: game/, game.zip, userdata/ and an existing sims2.ini. sims2.ini is only created
    when missing. -Phase edits only the cm_probe key of the local sims2.ini.

    The shared build/switch/m3 folder is NOT used: agent builds overwrite it, so it is not a
    reliable reference. The kit folder is the reference.

.PARAMETER RemoteHost  SSH host alias.
.PARAMETER RemoteKit   Kit folder on the build host.
.PARAMETER LocalDir    Local folder to update.
.PARAMETER Phase       keep (default): leave cm_probe alone. probe: cm_probe = true (run the probe,
                       the NRO exits before the game). game: cm_probe = false (run the game).
#>
[CmdletBinding()]
param(
    [string]$RemoteHost = 'mc106475-wg',
    [string]$RemoteKit  = '~/repos/pc_decomp_ts2/build/switch-hw-kit/switch/sims2',
    [string]$LocalDir   = (Join-Path $PSScriptRoot 'switch\sims2'),
    [ValidateSet('keep', 'probe', 'game')][string]$Phase = 'keep'
)

$ErrorActionPreference = 'Stop'
$UpdatableFiles = @('sims2_m3.nro', 'README.txt')

function Invoke-Remote([string]$Command) {
    $output = & ssh -o BatchMode=yes -o ConnectTimeout=15 $RemoteHost $Command
    if ($LASTEXITCODE -ne 0) { throw "Remote command failed (exit $LASTEXITCODE): $Command" }
    return $output
}

function Get-LocalSha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-RemoteManifest {
    $manifest = @{}
    foreach ($line in (Invoke-Remote "cat $RemoteKit/MANIFEST.sha256")) {
        if ($line -match '^([0-9a-f]{64})\s+\*?(\S+)$') { $manifest[$Matches[2]] = $Matches[1] }
    }
    return $manifest
}

function Copy-VerifiedFile([string]$Name, [string]$ExpectedSha) {
    $target = Join-Path $LocalDir $Name
    $temporary = "$target.new"
    try {
        & scp -q -o BatchMode=yes "${RemoteHost}:$RemoteKit/$Name" $temporary
        if ($LASTEXITCODE -ne 0) { throw "scp failed for $Name" }
        $actual = Get-LocalSha256 $temporary
        if ($actual -ne $ExpectedSha) { throw "SHA-256 mismatch for ${Name}: expected $ExpectedSha, got $actual" }
        Move-Item -LiteralPath $temporary -Destination $target -Force
    }
    finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
    }
}

function Update-Files($Manifest) {
    foreach ($name in $UpdatableFiles) {
        if (-not $Manifest.ContainsKey($name)) { throw "MANIFEST.sha256 on the build host has no entry for $name" }
        if ((Get-LocalSha256 (Join-Path $LocalDir $name)) -eq $Manifest[$name]) {
            Write-Host "$name is up to date ($($Manifest[$name].Substring(0, 12)))"
            continue
        }
        Copy-VerifiedFile $name $Manifest[$name]
        Write-Host "$name updated ($($Manifest[$name].Substring(0, 12)))"
    }
}

function Initialize-Ini($Manifest) {
    $ini = Join-Path $LocalDir 'sims2.ini'
    if (Test-Path -LiteralPath $ini) { return }
    if (-not $Manifest.ContainsKey('sims2.ini')) { throw 'No local sims2.ini and none in the kit manifest' }
    Copy-VerifiedFile 'sims2.ini' $Manifest['sims2.ini']
    Write-Host 'sims2.ini created from the kit (it did not exist)'
}

function Set-CmProbe([bool]$Enabled) {
    $ini = Join-Path $LocalDir 'sims2.ini'
    $value = if ($Enabled) { 'true' } else { 'false' }
    $lines = [System.Collections.Generic.List[string]]::new()
    $lines.AddRange([string[]](Get-Content -LiteralPath $ini))
    $key = $lines.FindIndex({ param($line) $line -match '^\s*cm_probe\s*=' })
    if ($key -ge 0) { $lines[$key] = "cm_probe = $value" }
    else {
        $section = $lines.FindIndex({ param($line) $line -match '^\s*\[debug\]\s*$' })
        if ($section -ge 0) { $lines.Insert($section + 1, "cm_probe = $value") }
        else { $lines.Add('[debug]'); $lines.Add("cm_probe = $value") }
    }
    Set-Content -LiteralPath $ini -Value $lines
    Write-Host "sims2.ini: cm_probe = $value"
}

# Fail fast: validate the environment before any side effect.
if (-not (Test-Path -LiteralPath $LocalDir -PathType Container)) { throw "Local folder not found: $LocalDir" }
foreach ($tool in 'ssh', 'scp') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "'$tool' not found in PATH." }
}
$manifest = Get-RemoteManifest
Update-Files $manifest
Initialize-Ini $manifest
if ($Phase -ne 'keep') { Set-CmProbe ($Phase -eq 'probe') }
Write-Host "Local NRO sha256: $(Get-LocalSha256 (Join-Path $LocalDir 'sims2_m3.nro'))"
Write-Host "Phase: $Phase. Next: run on the console, then python3 tools/collect_hw_logs.py --sd <SD root>."
