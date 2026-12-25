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
$null=Resolve-VCTASProbe $preparedRoot 'vehicle-probe.dll'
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
    $run = & (Join-Path $PSScriptRoot 'tree-probe.ps1') -GameDirectory $gameRoot -RunDirectory $folder `
        -CheckpointRng -Mode control -Background
    $timerAttach=[Diagnostics.Stopwatch]::StartNew()
    while($true){
        if((Test-Path -LiteralPath $run.ControlLog) -and (Select-String -LiteralPath $run.ControlLog -Pattern '^Control attached' -Quiet)){break}
        if($timerAttach.Elapsed.TotalSeconds -gt 12 -or !(Get-Process -Id $run.ControllerId -ErrorAction SilentlyContinue)){
            $reason=Get-Content -LiteralPath $run.ControlErrorLog -Tail 5 -ErrorAction SilentlyContinue
            throw "Controller failed to attach. $reason See $($run.ControlErrorLog)"
        }
        Start-Sleep -Milliseconds 85
    }
    $playingState = if ($manifest.GameVersion -eq 'INTL 1.0' -or $manifest.GameTimestamp -eq '504D6947') { 9 } else { 13 }
    $null = WaitLog $log "lab: state $playingState menu 0 time [1-9]" 25
    Key 45 1
    if ($manifest.FromFrameZero) {
        if (Test-Path (Join-Path $folder 'timeline-snapshots-import.v1')) { throw 'Unexpected archive index.' }
        $null = WaitLog $run.ControlLog '^frozen cursor=' 10
        Key 119
        $null = WaitLog $run.ControlLog '^Load armed. Press F9 in slot 1 now' 10
        $e=[Threading.EventWaitHandle]::OpenExisting("Local\VCTASLab-$($game.Id)-1")
        try{if(!$e.Set()){throw 'Load signal failed'}}finally{$e.Dispose()}
    }
    $seen=''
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
        $trialLine=$tail|Select-String '^PCJ trial=(\d+)'|Select-Object -Last 1
        if($trialLine -and $seen -ne $trialLine.Line){$seen=$trialLine.Line;$timer.Restart()
            if([IO.DriveInfo]::new([IO.Path]::GetPathRoot($folder)).AvailableFreeSpace -lt 512MB){throw 'Low disk space'}
            if($seen -match '^PCJ trial=(\d+) .*duplicates=(\d+)'){"TRIAL $([int]$Matches[1]-1) $($Matches[2])"}
        }
        if(Test-Path -LiteralPath "$folder\search.cancel"){throw 'Search cancelled'}
        $endpoint = $tail |
            Select-String "^Operation timed out|^Drive checkpoint rejected|^Checkpoint RNG rejected|^PCJ FINISH|^retake ready at frame $Target\b|^drive (complete|failed)|^Geometry guard rejected|^Control ended" |
            Select-Object -First 1
        if ($game.HasExited -or $timer.Elapsed.TotalSeconds -gt (1200 + $Target / 15)) { throw 'Game closed or replay timed out.' }
    } until ($endpoint)
    $endpoint.Line
    if($endpoint.Line -match "^PCJ FINISH"){return}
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
