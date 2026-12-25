[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $RunDirectory,
    [Parameter(Mandatory)] [ValidateRange(1,99999)] [int] $Target,
    [switch] $BackgroundVerify
)
if (!$BackgroundVerify) { throw 'Choose background verification.' }
$ErrorActionPreference = 'Stop'
if ($BackgroundVerify) { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) }
$folder = (Resolve-Path -LiteralPath $RunDirectory).Path
$preparedRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'build')).Path
$allowedRoots = @($preparedRoot, (Join-Path $preparedRoot 'build'))
if ((Split-Path -Parent $folder) -notin $allowedRoots -or (Split-Path -Leaf $folder) -notmatch '^(?:jp|intl)-(?:[0-9a-f]{32}|[0-9]{8}-[0-9]{6}-[0-9a-f]{8})$') {
    throw 'Use a staged run from this test build.'
}
if (Get-Process gta-vc -ErrorAction SilentlyContinue) { throw 'Vice City is already running.' }
. "$PSScriptRoot/probe-location.ps1"
$null=Resolve-VCTASProbe $preparedRoot 'tas-jp-probe.dll'
. "$PSScriptRoot/verification-helpers.ps1"
$manifest = Get-Content -Raw -LiteralPath (Join-Path $folder 'manifest.json') | ConvertFrom-Json
$gameExe = $manifest.Game
$gameRoot = Split-Path -Parent $gameExe
$log = Join-Path $folder 'savestate.log'
if (Test-Path -LiteralPath $log) { throw 'Use a newly staged run for each test.' }
if ($BackgroundVerify) {
    if (!$manifest.Retake -or !$manifest.BatchFrames -or !$manifest.FromFrameZero) {
        throw 'Use verification alone with a staged frame-zero retake.'
    }
    $ini = Join-Path $gameRoot 'SpeedrunSilentPatchVC.ini'
    if (!$manifest.SavestateWindowed -and !((Test-Path $ini) -and
        (Select-String -LiteralPath $ini -Pattern '^\s*WindowedMode\s*=\s*(1|2|Framed|Borderless)\s*(;.*)?$' -Quiet))) {
        throw 'Background replay requires a windowed game.'
    }
    Set-Content -LiteralPath "$folder/background-verify.v1" -Value 'VCTASJP-BACKGROUND1' -Encoding Ascii
}
Set-Content -LiteralPath (Join-Path $folder 'clock-preview-frame.v1') -Value $Target -Encoding Ascii
Add-Content -LiteralPath (Join-Path $folder 'savestate.ini') -Value @('AutoNewGame=1', 'SkipIntro=1') -Encoding Ascii
$run = $null
$provider = $null
$game = $null
try {
    # Windows can consume the launcher's compatibility flag when PowerShell starts.
    # Apply it at the provider boundary and leave the calling shell unchanged.
    $previousLayers = $env:__COMPAT_LAYER
    try {
        if ($previousLayers -notmatch '\b(?:HIGHDPIAWARE|DPIUNAWARE)\b') {
            $env:__COMPAT_LAYER = "$previousLayers HIGHDPIAWARE".Trim()
        }
        $provider = Start-Process -FilePath (Join-Path $folder 'GTAVC-Savestates.exe') -WorkingDirectory $folder `
            -ArgumentList ('"{0}"' -f $gameExe) -WindowStyle Hidden -PassThru
    } finally {
        $env:__COMPAT_LAYER = $previousLayers
    }
    $null = WaitLog $log 'CreateDevice ok:' 18
    $game = Get-Process gta-vc | Where-Object Path -eq $gameExe | Select-Object -First 1
    $run = & (Join-Path $PSScriptRoot 'probe-jp.ps1') -GameDirectory $gameRoot -RunDirectory $folder `
        -CheckpointRng -Mode control -Background
    try { $null = WaitLog $run.ControlLog '^Control attached' 12 }
    catch {
        $reason=Get-Content -LiteralPath $run.ControlErrorLog -Tail 4 -ErrorAction SilentlyContinue
        if($reason){throw "Controller startup failed. $reason See $($run.ControlErrorLog)"}
        throw
    }
    $playingState = if ($manifest.GameVersion -eq 'INTL 1.0' -or $manifest.GameTimestamp -eq '504D6947') { 9 } else { 13 }
    $null = WaitLog $log "lab: state $playingState menu 0 time [1-9]" 25
    Key 45 1
    if ($manifest.FromFrameZero) {
        if (Test-Path (Join-Path $folder 'timeline-snapshots-import.v1')) { throw 'Unexpected archive index.' }
        $null = WaitLog $run.ControlLog '^frozen cursor=' 10
        Key 119
        $null = WaitLog $run.ControlLog '^Load armed. Press F9 in slot 1 now' 10
        Key 120
    }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    if ($BackgroundVerify) {
        $ready = WaitLog $run.ControlLog '^Background verification ready|^Background verification guard failed|^drive failed|^Control ended' 50
        if ($ready.Line -notmatch '^Background verification ready') { throw $ready.Line }
        $ready.Line
        $lastProgress = ''
    }
    do {
        Start-Sleep -Milliseconds 200
        $tail = Get-Content -LiteralPath $run.ControlLog -Tail 80
        if ($BackgroundVerify) {
            $progress = $tail | Select-String '^movie batch verification' | Select-Object -Last 1
            if ($progress -and $lastProgress -ne $progress.Line) { $lastProgress = $progress.Line; $lastProgress }
        }
        $endpoint = $tail |
            Select-String "^retake ready at frame $Target\b|^drive (complete|failed)|^Geometry guard rejected|^Control ended" |
            Select-Object -First 1
        if ($game.HasExited -or $timer.Elapsed.TotalSeconds -gt (120 + $Target / 15)) { throw 'Game closed or replay timed out.' }
    } until ($endpoint)
    $endpoint.Line
    if ($BackgroundVerify) {
        $stats = $tail | Select-String '^background frames=' | Select-Object -Last 1
        $stats.Line
        if ($endpoint.Line -notmatch "^drive complete pass=1 frames=$Target error=0$" -or
            $stats.Line -notmatch '^background frames=(\d+) focusLosses=(\d+) guard=1$') {
            throw "Verification failed. See $($run.ControlLog)"
        }
        return
    }
} finally {
    if ($game -and !$game.HasExited) {
        $null = $game.CloseMainWindow()
        Wait-Process -Id $game.Id -Timeout 4 -ErrorAction SilentlyContinue
        if (!$game.HasExited) { Stop-Process -Id $game.Id }
    }
    if ($provider -and !$provider.HasExited) { Stop-Process -Id $provider.Id -ErrorAction SilentlyContinue }
    foreach ($path in $settings.Keys) {
        if ([IO.File]::Exists($path) -and
            [Convert]::ToBase64String([IO.File]::ReadAllBytes($path)) -ne [Convert]::ToBase64String($settings[$path])) {
            [IO.File]::WriteAllBytes($path, $settings[$path])
        }
    }
}
