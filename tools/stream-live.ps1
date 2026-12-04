<#
.SYNOPSIS
Publishes a stream policy bundle atomically and verifies the running host acknowledged it.
.DESCRIPTION
Use -Mode Original, Adaptive, Automatic, Quality, Responsive or Recovery, -Bundle for custom programs, or -Mode Rollback.
The default config directory is the local Windows deployment under the checkout.
#>
[CmdletBinding(DefaultParameterSetName='Preset')]
param(
    [Parameter(ParameterSetName='Preset',Mandatory)]
    [ValidateSet('Original','Adaptive','Automatic','Quality','Responsive','Recovery','Rollback')][string]$Mode,
    [Parameter(ParameterSetName='File',Mandatory)][string]$Bundle,
    [string]$ConfigDir = (Join-Path (Split-Path $PSScriptRoot -Parent) 'sunshine部署/config')
)
$ErrorActionPreference = 'Stop'
$dir = (Resolve-Path -LiteralPath $ConfigDir).Path
$target = Join-Path $dir 'stream.live'
$previous = Join-Path $dir 'stream.live.previous'
$log = Join-Path $dir 'sunshine.log'
$utf8 = [Text.UTF8Encoding]::new($false)
function Publish-Text([string]$Path, [string]$Text) {
    $tmp = "$Path.$([guid]::NewGuid().ToString('N')).tmp"
    try {
        [IO.File]::WriteAllText($tmp,$Text,$utf8)
        if ([IO.File]::Exists($Path)) {
            [IO.File]::Replace($tmp,$Path,"$tmp.old")
            [IO.File]::Delete("$tmp.old")
        } else {
            [IO.File]::Move($tmp,$Path)
        }
    } finally {
        if ([IO.File]::Exists($tmp)) { [IO.File]::Delete($tmp) }
    }
}
$lock = [IO.File]::Open("$target.lock",'OpenOrCreate','ReadWrite','None')
try {
    $base = "v1 original`noriginal`nlog on`nmetric insufficient_per_1000_sent insufficient 1000 * sent /`nmetric missing_per_1000_sent missing 1000 * sent /`n"
    $old = if (Test-Path -LiteralPath $target) { [IO.File]::ReadAllText($target) } else { $base }
    $candidate = if ($Bundle) {
        [IO.File]::ReadAllText((Resolve-Path -LiteralPath $Bundle).Path)
    } elseif ($Mode -eq 'Rollback') {
        [IO.File]::ReadAllText($previous)
    } elseif ($Mode -eq 'Recovery') {
        [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'recovery.live'))
    } elseif ($Mode -eq 'Responsive') {
        [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'responsive.live'))
    } elseif ($Mode -eq 'Quality') {
        [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'quality.live'))
    } elseif ($Mode -eq 'Automatic') {
        [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'automatic.live'))
    } elseif ($Mode -eq 'Adaptive') {
        $base.Replace("v1 original`noriginal","v1 adaptive`nbudget_us auto_us")
    } else { $base }
    if ($candidate -notmatch '^v1 ([a-zA-Z0-9_-]{1,32}?)(?:-[a-f0-9]{10})?\r?\n') { throw 'Expected v1 and a short name on line one' }
    $version = "$($Matches[1])-$([guid]::NewGuid().ToString('N').Substring(0,10))"
    $candidate = "v1 $version`n" + $candidate.Substring($Matches[0].Length)
    if ($utf8.GetByteCount($candidate) -gt 16384) { throw 'Bundle exceeds 16 KiB' }
    if (!(Test-Path -LiteralPath $log)) { throw 'Sunshine log not found' }
    Publish-Text $target $candidate
    try {
        for ($i=0; $i -lt 40; $i++) {
            Start-Sleep -Milliseconds 150
            $ack = Get-Content -LiteralPath $log -Tail 100 | Select-String -SimpleMatch "Live modules active: $version " | Select-Object -Last 1
            if ($ack) {
                Publish-Text $previous $old
                $ack.Line
                return
            }
        }
        throw 'No acknowledgement. Check the Sunshine info log for rejection details.'
    } catch {
        if ([IO.File]::ReadAllText($target) -eq $candidate) { Publish-Text $target $old }
        throw
    }
} finally {
    $lock.Dispose()
}
