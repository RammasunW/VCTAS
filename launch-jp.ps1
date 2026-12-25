[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $GameDirectory,
    [Parameter(Mandatory)][string] $SavestateDirectory,
    [switch] $SavestateWindowed,
    [switch] $VirtualizedLoader, [switch] $FallbackLoader,
    [switch] $DiskCheckpointLoads,
    [switch] $ReuseCheckpointGraphics,
    [ValidateSet('Default', 'Framed', 'Borderless')][string] $GameWindowStyle = 'Default',
    [ValidateRange(-32768, 32767)][int] $GameWindowX,
    [ValidateRange(-32768, 32767)][int] $GameWindowY,
    [switch] $Control,
    [switch] $PrepareOnly,
    [switch] $TrafficMonitor,
    [switch] $ShowReplayPanels,
    [switch] $AssistedReplay,
    [switch] $ExpandedAddressSpace,
    [switch] $FromFrameZero,
    [switch] $ResultJson,
    [switch] $CheckpointRng,
    [switch] $DriveTest,
    [switch] $RetailReplayTest,
    [string] $FromRun,
    [switch] $FreshTest,
    [switch] $FixedMenu,
    [switch] $OpeningTest,
    [string] $OpeningTrace,
    [string] $OpeningClockLog,
    [ValidateRange(0, 1000)] [int] $OpeningRetakeFrame,
    [ValidateRange(1, 300)] [int] $OpeningSkipFrame,
    [switch] $RecordMovie,
    [string] $ResumeCheckpoint,
    [switch] $PreciseMouse,
    [switch] $LockCursorWhileStepping,
    [string] $Movie,
    [ValidateRange(1, 1000)]
    [int] $BatchFrames,
    [ValidateRange(1, 100000)]
    [int] $NativeDialogueFrom,
    [string] $ClockTrace,
    [string] $Draft,
    [string] $ControlTrace,
    [ValidateRange(1, 100000)]
    [int] $PreviewFrame,
    [switch] $PreviewWithoutBlur,
    [switch] $PreviewWithoutFade,
    [switch] $Retake,
    [ValidateRange(1,99999)] [int] $ReplayCheckpoint,
    [switch] $TraceMission,
    [switch] $ConstantRng,
    [switch] $NoRestore,
    [switch] $NoDonorRestore,
    [switch] $TraceScriptCommands,
    [switch] $MissionAudioClock,
    [ValidateRange(1, 100000)]
    [int] $TraceRngFrame,
    [switch] $TraceRngMismatch,
    [ValidateRange(1, 1000)]
    [int] $TraceStreamingFrame,
    [ValidateRange(1, 1000)]
    [int] $SampleStreamingFrame,
    [ValidateRange(1, 1000)]
    [int] $TraceStreamingCountdown,
    [ValidateCount(1, 2)]
    [ValidateRange(1, 1000)]
    [int[]] $TraceStreamingGate,
    [ValidateRange(1, 1000)]
    [int] $TraceStreamingIO,
    [switch] $AllowUserSettingsChange,
    [switch] $RecordedActions,
    [switch] $AllowPluginChanges,
    [string] $RecordingName
)

$ErrorActionPreference = 'Stop'
if ($VirtualizedLoader -and $FallbackLoader) { throw 'Choose one checkpoint loader.' }
$virtualHash = '74656F4E2512A1C8DE78EFD6D4AD958E89A49B0F2706B1BF2853CA0C1D58E0B7'
$knownVirtualHashes = @(
    '74656F4E2512A1C8DE78EFD6D4AD958E89A49B0F2706B1BF2853CA0C1D58E0B7', # gpu-drive-intl (dual JP + INTL)
    'FBA346BECE9FC9256D4264A46A3A1F8982B20E8B4F31FC5F9C4C1168009A3C7D'  # legacy JP gpu-drive
)
if ($VirtualizedLoader) {
    if ($ReuseCheckpointGraphics) { throw 'Virtualized mode requires disk checkpoint loads.' }
    $DiskCheckpointLoads = [switch]$true
    $virtualPath = Join-Path $PSScriptRoot 'virtualized\savestate.dll'
    if (!(Test-Path -LiteralPath $virtualPath) -or (Get-FileHash -LiteralPath $virtualPath).Hash -notin $knownVirtualHashes) {
        throw 'Virtualized loader missing or changed. Select Original provider. 虚拟化加载器缺失或已更改，请选择备用加载器。'
    }
    $virtualHash = (Get-FileHash -LiteralPath $virtualPath).Hash
}
if ($DiskCheckpointLoads -and $ReuseCheckpointGraphics) {
    throw 'Choose disk recreation or reuse of same-session graphics.'
}
if ($ResultJson) { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) }
$experimentalPatches = Test-Path -LiteralPath (Join-Path $PSScriptRoot 'build\experimental-optional-patches.v1') -PathType Leaf
$crossPluginReplay = Test-Path -LiteralPath (Join-Path $PSScriptRoot 'build\experimental-cross-plugin-replay.v1') -PathType Leaf
$patchFiles = @('d3d8.dll', 'ddraw.dll', 'SpeedrunSilentPatchVC.asi', 'SpeedrunSilentPatchVC.ini')
$positionGameWindow = $PSBoundParameters.ContainsKey('GameWindowX')
if ($positionGameWindow -ne $PSBoundParameters.ContainsKey('GameWindowY')) {
    throw 'Specify both -GameWindowX and -GameWindowY to place the game window.'
}
$customGameWindow = $positionGameWindow -or $GameWindowStyle -ne 'Default'

function Get-PluginFiles([string] $Root, $TrackedGameFiles) {
    # Keep discovery in sync with the desktop opening reference selector.
    $binaryExtensions = @('.asi', '.dll', '.cxx')
    $configExtensions = @('.ini', '.cfg', '.json', '.toml', '.xml', '.yaml', '.yml')
    $rootFiles = @(Get-ChildItem -LiteralPath $Root -File -Force)
    $binaryNames = @($rootFiles | Where-Object Extension -in $binaryExtensions | ForEach-Object BaseName)
    $files = @($rootFiles | Where-Object {
        $_.Extension -in $binaryExtensions -or $_.Name -in 'global.ini', 'wndmode.ini' -or
        ($_.Extension -in $configExtensions -and $_.BaseName -in $binaryNames)
    })
    foreach ($folder in 'scripts', 'plugins', 'update', 'modloader') {
        $path = Join-Path $Root $folder
        if (Test-Path -LiteralPath $path -PathType Container) {
            $files += @(Get-ChildItem -LiteralPath $path -File -Recurse -Force | Where-Object {
                $_.Extension -in $binaryExtensions -or $_.Extension -in $configExtensions
            })
        }
    }
    $hashes = [ordered]@{}
    $relativeOffset = $Root.TrimEnd('\', '/').Length + 1
    foreach ($file in ($files | Sort-Object FullName)) {
        $relative = $file.FullName.Substring($relativeOffset)
        if (!$TrackedGameFiles.Contains($relative)) {
            $hashes[$relative] = (Get-FileHash -LiteralPath $file.FullName).Hash
        }
    }
    return $hashes
}

function Get-PluginDifferences($Recorded, $Installed) {
    $recordedNames = if ($Recorded) { @($Recorded.PSObject.Properties.Name) }
    foreach ($name in (@($recordedNames) + @($Installed.Keys) | Sort-Object -Unique)) {
        $recordedHash = if ($Recorded) { $Recorded.$name }
        if ($recordedHash -ne $Installed[$name]) { $name }
    }
}

function Read-MissionClockClip([string] $Path) {
    $file = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        $ascii = [Text.Encoding]::ASCII
        if ($ascii.GetString($file.ReadBytes(4)) -cne 'RIFF') { throw "Expected a RIFF clip at $Path" }
        $riffEnd = 8L + $file.ReadUInt32()
        if ($ascii.GetString($file.ReadBytes(4)) -cne 'WAVE' -or $riffEnd -gt $file.BaseStream.Length) {
            throw "Invalid WAVE header at $Path"
        }
        $samples = $rate = $channels = $format = $waveData = $blockAlign = $bits = 0
        while ($file.BaseStream.Position + 8 -le $riffEnd) {
            $chunk = $ascii.GetString($file.ReadBytes(4))
            $size = $file.ReadUInt32()
            $end = $file.BaseStream.Position + [long]$size + ($size % 2)
            if ($end -gt $riffEnd) { throw "Invalid WAVE chunk at $Path" }
            if ($chunk -ceq 'fmt ' -and $size -ge 16) {
                $format = $file.ReadUInt16()
                $channels = $file.ReadUInt16()
                $rate = $file.ReadUInt32()
                $null = $file.ReadUInt32()
                $blockAlign = $file.ReadUInt16()
                $bits = $file.ReadUInt16()
            } elseif ($chunk -ceq 'fact' -and $size -ge 4) {
                $samples = $file.ReadUInt32()
            } elseif ($chunk -ceq 'data') {
                $waveData = $size
            }
            $file.BaseStream.Position = $end
        }
        if ($format -eq 1 -and $bits -in 8, 16 -and $blockAlign -eq $bits / 8 -and $waveData % $blockAlign -eq 0) {
            $samples = $waveData / $blockAlign
        } elseif ($format -ne 0x11) {
            throw "Expected PCM or IMA ADPCM mission audio at $Path"
        }
        if ($channels -ne 1 -or !$samples -or !$rate -or !$waveData) {
            throw "Invalid mono mission audio sample count at $Path"
        }
        return [pscustomobject]@{
            Frames = [int][Math]::Ceiling(30.0 * $samples / $rate)
            SHA256 = (Get-FileHash -LiteralPath $Path).Hash
        }
    } finally {
        $file.Dispose()
    }
}

function Get-JpMissionAudioFiles([string] $Executable, [bool] $Intl = $false) {
    # The fingerprint is checked before reading these two tables in the .data section.
    $bytes = [IO.File]::ReadAllBytes($Executable)
    if ($Intl) {
        $dataDelta = 0x683000 - 0x280A00
        $dataMin = 0x280A00
        $dataMax = 0x2DD400
        $labels = 0x6B0250 - $dataDelta
        $files = 0x69DC78 - $dataDelta
    } else {
        $dataDelta = 0x681000 - 0x27EC00
        $dataMin = 0x27EC00
        $dataMax = 0x2DA800
        $labels = 0x6AD580 - $dataDelta
        $files = 0x69AFA8 - $dataDelta
    }
    $encoding = [Text.Encoding]::ASCII
    $result = [ordered]@{}
    for ($i = 0; $i -lt 1121; $i++) {
        $label = [BitConverter]::ToUInt32($bytes, $labels + 8 * $i) - $dataDelta
        $id = [BitConverter]::ToUInt32($bytes, $labels + 8 * $i + 4)
        if ($label -lt $dataMin -or $label + 9 -gt $dataMax -or $id -lt 103 -or $id -gt 1223) {
            throw 'Invalid mission audio table.'
        }
        $name = $encoding.GetString($bytes, $label, 9).Split([char]0)[0].ToLowerInvariant()
        $path = $encoding.GetString($bytes, $files + 25 * $id, 25).Split([char]0)[0]
        if ($name -cnotmatch '^[a-z0-9_]{1,8}$' -or $path -notmatch '^AUDIO\\[A-Z0-9_]{1,14}\.WAV$' -or
            $result.Contains($name)) {
            throw "Invalid mission audio entry $name ($id)."
        }
        $result.Add($name, $path)
    }
    return $result
}

$controller = $null
$controlReady = $false
$openingRetake = $PSBoundParameters.ContainsKey('OpeningRetakeFrame')
if ($openingRetake -and (!$OpeningTest -or !$OpeningClockLog)) {
    throw 'An opening retake requires -OpeningTest and a verified -OpeningClockLog.'
}
if (($OpeningTrace -or $OpeningSkipFrame -or $OpeningClockLog) -and !$OpeningTest) {
    throw 'Opening input and clock options require -OpeningTest.'
}
if ($OpeningTrace -and $OpeningSkipFrame) {
    throw 'Use either a custom opening trace or a single opening skip frame.'
}
if ($OpeningTest) {
    $FreshTest = [switch]$true
    $FixedMenu = [switch]$true
}
if ($Control -and $PrepareOnly) {
    throw 'Use -Control for a live session or -PrepareOnly for staging.'
}
$sourceRun = $null
if ($Movie -and (!$FromRun -or $Movie -notin 'movie.vctas', 'branch.vctas')) {
    throw 'Use -FromRun and choose movie.vctas or branch.vctas.'
}
if ($BatchFrames -and (!$Movie -or $Draft -or ($PreviewFrame -and !$Retake) -or $ClockTrace -or
    ($TraceRngFrame -and !$Retake) -or $TraceStreamingFrame -or $SampleStreamingFrame -or
    $TraceStreamingCountdown -or $TraceStreamingGate -or $TraceStreamingIO)) {
    throw 'Use -BatchFrames with a saved movie replay. Use -TraceMission for mission diagnostics.'
}
if ($NativeDialogueFrom -and (!$Movie -or !$BatchFrames -or $PreviewFrame -or $Retake -or $MissionAudioClock)) {
    throw 'Use -NativeDialogueFrom with a saved movie and -BatchFrames for a continuous dialogue measurement.'
}
if ($ClockTrace) {
    if (!$Movie) { throw 'Use -ClockTrace with -FromRun and -Movie.' }
    $ClockTrace = (Resolve-Path -LiteralPath $ClockTrace).ProviderPath
    if (!(Test-Path -LiteralPath $ClockTrace -PathType Leaf)) {
        throw 'Choose a completed drive log for -ClockTrace.'
    }
}
if ($Draft) {
    if ($Movie -or [IO.Path]::GetExtension($Draft) -ne '.vctdraft') {
        throw 'Choose a .vctdraft file with -Draft alone.'
    }
    $Draft = (Resolve-Path -LiteralPath $Draft).ProviderPath
    if (!$FromRun) { $FromRun = Split-Path -LiteralPath $Draft }
}
if ($ControlTrace) {
    if (!$Movie -or !$Retake) {
        throw 'Use -ControlTrace with -Movie and -Retake to blind-replay the extracted controls after the checkpoint.'
    }
    $ControlTrace = (Resolve-Path -LiteralPath $ControlTrace).ProviderPath
    if (!(Test-Path -LiteralPath $ControlTrace -PathType Leaf)) {
        throw 'Choose a control trace TSV for -ControlTrace.'
    }
}
if ($ConstantRng -and ($RetailReplayTest -or $OpeningTest)) {
    throw 'Use -ConstantRng only for live play, a manual recording, or a checkpoint retake. It reseeds the game RNG, so it cannot be combined with the retail-replay test or the opening test.'
}
if ($ConstantRng -and ($Movie -or $Draft)) {
    Write-Warning 'Constant RNG reseeds the game generator, so recorded RNG digests will mismatch on replay. Use this only to probe determinism, not to verify a movie.'
}
if ($ReplayCheckpoint -and (!$Movie -or $Retake -or $PreviewFrame -or !$BatchFrames -or $FromFrameZero)) {
    throw 'ReplayCheckpoint requires a batched movie replay.'
}
if ($PreviewFrame -and !$Draft -and !$Movie) {
    throw 'Use -PreviewFrame with -Draft or with a timed -Movie replay.'
}
if ($PreviewFrame -gt 1000 -and (!$BatchFrames -or !$Retake)) {
    throw 'Use -Retake with -BatchFrames to preview beyond frame 1000.'
}
if ($PreviewWithoutBlur -and (!$PreviewFrame -or !$Movie)) {
    throw 'Use -PreviewWithoutBlur with -Movie and -PreviewFrame.'
}
if ($PreviewWithoutFade -and ($Draft -or $DriveTest -or (!$RecordMovie -and !$Movie -and !$openingRetake))) {
    throw 'Use -PreviewWithoutFade with a manual recording, saved movie, or NoSSU opening retake.'
}
if ($Retake -and (!$Movie -or !$PreviewFrame -or $PreviewFrame -ge 100000 -or $PreviewWithoutBlur -or $ClockTrace)) {
    throw 'Use -Retake with recorded timing and mission audio. Choose a preview frame that leaves room to record.'
}
if ($TraceMission -and !$openingRetake -and (!$Movie -and (!$RecordMovie -or $DriveTest))) {
    throw 'Use -TraceMission with -Movie or a manual -RecordMovie session.'
}
if (($RecordMovie -or $openingRetake) -and !$DriveTest -and !$PSBoundParameters.ContainsKey('MissionAudioClock')) {
    $MissionAudioClock = [switch]$true
}
if ($MissionAudioClock -and !$Retake -and !$openingRetake -and (!$RecordMovie -or $DriveTest -or $Movie -or $Draft)) {
    throw 'Use -MissionAudioClock with -Retake or a manual -RecordMovie session.'
}
$replayMovie = $Movie -or $Draft
if ($TraceRngMismatch -and (!$RecordMovie -or $DriveTest -or $TraceRngFrame)) {
    throw 'Use -TraceRngMismatch with manual -RecordMovie. Choose either -TraceRngMismatch or -TraceRngFrame.'
}
if ($TraceRngFrame -and ((!$replayMovie -and (!$RecordMovie -or $DriveTest)) -or
    ($PreviewFrame -and !$Retake -and $TraceRngFrame -gt $PreviewFrame))) {
    throw 'Choose an RNG trace frame in a manual recording, movie replay or draft replay.'
}
if ($TraceStreamingFrame -and (!$replayMovie -or ($PreviewFrame -and $TraceStreamingFrame -gt $PreviewFrame))) {
    throw 'Choose a streaming trace frame within a -Movie or -Draft replay.'
}
if ($SampleStreamingFrame -and (!$replayMovie -or $TraceStreamingFrame -or ($PreviewFrame -and $SampleStreamingFrame -gt $PreviewFrame))) {
    throw 'Choose a single streaming sample within a -Movie or -Draft replay.'
}
if ($TraceStreamingCountdown -and (!$replayMovie -or $TraceStreamingFrame -or $SampleStreamingFrame -or
    ($PreviewFrame -and $TraceStreamingCountdown -gt $PreviewFrame))) {
    throw 'Choose a streaming countdown target within a -Movie or -Draft replay.'
}
if ($TraceStreamingGate -and (!$replayMovie -or $TraceStreamingFrame -or $SampleStreamingFrame -or
    $TraceStreamingCountdown -or ($PreviewFrame -and ($TraceStreamingGate -gt $PreviewFrame)))) {
    throw 'Choose one or two streaming gate frames within a -Movie or -Draft replay.'
}
if ($TraceStreamingIO -and (!$replayMovie -or ($PreviewFrame -and $TraceStreamingIO -gt $PreviewFrame))) {
    throw 'Choose a streaming I/O trace endpoint within a -Movie or -Draft replay.'
}
if ($AllowUserSettingsChange -and !$replayMovie) {
    throw 'Use -AllowUserSettingsChange with -Movie or -Draft.'
}
if ($FromFrameZero -and $Retake -and $PreviewFrame -gt 0 -and $PreviewFrame -lt $BatchFrames) { $BatchFrames = $PreviewFrame }
$backgroundStage = $PrepareOnly -and $FromFrameZero -and $Retake -and $BatchFrames -and $PreviewFrame
if ($AssistedReplay -and (!$backgroundStage -or !$Movie -or $Draft)) {
    throw 'Assisted replay requires background verification from frame zero.'
}
if ($AllowPluginChanges -and (!$crossPluginReplay -or !$Movie -or (($Retake -or $PreviewFrame) -and !$backgroundStage))) {
    throw 'Use -AllowPluginChanges for playback of a saved movie in the cross-plugin experiment.'
}
if ($PreciseMouse -and (!$RecordMovie -or $DriveTest)) {
    throw 'Use -PreciseMouse with -RecordMovie for manual recording.'
}
if ($RecordMovie) {
    if ($FromRun -or $FreshTest) {
        throw 'Record a movie in its own checkpoint session.'
    }
    $Control = [switch](!$PrepareOnly)
    $CheckpointRng = [switch]$true
}
if ($ResumeCheckpoint -and (!$RecordMovie -or $DriveTest -or $replayMovie)) {
    throw 'Use -ResumeCheckpoint with -RecordMovie and the .v1 file beside an archived TAS snapshot.'
}
if ($RetailReplayTest) {
    if ($RecordMovie -or $DriveTest -or $FreshTest -or $replayMovie) {
        throw 'Use -RetailReplayTest with a fresh checkpoint or a prior retail test run.'
    }
    $Control = [switch](!$PrepareOnly)
    $CheckpointRng = [switch]$true
}
if ($FixedMenu -and !$FreshTest) {
    throw 'Use -FixedMenu with -FreshTest.'
}
if ($FreshTest) {
    if ($FromRun -or $CheckpointRng -or $DriveTest) {
        throw 'Use -FreshTest for the run that starts from New Game.'
    }
    $Control = [switch](!$PrepareOnly)
    if ($openingRetake) { $CheckpointRng = [switch]$true }
}
if ($FromRun) {
    $sourceRun = (Resolve-Path -LiteralPath $FromRun).ProviderPath
    $requiredFiles = @('manifest.json', 'savestates\slot01.sast', 'checkpoint.v1')
    if ($replayMovie) {
        $requiredFiles += 'movie-configuration.json'
        if ($Movie) { $requiredFiles += $Movie }
    } elseif ($RetailReplayTest) {
        $requiredFiles += 'retail-replay-test.v1'
    } else {
        $requiredFiles += 'drive.tsv'
    }
    $missing = @($requiredFiles | Where-Object { !(Test-Path -LiteralPath (Join-Path $sourceRun $_) -PathType Leaf) })
    if ($missing.Count) {
        throw "This run has no complete saved recording at $sourceRun. Missing $($missing -join ', '). Use the RunDirectory from a completed export."
    }
    $sourceManifest = Get-Content -LiteralPath (Join-Path $sourceRun 'manifest.json') -Raw | ConvertFrom-Json
    if ($RetailReplayTest -and (!$sourceManifest.RetailReplayTest -or
        (Get-Content -LiteralPath (Join-Path $sourceRun 'retail-replay-test.v1') -Raw).Trim() -cne 'VCTASJP-RETAIL-TEST1')) {
        throw 'Choose a source run from the 53-update retail replay test.'
    }
    if ($replayMovie) {
        $sourceConfiguration = Join-Path $sourceRun 'movie-configuration.json'
        $sourceConfigurationHash = (Get-FileHash -LiteralPath $sourceConfiguration).Hash
        if ($sourceConfigurationHash -ne $sourceManifest.MovieConfigurationSHA256) {
            throw 'The saved movie configuration does not match the source run manifest.'
        }
    }
    $Control = [switch](!$PrepareOnly)
    $CheckpointRng = [switch]$true
    $DriveTest = [switch](!$replayMovie -and !$RetailReplayTest)
}
if ($CheckpointRng -and !$Control -and !$sourceRun -and !$RecordMovie -and !$RetailReplayTest -and !$openingRetake) {
    throw 'Use -CheckpointRng with -Control.'
}
if ($DriveTest -and !$Control -and !$sourceRun -and !$RecordMovie) {
    throw 'Use -DriveTest with -Control.'
}
if ($customGameWindow -and !$PrepareOnly) { $Control = [switch]$true }
if ($Control) {
    if (Get-Process -Name 'gta-vc' -ErrorAction SilentlyContinue) {
        throw 'Close the running Vice City session before starting a new controlled session.'
    }
    foreach ($name in 'tas-probe.exe', 'tas-jp-probe.dll') {
        if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot "build\$name") -PathType Leaf)) {
            throw 'Build the x86 TAS probe before launching the interactive session.'
        }
    }
}
$game = (Resolve-Path -LiteralPath (Join-Path $GameDirectory 'gta-vc.exe')).ProviderPath
$fingerprint = & (Join-Path $PSScriptRoot 'inspect-exe.ps1') -Path $game
$jpLaaHash = '969114CCD4BF08D23E1D45608F4AA12ED850C450D55754B8F6E986F48924B122'
$intlLaaHash = '80F9E0D9C0E4925D63F25FE07382A2AAC508E804E0C96F9051459B2103CCD27A'
$jpLaaTest = $fingerprint.SHA256 -eq $jpLaaHash
$intlLaaTest = $fingerprint.SHA256 -eq $intlLaaHash
$laaTest = $jpLaaTest -or $intlLaaTest
$baseImage = 'D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8'
$intlImage = '04E4DB72629EAA786FDD182AC224F4FD6D68806F5F4FE5C1FB5F756DC4DA11D7'
if ($laaTest -ne [bool]$ExpandedAddressSpace) {
    throw 'Choose the separate LAA-enabled game copy only with Expanded address space enabled.'
}
$isIntl = ($fingerprint.Target -eq 'INTL 1.0 reference image') -or $intlLaaTest
$movieBaseImage = if ($isIntl) { $intlImage } else { $baseImage }
if ($laaTest -and (![Environment]::Is64BitOperatingSystem -or !$backgroundStage -or $sourceManifest.GameFiles.'gta-vc.exe' -ne $movieBaseImage)) {
    throw 'LAA test is for frame-zero verification of matching retail movies only.'
}
if (!$laaTest -and $fingerprint.Target -ne 'JP Capcom 2004 reference image' -and !$isIntl) {
    throw "Unsupported executable: $game ($($fingerprint.SHA256))"
}
$gameVersionLabel = if ($isIntl) { 'INTL 1.0' } else { 'JP 2004' }
$expectedGameId = if ($isIntl) { 3 } else { 2 }
$expectedTimestamp = if ($isIntl) { 0x504D6947 } else { 0x40758BC6 }
if ($sourceRun -and $sourceManifest.GameFiles.'gta-vc.exe') {
    $sourceIsIntl = $sourceManifest.GameFiles.'gta-vc.exe' -in $intlImage, $intlLaaHash
    if ($sourceIsIntl -ne $isIntl) {
        throw "Version mismatch: the recording belongs to $(if ($sourceIsIntl) { 'INTL 1.0' } else { 'JP 2004' }), but the selected game folder is $gameVersionLabel."
    }
}
$gameRoot = Split-Path -LiteralPath $game
$gameFiles = [ordered]@{}
foreach ($name in (@('gta-vc.exe') + $patchFiles + @('Mss32.dll', 'data\main.scm'))) {
    $path = Join-Path $gameRoot $name
    if (($name -eq 'd3d8.dll' -or ($experimentalPatches -and $name -in $patchFiles)) -and !(Test-Path -LiteralPath $path -PathType Leaf)) {
        continue
    }
    $gameFiles[$name] = (Get-FileHash -LiteralPath $path).Hash
}
$pluginFiles = if ($experimentalPatches) { Get-PluginFiles $gameRoot $gameFiles } else { [ordered]@{} }
$hasSpeedrunSilentPatch = $gameFiles.Contains('SpeedrunSilentPatchVC.asi') -or
    [bool]($pluginFiles.Keys | Where-Object { [IO.Path]::GetFileName($_) -eq 'SpeedrunSilentPatchVC.asi' } | Select-Object -First 1)
$patchDifferences = @(
    if ($sourceRun) {
        foreach ($name in $patchFiles) {
            if (!$experimentalPatches -and $name -ne 'd3d8.dll') { continue }
            if ($sourceManifest.GameFiles.$name -ne $gameFiles[$name]) { $name }
        }
    }
)
$pluginDifferences = @(if ($sourceRun) { Get-PluginDifferences $sourceManifest.PluginFiles $pluginFiles })
$sourcePluginDifferences = $patchDifferences + $pluginDifferences
if ($sourcePluginDifferences.Count) {
    if (!$AllowPluginChanges) {
        if ($patchDifferences.Count) {
            throw "The imported run has a different graphics or patch configuration for $($patchDifferences[0])."
        }
        throw "The imported run has a different plugin configuration for $($pluginDifferences[0]). Use the recording's plugin setup."
    }
    Write-Warning "Trying the recording with different plugin files: $($sourcePluginDifferences -join ', '). Frame verification still applies."
}

$userSettings = [ordered]@{}
$settingsChanged = @()
$localUserFiles = (Test-Path -LiteralPath (Join-Path $gameRoot 'dinput8.dll') -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $gameRoot 'zz_VC-LocalUserFiles.asi') -PathType Leaf)
$documentsSettingsRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'GTA Vice City User Files'
$gameSettingsRoot = if ($localUserFiles) { Join-Path $gameRoot 'userfiles' } else { $documentsSettingsRoot }
$settingsLocation = if ($localUserFiles) { $gameSettingsRoot } else { 'Documents\GTA Vice City User Files' }
$setFilePath = Join-Path $gameSettingsRoot 'gta_vc.set'
if (Test-Path -LiteralPath $setFilePath -PathType Leaf) {
    $setBytes = [IO.File]::ReadAllBytes($setFilePath)
    if ($setBytes.Length -ge 1700) {
        $langByte = [int]$setBytes[$setBytes.Length - 4]
        if ($isIntl -and $langByte -eq 5) {
            throw "Blocked launch: '$setFilePath' contains JP 2004 settings (language byte 5), which is incompatible with INTL 1.0. Replace or move gta_vc.set in $settingsLocation before launching INTL."
        }
        if (!$isIntl -and $langByte -ge 0 -and $langByte -le 4) {
            throw "Blocked launch: '$setFilePath' contains INTL 1.0 settings (language byte $langByte), which is incompatible with JP 2004. Replace or move gta_vc.set in $settingsLocation before launching JP."
        }
    }
}
foreach ($name in 'gta_vc.set', 'SpeedrunSilentPatchVC.WindowedMode.ini') {
    $path = if ($name -eq 'gta_vc.set') { $setFilePath } else { Join-Path $documentsSettingsRoot $name }
    if (Test-Path -LiteralPath $path -PathType Leaf) {
        $userSettings[$name] = (Get-FileHash -LiteralPath $path).Hash
    }
    # SSP saves desktop position separately from the gameplay and graphics settings in gta_vc.set.
    if ($sourceRun -and $name -eq 'gta_vc.set' -and $sourceManifest.UserSettings.$name -ne $userSettings[$name]) {
        $settingsChanged += $name
    }
}
$bindingProfile=$null
if($RecordedActions -or $RecordMovie -or $openingRetake){
    . "$PSScriptRoot\binding-profile.ps1"
    try {
        $bindingProfile=Get-BindingProfile $setFilePath
        if($bindingProfile.Settings -ne $userSettings['gta_vc.set']){throw 'Settings changed during launch'}
    }catch{if($RecordedActions){throw};$bindingProfile=$null}
}
if($RecordedActions){
    if(!$Movie -or $Draft){throw 'Select an exported movie.'}
    $expectedSettings=(Get-Content -LiteralPath $sourceConfiguration -Raw|ConvertFrom-Json).UserSettings.'gta_vc.set'
    if(!$expectedSettings){throw 'Missing source settings hash'}
    if($bindingProfile.Settings -ne $expectedSettings){
        $ref=$null
        foreach($sidecar in @((Join-Path $sourceRun 'binding-profile.json'),(Join-Path $PSScriptRoot 'binding-reference.json'))){
            if(Test-Path -LiteralPath $sidecar -PathType Leaf){
                $ref=Get-Content -LiteralPath $sidecar -Raw|ConvertFrom-Json
                if($ref.Settings -eq $expectedSettings){break}
            }
        }
        if(!$ref -or $ref.Settings -ne $expectedSettings){throw 'Missing binding-profile.json for these original settings. See README.'}
        Confirm-BindingProfile $ref $bindingProfile $expectedSettings
    }else{$ref=$bindingProfile}
}
if ($settingsChanged.Count -and !$RecordedActions) {
    $settingsMessage = "User settings differ from the source run for $($settingsChanged -join ', '). Keep the original game resolution."
    if ($replayMovie -and !$AllowUserSettingsChange) {
        throw "$settingsMessage Use -AllowUserSettingsChange to try replay with the current settings."
    }
    Write-Warning $settingsMessage
}

# Each run keeps its own launcher log and snapshots in the ignored build tree.
$recordingsRoot = Join-Path $PSScriptRoot 'build\build'
$null = [IO.Directory]::CreateDirectory($recordingsRoot)
$runPrefix = if ($isIntl) { 'intl' } else { 'jp' }
$runStamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$runShortId = [guid]::NewGuid().ToString('N').Substring(0, 8)
$runDirectory = Join-Path $recordingsRoot "$runPrefix-$runStamp-$runShortId"
$null = New-Item -ItemType Directory -Path $runDirectory
if ($RecordingName -and $RecordingName.Trim()) {
    [IO.File]::WriteAllText((Join-Path $runDirectory 'movie.name.txt'), $RecordingName.Trim() + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
}
$launcherName = 'GTAVC-Savestates.exe'
foreach ($name in $launcherName, 'savestate.dll') {
    Copy-Item -LiteralPath (Join-Path $SavestateDirectory $name) -Destination $runDirectory
}

$launcherConfig = Get-Content -LiteralPath (Join-Path $SavestateDirectory 'savestate.ini') -Raw
if ($VirtualizedLoader) {
    Copy-Item -LiteralPath $virtualPath -Destination $runDirectory -Force
} elseif (!$FallbackLoader -and $AssistedReplay -and (Get-FileHash -LiteralPath (Join-Path $sourceRun $Movie)).Hash -eq
    '945366ED3B9304928FC353FDA6950E9E37FBB265AAC0C390B5B68222EC007F11') {
    $legacyProvider = Join-Path $sourceRun 'savestate.dll'
    if (!(Test-Path -LiteralPath $legacyProvider) -or
        (Get-FileHash -LiteralPath $legacyProvider).Hash -ne 'D5A693790F8ED316778B24F945522C584D66519B1D31B6D550E4351738EA52EE') {
        throw 'This recovery profile requires the matching savestate.dll from the original run.'
    }
    Copy-Item -LiteralPath $legacyProvider -Destination $runDirectory -Force
}
foreach ($setting in 'Game', 'Folder', 'Windowed') {
    if ([regex]::Matches($launcherConfig, "(?m)^$setting=[^\r\n]*").Count -ne 1) {
        throw "Expected exactly one $setting setting in savestate.ini."
    }
}
$launcherConfig = [regex]::Replace($launcherConfig, '(?m)^Game=[^\r\n]*', { "Game=$game" })
$launcherConfig = $launcherConfig -creplace '(?m)^Folder=[^\r\n]*', 'Folder='
$windowed = [int] $SavestateWindowed.IsPresent
$sspWindowed = $false
if ($customGameWindow) {
    $sspIni = Join-Path $gameRoot 'SpeedrunSilentPatchVC.ini'
    $sspWindowed = $hasSpeedrunSilentPatch -and $gameFiles.Contains('ddraw.dll') -and
        $gameFiles.Contains('SpeedrunSilentPatchVC.ini') -and
        (Select-String -LiteralPath $sspIni -Pattern '^\s*WindowedMode\s*=\s*(?:1|2|Framed|Borderless)\s*(?:[;#].*)?$' -Quiet)
}
if (!$PSBoundParameters.ContainsKey('SavestateWindowed')) {
    if ($experimentalPatches -and !$hasSpeedrunSilentPatch) { $windowed = 1 }
    if ($customGameWindow) { $windowed = [int](!$sspWindowed) }
}
$launcherConfig = $launcherConfig -creplace '(?m)^Windowed=[^\r\n]*', "Windowed=$windowed"
$stagedProviderIni = Join-Path $runDirectory 'savestate.ini'
Set-Content -LiteralPath $stagedProviderIni -Value $launcherConfig -Encoding Ascii

$manifest = [ordered]@{
    Game = $game
    GameVersion = $gameVersionLabel
    GameTimestamp = ('{0:X8}' -f $expectedTimestamp)
    RecordingName = $(if ($RecordingName) { $RecordingName.Trim() } else { '' })
    CheckpointRng = $CheckpointRng.IsPresent
    GameFiles = $gameFiles
    UserSettings = $userSettings
    CheckpointLoader = $(if ($VirtualizedLoader) { 'Virtualized' } else { 'Current' })
    SavestateFiles = [ordered]@{}
    SavestateWindowed = [bool]$windowed
}
if($RecordedActions -and $Retake){
    [byte[]]$buf=New-Object byte[] 1408
    $null=Get-BindingProfile (Join-Path $settingsRoot 'gta_vc.set') -LiveTable $buf
    [IO.File]::WriteAllBytes("$runDirectory\local-controls.bin",$buf)
}
if($RecordedActions){
    $manifest.RecordedActions=$true
    $manifest.SourceSettingsSHA256=$expectedSettings
    $manifest.BindingsChanged=($expectedSettings -ne $bindingProfile.Settings)
    $ref|ConvertTo-Json|Set-Content -LiteralPath "$runDirectory\binding-profile.json" -Encoding ascii
}elseif($bindingProfile -and !$Movie){
    $bindingProfile|ConvertTo-Json|Set-Content -LiteralPath "$runDirectory\binding-profile.json" -Encoding ascii
}
if ($experimentalPatches) {
    $manifest.ExperimentalOptionalPatches = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'confine-cursor.v1') -Value 'VCTASJP-CURSOR1' -Encoding Ascii
    $manifest.ConfineCursor = $true
}
if ($LockCursorWhileStepping) {
    Set-Content -LiteralPath (Join-Path $runDirectory 'lock-step-cursor.v1') -Value 'VCTASJP-CURSOR1' -Encoding Ascii
    $manifest.LockCursorWhileStepping = $true
}
if ($customGameWindow) {
    $style = @{ Default = 0; Framed = 1; Borderless = 2 }[$GameWindowStyle]
    $windowOptions = 'VCTASJP-WINDOW1 {0} {1} {2} {3} {4}' -f $style, [int]$positionGameWindow, $GameWindowX, $GameWindowY, [int]$sspWindowed
    Set-Content -LiteralPath (Join-Path $runDirectory 'game-window.v1') -Value $windowOptions -Encoding Ascii
    $manifest.GameWindowStyle = $GameWindowStyle
    if ($positionGameWindow) { $manifest.GameWindowPosition = @{ X = $GameWindowX; Y = $GameWindowY } }
}
if ($pluginFiles.Count) { $manifest.PluginFiles = $pluginFiles }
if ($localUserFiles) { $manifest.LocalUserFiles = $true }
if ($sourcePluginDifferences.Count) { $manifest.SourcePluginDifferences = $sourcePluginDifferences }
if ($PreciseMouse) { $manifest.PreciseMouse = $true }
if ($RetailReplayTest) {
    $manifest.RetailReplayTest = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'retail-replay-test.v1') -Value 'VCTASJP-RETAIL-TEST1' -Encoding Ascii
}
$driveTrace = $null
if ($FreshTest) {
    $driveTrace = Join-Path $runDirectory 'fresh.tsv'
    if ($OpeningTrace) {
        Copy-Item -LiteralPath (Resolve-Path -LiteralPath $OpeningTrace) -Destination $driveTrace
    } else {
        & (Join-Path $PSScriptRoot 'new-drive-trace.ps1') -Neutral -Opening:$OpeningTest -OpeningSkipFrame $OpeningSkipFrame |
            Set-Content -LiteralPath $driveTrace -Encoding Ascii
    }
    $manifest.FreshTraceSHA256 = (Get-FileHash -LiteralPath $driveTrace).Hash
    if ($OpeningClockLog) {
        $clockLog = (Resolve-Path -LiteralPath $OpeningClockLog).ProviderPath
        $clockManifest = Get-Content -LiteralPath (Join-Path (Split-Path -Parent $clockLog) 'manifest.json') -Raw |
            ConvertFrom-Json
        $clockGameMatches = if ($clockManifest.GameFiles.'gta-vc.exe') {
            $clockManifest.GameFiles.'gta-vc.exe' -eq $fingerprint.SHA256
        } else {
            $clockManifest.Game -eq $game
        }
        if (!$clockManifest.OpeningTest -or !$clockGameMatches -or
            $clockManifest.FreshTraceSHA256 -ne $manifest.FreshTraceSHA256) {
            throw 'The opening clock log requires the same JP executable and opening input trace.'
        }
        if ($experimentalPatches) {
            foreach ($name in $patchFiles) {
                if ($clockManifest.GameFiles.$name -ne $manifest.GameFiles[$name]) {
                    throw "The opening clock log was captured with a different graphics or patch configuration for $name."
                }
            }
            $pluginDifference = Get-PluginDifferences $clockManifest.PluginFiles $pluginFiles | Select-Object -First 1
            if ($pluginDifference) {
                throw "The opening clock log was captured with a different plugin configuration for $pluginDifference."
            }
        }
        $stagedClock = Join-Path $runDirectory 'opening-clock.log'
        Copy-Item -LiteralPath $clockLog -Destination $stagedClock
        $manifest.OpeningClockSHA256 = (Get-FileHash -LiteralPath $stagedClock).Hash
    }
    $manifest.FixedMenu = $FixedMenu.IsPresent
    $manifest.OpeningTest = $OpeningTest.IsPresent
    if ($openingRetake) { $manifest.OpeningRetakeFrame = $OpeningRetakeFrame }
    if ($OpeningSkipFrame) { $manifest.OpeningSkipFrame = $OpeningSkipFrame }
} elseif ($DriveTest -and !$sourceRun) {
    $driveTrace = Join-Path $runDirectory 'drive.tsv'
    & (Join-Path $PSScriptRoot 'new-drive-trace.ps1') | Set-Content -LiteralPath $driveTrace -Encoding Ascii
    $manifest.DriveTraceSHA256 = (Get-FileHash -LiteralPath $driveTrace).Hash
}
$priorClockAssets = if ($sourceRun) { $sourceManifest.MissionAudioClockAssets }
if ($MissionAudioClock -or $priorClockAssets) {
    $retailClips = Get-JpMissionAudioFiles $game $isIntl
    $clockAssets = [ordered]@{}
    $clipNames = [ordered]@{}
    if ($priorClockAssets) {
        foreach ($property in $priorClockAssets.PSObject.Properties) {
            if ($property.Name -cnotmatch '^[a-z0-9_]{1,8}$') {
                throw 'Invalid mission audio name in the source run manifest.'
            }
            $clipNames[$property.Name] = $true
        }
    }
    if ($MissionAudioClock) {
        foreach ($clip in $retailClips.Keys) { $clipNames[$clip] = $true }
    }
    $assetsByPath = @{}
    foreach ($clip in $clipNames.Keys) {
        $file = $retailClips[$clip]
        if (!$file) { throw "Unknown mission audio label in the source run manifest: $clip" }
        if (!$assetsByPath.ContainsKey($file)) {
            $assetsByPath[$file] = Read-MissionClockClip (Join-Path $gameRoot $file)
        }
        $asset = $assetsByPath[$file]
        $prior = if ($priorClockAssets) { $priorClockAssets.PSObject.Properties[$clip] }
        if ($prior -and $prior.Value.SHA256 -ne $asset.SHA256) {
            throw "The saved run used a different mission audio file for $clip ($file)."
        }
        $clockAssets[$clip] = $asset
    }
    $manifest.MissionAudioClockAssets = $clockAssets
    if ($MissionAudioClock) {
        # First positive retail script poll at 30 Hz for each measured JP WAV.
        $measuredFinishFrames = @{
            '98788BBB2C8B6074CF96734AC67705F0C54B5CC75EEBB131C2C8339218887593' = 57
            'E85D54B7C28FB4102E0B65FB24384A5084C8FF7993DED16C5ABE32C582B4B360' = 57
            'D66C102ED958137B45428C7D7903D87088A2DB44550D809574B3FCE8F4A5A2C9' = 101 # mob_11a
            'A451BF0E1DDD88037EDE68051F01CDF342D99FDB8E124D6F11ABD11EF1C62680' = 43  # mob_11b
            '949172FE57451ED89D2756B24007616BD93C32E759F118994EC4E29D6098AA0A' = 146 # mob_11c
            'A863467CDE9BDAC0221ACD184807AB5813621427476A7B5AB08947C528B00868' = 40  # mob_11d
            '79E0347A983BABEEFDD482473B027DFB302C38C069E061FA5942877849B714FE' = 184 # mob_11e
            '111DB0DBA46597EFC25649C171FBD3CBFCD79D8E0E026EE623C95684C80D7EAE' = 33  # mob_11f
        }
        $finishFrames = [ordered]@{}
        foreach ($clip in $clockAssets.Keys) {
            $asset = $clockAssets[$clip]
            $measured = $measuredFinishFrames[$asset.SHA256]
            $finishFrames[$clip] = if ($measured) { $measured } else { $asset.Frames + 1 }
        }
        $manifest.MissionAudioClockFinishFrames = $finishFrames
        $marker = @('VCTASJP-MISSION-CLOCK4 {0}' -f $finishFrames.Count)
        $marker += foreach ($clip in $finishFrames.Keys) { '{0} {1}' -f $clip, $finishFrames[$clip] }
        Set-Content -LiteralPath (Join-Path $runDirectory 'mission-audio-clock.v1') -Value $marker -Encoding Ascii
    }
}
foreach ($name in $launcherName, 'savestate.dll', 'savestate.ini') {
    $manifest.SavestateFiles[$name] = (Get-FileHash -LiteralPath (Join-Path $runDirectory $name)).Hash
}
if ($sourceRun) {
    if ($crossPluginReplay -and $Movie -and $sourceManifest.Game -and $sourceManifest.Game -ne $game) {
        Set-Content -LiteralPath (Join-Path $runDirectory 'rebase-checkpoint-directory.v1') -Value 'VCTASJP-DIR1' -Encoding Ascii
        $manifest.RebaseCheckpointDirectory = $true
    }
    $presentationPluginsChanged = $sourcePluginDifferences | Where-Object {
        [IO.Path]::GetFileName($_) -in 'ddraw.dll', 'SpeedrunSilentPatchVC.asi'
    } | Select-Object -First 1
    $tryOtherWindowMode = ($replayMovie -and $experimentalPatches -and !$hasSpeedrunSilentPatch -and $windowed -eq 1) -or
        ($AllowPluginChanges -and $presentationPluginsChanged) -or ($replayMovie -and $customGameWindow)
    foreach ($category in 'GameFiles', 'SavestateFiles') {
        foreach ($entry in $manifest[$category].GetEnumerator()) {
            if ($AllowPluginChanges -and $category -eq 'GameFiles' -and $entry.Key -in $patchDifferences) { continue }
            if ($laaTest -and $category -eq 'GameFiles' -and $entry.Key -eq 'gta-vc.exe' -and $entry.Value -eq $fingerprint.SHA256) {
                $manifest.ExperimentalLargeAddressAware = $true
                $manifest.OriginalMovieImage = $movieBaseImage
                continue
            }
            $sourceProperty = $sourceManifest.$category.PSObject.Properties[$entry.Key]
            if ($category -eq 'SavestateFiles' -and $entry.Key -eq 'savestate.dll' -and $sourceProperty -and
                $sourceProperty.Value -ne $entry.Value -and
                (($VirtualizedLoader -and $entry.Value -in $knownVirtualHashes) -or (($FallbackLoader -and $sourceProperty.Value -in $knownVirtualHashes) -or (($VirtualizedLoader -or $FallbackLoader) -and $sourceProperty.Value -eq 'F9599EE10B9F905BCF9774DC983B8E48D0F9B5F7AE80EDD87B2EF67C3B02CFF1')))) {
                $manifest.SourceLoaderSHA256 = $sourceProperty.Value
                if (!$ResultJson) { Write-Warning 'Using a different checkpoint loader. Verify the replay.' }
                continue
            }
            if ($category -eq 'SavestateFiles' -and $entry.Key -eq 'savestate.ini' -and
                $sourceProperty -and $sourceProperty.Value -ne $entry.Value -and
                $sourceManifest.Game -and ($sourceManifest.Game -cne $game -or $tryOtherWindowMode)) {
                $stagedIni = [IO.File]::ReadAllText((Join-Path $runDirectory 'savestate.ini'), [Text.Encoding]::ASCII)
                $sourceIni = [regex]::Replace($stagedIni, '(?m)^Game=[^\r\n]*', { "Game=$($sourceManifest.Game)" })
                $hasher = [Security.Cryptography.SHA256]::Create()
                try {
                    $sourceIniHash = [BitConverter]::ToString($hasher.ComputeHash([Text.Encoding]::ASCII.GetBytes($sourceIni))).Replace('-', '')
                    if ($sourceIniHash -eq $sourceProperty.Value) { continue }
                    if ($tryOtherWindowMode) {
                        # Accept the other presentation mode if all other provider settings match.
                        $sourceIni = $sourceIni -creplace '(?m)^Windowed=[01](?=\r?$)', "Windowed=$(1 - $windowed)"
                        $sourceIniHash = [BitConverter]::ToString($hasher.ComputeHash([Text.Encoding]::ASCII.GetBytes($sourceIni))).Replace('-', '')
                        if ($sourceIniHash -eq $sourceProperty.Value) {
                            $manifest.SourceSavestateWindowModeDiffers = $true
                            continue
                        }
                    }
                } finally { $hasher.Dispose() }
            }
            if (!$sourceProperty -or $sourceProperty.Value -ne $entry.Value) {
                throw "The imported run used a different file for $($entry.Key)."
            }
        }
    }
    $sourceSlot = Join-Path $sourceRun 'savestates\slot01.sast'
    $sourceCheckpoint = Join-Path $sourceRun 'checkpoint.v1'
    $slotHash = (Get-FileHash -LiteralPath $sourceSlot).Hash
    $metadata = (Get-Content -LiteralPath $sourceCheckpoint -Raw).Trim() -split '\s+'
    $legacyCheckpoint = $metadata.Count -eq 13 -and $metadata[0] -ceq 'VCTASC01'
    $streamingCheckpoint = (($metadata.Count -eq 14 -and $metadata[0] -ceq 'VCTASC02') -or
        ($metadata.Count -eq 21 -and $metadata[0] -ceq 'VCTASC03')) -and
        $metadata[13] -match '^[0-9a-f]{8}$'
    if ((!$legacyCheckpoint -and !$streamingCheckpoint) -or $metadata[1] -ne $slotHash) {
        throw 'The imported checkpoint metadata does not match slot 1.'
    }
    $slots = Join-Path $runDirectory 'savestates'
    $null = New-Item -ItemType Directory -Path $slots
    Copy-Item -LiteralPath $sourceSlot -Destination (Join-Path $slots 'slot01.sast')
    Copy-Item -LiteralPath $sourceCheckpoint -Destination (Join-Path $runDirectory 'checkpoint-import.v1')
    if ($replayMovie) {
        $sourceMovie = if ($Draft) { $Draft } else { Join-Path $sourceRun $Movie }
        $stagedMovie = Join-Path $runDirectory 'movie-input.vctas'
        Copy-Item -LiteralPath $sourceMovie -Destination $stagedMovie
        if($RecordedActions){
            $audit=& "$PSScriptRoot\build\binding-audit.exe" $stagedMovie
            if($LASTEXITCODE -ne 0 -or !$audit){throw 'Movie does not contain valid recorded pad input'}
            $audit|Set-Content -LiteralPath "$runDirectory\binding-audit.txt" -Encoding ascii
        }
        $sourceClips = Join-Path $sourceRun 'retail-clips'
        if (Test-Path -LiteralPath $sourceClips -PathType Container) {
            $clips = @(Get-ChildItem -LiteralPath $sourceClips -File | Where-Object {
                $_.Name -cmatch '^[0-9a-f]{16}\.rep$' -and $_.Length -gt 0 -and $_.Length -le 4MB
            })
            if ($clips.Count) {
                $stagedClips = New-Item -ItemType Directory -Path (Join-Path $runDirectory 'retail-clips')
                foreach ($clip in $clips) {
                    $destination = Join-Path $stagedClips.FullName $clip.Name
                    try { New-Item -ItemType HardLink -Path $destination -Target $clip.FullName -ErrorAction Stop | Out-Null }
                    catch { Copy-Item -LiteralPath $clip.FullName -Destination $destination }
                }
            }
        }
        if ($Draft) {
            $manifest.Draft = $Draft
            $manifest.PreviewFrame = $PreviewFrame
            $draftOptions = 'VCTASJD1 {0} {1}' -f $PreviewFrame, $sourceConfigurationHash
            Set-Content -LiteralPath (Join-Path $runDirectory 'draft-options.v1') -Value $draftOptions -Encoding Ascii
            if (!$PreviewFrame) {
                Copy-Item -LiteralPath $sourceCheckpoint -Destination (Join-Path $runDirectory 'checkpoint.v1')
            }
        } else {
            $manifest.Movie = $Movie
        }
        if ($ControlTrace) {
            $stagedControlTrace = Join-Path $runDirectory 'control-trace.tsv'
            Copy-Item -LiteralPath $ControlTrace -Destination $stagedControlTrace
            $manifest.ControlTraceSHA256 = (Get-FileHash -LiteralPath $stagedControlTrace).Hash
        }
        $manifest.MovieSHA256 = (Get-FileHash -LiteralPath $stagedMovie).Hash
        # Only list nearby candidates. The controller independently verifies the
        # staged movie hash, snapshot, completed batches and per-frame digests.
        if ($BatchFrames -and !$Draft -and !$AssistedReplay -and !$ClockTrace) {
            $roots = @($recordingsRoot, (Split-Path -Parent $sourceRun)) | Select-Object -Unique
            $logs = foreach ($root in $roots) {
                if (!$root) { continue }
                foreach ($dir in Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(?:jp|intl)-' }) {
                    if ($dir.FullName -eq $runDirectory -or ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
                    $info = Join-Path $dir.FullName 'manifest.json'
                    if (Select-String -LiteralPath $info -Pattern ('"MovieSHA256"\s*:\s*"'+$manifest.MovieSHA256+'"') -Quiet -ErrorAction SilentlyContinue) {
                        Get-ChildItem -LiteralPath $dir.FullName -File -Filter 'control-*.log' -ErrorAction SilentlyContinue
                    }
                }
            }
            if ($logs) {
                $paths = @($logs | Sort-Object LastWriteTime -Descending | Select-Object -First 16 -ExpandProperty FullName)
                [IO.File]::WriteAllLines((Join-Path $runDirectory 'timing-references.v1'),[string[]]$paths,[Text.UTF8Encoding]::new($false))
            }
        }
        if ($BatchFrames) {
            $manifest.BatchFrames = $BatchFrames
            Set-Content -LiteralPath (Join-Path $runDirectory 'batch-frames.v1') -Value $BatchFrames -Encoding Ascii
        }
        if ($NativeDialogueFrom) {
            $manifest.NativeDialogueFrom = $NativeDialogueFrom
            Set-Content -LiteralPath (Join-Path $runDirectory 'native-dialogue-frame.v1') -Value $NativeDialogueFrom -Encoding Ascii
        }
        if ($ClockTrace) {
            $stagedClock = Join-Path $runDirectory 'clock-trace.log'
            Copy-Item -LiteralPath $ClockTrace -Destination $stagedClock
            $manifest.ClockTraceSHA256 = (Get-FileHash -LiteralPath $stagedClock).Hash
        }
        if ($PreviewFrame -and $Movie) {
            $manifest.PreviewFrame = $PreviewFrame
            Set-Content -LiteralPath (Join-Path $runDirectory 'clock-preview-frame.v1') -Value $PreviewFrame -Encoding Ascii
        }
        if ($PreviewWithoutBlur) {
            $manifest.PreviewWithoutBlur = $true
            Set-Content -LiteralPath (Join-Path $runDirectory 'preview-without-blur.v1') -Value 'VCTASJP-PREVIEW-BLUR1' -Encoding Ascii
        }
        if ($Retake -or $ReplayCheckpoint) {
            if ($Retake) { $manifest.Retake = $true }
            Copy-Item -LiteralPath $sourceCheckpoint -Destination (Join-Path $runDirectory 'checkpoint.v1')
            $timelineNames = $sourceMovie + '.names.v1'
            if ((Test-Path -LiteralPath $timelineNames -PathType Leaf) -and (Get-Item -LiteralPath $timelineNames).Length -le 20000096) {
                Copy-Item -LiteralPath $timelineNames -Destination (Join-Path $runDirectory 'timeline-names-import.v1')
            }
            $timelineCheckpoints = $sourceMovie + '.checkpoints.v1'
            if (Test-Path -LiteralPath $timelineCheckpoints -PathType Leaf) {
                if ((Get-Item -LiteralPath $timelineCheckpoints).Length -le 800096) {
                    Copy-Item -LiteralPath $timelineCheckpoints -Destination (Join-Path $runDirectory 'timeline-checkpoints-import.v1')
                } else {
                    Write-Warning 'The checkpoint marker file is too large and was skipped.'
                }
            }
            $snapshotIndex = $sourceMovie + '.snapshots.v1'
            if ($FromFrameZero) { $manifest.FromFrameZero = $true }
            if (!$FromFrameZero -and (Test-Path -LiteralPath $snapshotIndex -PathType Leaf) -and
                (Get-Item -LiteralPath $snapshotIndex).Length -le 7400096) {
                $points = @(Get-Content -LiteralPath $snapshotIndex)
                if ($points.Count -gt 1 -and $points[0] -ieq "VCTASJP-SNAPSHOTS1 $($manifest.MovieSHA256)") {
                    $snapshotDirectory = Join-Path $runDirectory 'checkpoint-snapshots'
                    $null = New-Item -ItemType Directory -Path $snapshotDirectory
                    $pointIndex = [System.Collections.Generic.List[string]]::new()
                    $pointIndex.Add($points[0])
                    foreach ($point in ($points | Select-Object -Skip 1)) {
                        if ($point -cnotmatch '^[1-9][0-9]{0,5} ([0-9a-f]{64})$') { continue }
                        if ($ReplayCheckpoint -and !$point.StartsWith("$ReplayCheckpoint ")) { continue }
                        $hash = $Matches[1]
                        $snapshot = Join-Path $sourceRun "checkpoint-snapshots\$hash.sast"
                        $pointMetadata = Join-Path $sourceRun "checkpoint-snapshots\$hash.v1"
                        if (!(Test-Path -LiteralPath $snapshot -PathType Leaf) -or
                            !(Test-Path -LiteralPath $pointMetadata -PathType Leaf)) { continue }
                        $target = Join-Path $snapshotDirectory "$hash.sast"
                        if (!(Test-Path -LiteralPath $target -PathType Leaf)) {
                            try { $null = New-Item -ItemType HardLink -Path $target -Target $snapshot -ErrorAction Stop }
                            catch { Copy-Item -LiteralPath $snapshot -Destination $target }
                            Copy-Item -LiteralPath $pointMetadata -Destination $snapshotDirectory
                        }
                        $pointIndex.Add($point)
                    }
                    if ($pointIndex.Count -gt 1) {
                        Set-Content -LiteralPath (Join-Path $runDirectory 'timeline-snapshots-import.v1') -Value $pointIndex -Encoding Ascii
                        # The provider enumerates occupied slots at process startup.
                        # Slot 2 stays disk-only and is replaced with the chosen file when seeking.
                        Copy-Item -LiteralPath $sourceSlot -Destination (Join-Path $slots 'slot02.sast')
                    }
                }
            }
            if ($Retake) {
                Set-Content -LiteralPath (Join-Path $runDirectory 'retake.v1') -Value 'VCTASJP-RETAKE1' -Encoding Ascii
            } else {
                if (!(Test-Path -LiteralPath (Join-Path $runDirectory 'timeline-snapshots-import.v1'))) {
                    throw 'Replay checkpoint missing or from a different movie. Refresh the library.'
                }
                $manifest.ReplayCheckpoint = $ReplayCheckpoint
                Set-Content -LiteralPath (Join-Path $runDirectory 'replay-checkpoint.v1') -Value $ReplayCheckpoint -Encoding Ascii
            }
        }
        if ($TraceStreamingFrame) {
            $manifest.TraceStreamingFrame = $TraceStreamingFrame
            Set-Content -LiteralPath (Join-Path $runDirectory 'streaming-trace-frame.v1') -Value $TraceStreamingFrame -Encoding Ascii
        }
        if ($SampleStreamingFrame) {
            $manifest.SampleStreamingFrame = $SampleStreamingFrame
            Set-Content -LiteralPath (Join-Path $runDirectory 'streaming-sample-frame.v1') -Value $SampleStreamingFrame -Encoding Ascii
        }
        if ($TraceStreamingCountdown) {
            $manifest.TraceStreamingCountdown = $TraceStreamingCountdown
            Set-Content -LiteralPath (Join-Path $runDirectory 'streaming-countdown-frame.v1') -Value $TraceStreamingCountdown -Encoding Ascii
        }
        if ($TraceStreamingGate) {
            $manifest.TraceStreamingGate = @($TraceStreamingGate | Sort-Object -Unique)
            $gateOptions = $manifest.TraceStreamingGate -join ' '
            Set-Content -LiteralPath (Join-Path $runDirectory 'streaming-gate-frames.v1') -Value $gateOptions -Encoding Ascii
        }
        if ($TraceStreamingIO) {
            $manifest.TraceStreamingIO = $TraceStreamingIO
            Set-Content -LiteralPath (Join-Path $runDirectory 'streaming-io-frame.v1') -Value $TraceStreamingIO -Encoding Ascii
        }
        if ($settingsChanged.Count) { $manifest.AllowUserSettingsChange = $true }
    } elseif (!$RetailReplayTest) {
        $sourceTrace = Join-Path $sourceRun 'drive.tsv'
        $traceHash = (Get-FileHash -LiteralPath $sourceTrace).Hash
        if ($sourceManifest.DriveTraceSHA256 -ne $traceHash) {
            throw 'The imported drive trace does not match the source run manifest.'
        }
        $driveTrace = Join-Path $runDirectory 'drive.tsv'
        Copy-Item -LiteralPath $sourceTrace -Destination $driveTrace
        $manifest.DriveTraceSHA256 = $traceHash
    }
    $manifest.ImportedSlotSHA256 = $slotHash
    $manifest.SourceRun = $sourceRun
    $manifest.SourceSettingsDifferences = $settingsChanged
}
if ($ResumeCheckpoint) {
    $point = (Resolve-Path -LiteralPath $ResumeCheckpoint).ProviderPath
    $snapshot = [IO.Path]::ChangeExtension($point, '.sast')
    if ([IO.Path]::GetExtension($point) -ne '.v1' -or
        !(Test-Path -LiteralPath $point -PathType Leaf) -or (Get-Item -LiteralPath $point).Length -gt 512 -or
        !(Test-Path -LiteralPath $snapshot -PathType Leaf)) {
        throw 'Choose an archived .v1 checkpoint with its matching .sast file.'
    }
    $state = (Get-Content -LiteralPath $point -Raw).Trim() -split '\s+'
    if ($state.Count -ne 21 -or $state[0] -cne 'VCTASC03' -or
        $state[1] -ne (Get-FileHash -LiteralPath $snapshot).Hash) {
        throw 'The checkpoint snapshot and its TAS metadata do not match.'
    }
    $slots = New-Item -ItemType Directory -Path (Join-Path $runDirectory 'savestates')
    Copy-Item -LiteralPath $snapshot -Destination (Join-Path $slots.FullName 'slot01.sast')
    Copy-Item -LiteralPath $point -Destination (Join-Path $runDirectory 'checkpoint-import.v1')
    Copy-Item -LiteralPath $point -Destination (Join-Path $runDirectory 'checkpoint.v1')
    Set-Content -LiteralPath (Join-Path $runDirectory 'resume-checkpoint.v1') -Value 'VCTASJP-RESUME1' -Encoding Ascii
    $manifest.ResumeCheckpoint = $point
    $manifest.ResumeCursor = [long]$state[2]
}
if ($RecordMovie -or $replayMovie -or $openingRetake) {
    $configurationPath = Join-Path $runDirectory 'movie-configuration.json'
    if ($Movie) {
        Copy-Item -LiteralPath $sourceConfiguration -Destination $configurationPath
    } else {
        $encoding = [Text.UTF8Encoding]::new($false)
        $configuration = [ordered]@{
            Adapter = 'JP checkpoint gameplay v1'
            GameFiles = $manifest.GameFiles
            UserSettings = $manifest.UserSettings
            SavestateFiles = $manifest.SavestateFiles
        }
        if ($pluginFiles.Count) { $configuration.PluginFiles = $pluginFiles }
        [IO.File]::WriteAllText($configurationPath, ($configuration | ConvertTo-Json -Compress -Depth 4), $encoding)
    }
    $configurationHash = (Get-FileHash -LiteralPath $configurationPath).Hash
    $movieImage = if ($laaTest) { $movieBaseImage } else { $fingerprint.SHA256 }
    $settings = 'VCTASJP1 {0} {1}' -f $movieImage, $configurationHash
    Set-Content -LiteralPath (Join-Path $runDirectory 'movie-settings.v1') -Value $settings -Encoding Ascii
    $manifest.MovieConfigurationSHA256 = $configurationHash
}
if ($TraceRngFrame) {
    $manifest.TraceRngFrame = $TraceRngFrame
    Set-Content -LiteralPath (Join-Path $runDirectory 'rng-trace-frame.v1') -Value $TraceRngFrame -Encoding Ascii
}
if ($TraceRngMismatch) {
    $manifest.TraceRngMismatch = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'rng-trace-mismatch.v1') -Value 'VCTASJP-RNG-MISMATCH1' -Encoding Ascii
}
if ($TraceMission) {
    $manifest.TraceMission = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'trace-mission.v1') -Value 'VCTASJP-MISSION-TRACE1' -Encoding Ascii
}
if ($ConstantRng) {
    $manifest.ConstantRng = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'constant-rng.v1') -Value 'VCTASJP-CONSTANT-RNG1' -Encoding Ascii
}
if ($NoRestore) {
    $manifest.NoRestore = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'no-restore.v1') -Value 'VCTASJP-NO-RESTORE1' -Encoding Ascii
}
if ($NoDonorRestore) {
    $manifest.NoDonorRestore = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'no-donor.v1') -Value 'VCTASJP-NO-DONOR1' -Encoding Ascii
}
if ($TrafficMonitor) {
    $manifest.TrafficMonitor = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'traffic.v1') -Value 'VCTASJP-TRAFFIC1' -Encoding Ascii
    Copy-Item -LiteralPath (Join-Path $gameRoot 'data\default.ide') -Destination (Join-Path $runDirectory 'traffic-models.ide')
}
if ($TraceScriptCommands) {
    $manifest.TraceScriptCommands = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'trace-script-commands.v1') -Value 'VCTASJP-SCRIPT-COMMANDS1' -Encoding Ascii
}
# Preserve the movie's render work when showing the original fade overlay.
$recordedPreview = $Movie -and !$Draft -and $sourceRun -and (
    $sourceManifest.PreviewWithoutFade -or $sourceManifest.PreserveFadeRender -or
    (Test-Path -LiteralPath (Join-Path $sourceRun 'preview-without-fade.v1') -PathType Leaf) -or
    (Test-Path -LiteralPath (Join-Path $sourceRun 'preserve-fade-render.v1') -PathType Leaf))
if ($recordedPreview -and !$PreviewWithoutFade) {
    $manifest.PreserveFadeRender = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'preserve-fade-render.v1') -Value 'VCTASJP-FADE-OVERLAY1' -Encoding Ascii
}
if ($PreviewWithoutFade) {
    $manifest.PreviewWithoutFade = $true
    Set-Content -LiteralPath (Join-Path $runDirectory 'preview-without-fade.v1') -Value 'VCTASJP-PREVIEW-FADE1' -Encoding Ascii
}
if ($VirtualizedLoader -and $manifest.SavestateFiles['savestate.dll'] -notin $knownVirtualHashes) { throw 'Staged virtual loader hash mismatch.' }
if ($FallbackLoader -and $manifest.SavestateFiles['savestate.dll'] -in $knownVirtualHashes) { throw 'Select the original provider folder in Settings for fallback mode.' }
if ($DiskCheckpointLoads -or $ReuseCheckpointGraphics) {
    # Keep the provider fingerprint tied to the original configuration. The
    # disk loader checks the arena base and used size, not the old reservation.
    $arenaSetting = [regex]::new('(?im)^[ \t]*ArenaMB[ \t]*=[ \t]*(\d+)[ \t]*(?:[;#][^\r\n]*)?(?=\r?$)')
    $arenaMatch = $arenaSetting.Matches($launcherConfig)
    $configuredArenaMB = 0
    if ($arenaMatch.Count -eq 1 -and [int]::TryParse($arenaMatch[0].Groups[1].Value, [ref]$configuredArenaMB) -and
        $configuredArenaMB -gt 128) {
        $usedBytes = 0L
        $knownLayout = $true
        foreach ($folder in 'savestates', 'checkpoint-snapshots') {
            $snapshotFolder = Join-Path $runDirectory $folder
            if (!(Test-Path -LiteralPath $snapshotFolder -PathType Container)) { continue }
            foreach ($snapshotFile in Get-ChildItem -LiteralPath $snapshotFolder -File -Filter '*.sast') {
                $stream = [IO.File]::OpenRead($snapshotFile.FullName)
                try {
                    if ($stream.Length -lt 44) {
                        $knownLayout = $false
                        break
                    }
                    $header = [byte[]]::new(44)
                    if ($stream.Read($header, 0, $header.Length) -ne $header.Length -or
                        [BitConverter]::ToUInt32($header, 0) -ne 0x33535353 -or
                        [BitConverter]::ToUInt32($header, 4) -notin 4, 5 -or
                        [BitConverter]::ToUInt32($header, 8) -ne $expectedGameId -or
                        [BitConverter]::ToUInt32($header, 12) -ne $expectedTimestamp) {
                        $knownLayout = $false
                        break
                    }
                    $arenaBytes = [Math]::Max([long][BitConverter]::ToUInt32($header, 36),
                        [long][BitConverter]::ToUInt32($header, 40) * 4096)
                    $usedBytes = [Math]::Max($usedBytes, $arenaBytes)
                } finally { $stream.Dispose() }
            }
            if (!$knownLayout) { break }
        }
        if ($knownLayout) {
            # Leave room for later streaming while freeing address space for D3D8.
            $arenaMB = [int][Math]::Min($configuredArenaMB,
                [Math]::Max(128, [Math]::Ceiling($usedBytes / 1MB / 16) * 16 + 32))
            if ($arenaMB -lt $configuredArenaMB) {
                $launcherConfig = $arenaSetting.Replace($launcherConfig, "ArenaMB=$arenaMB", 1)
                $manifest.StagedSavestateArenaMB = $arenaMB
            }
        }
    }
    $labSection = [regex]::new('(?im)^[ \t]*\[Lab\][^\r\n]*(?:\r?\n|$)(?:(?![ \t]*\[)[^\r\n]*(?:\r?\n|$))*')
    $setting = [regex]::new('(?im)^[ \t]*ForceRecreate[ \t]*=[^\r\n]*')
    $recreateSetting = if ($ReuseCheckpointGraphics) { 'ForceRecreate=0' } else { 'ForceRecreate=1' }
    if ($labSection.IsMatch($launcherConfig)) {
        $launcherConfig = $labSection.Replace($launcherConfig, {
            param($match)
            if ($setting.IsMatch($match.Value)) {
                return $setting.Replace($match.Value, $recreateSetting)
            }
            return $match.Value.TrimEnd([char[]]"`r`n") +
                "`r`n$recreateSetting`r`n"
        }, 1)
    } else {
        $launcherConfig = $launcherConfig.TrimEnd([char[]]"`r`n") + "`r`n`r`n[Lab]`r`n$recreateSetting"
    }
    Set-Content -LiteralPath $stagedProviderIni -Value $launcherConfig -Encoding Ascii
    $manifest.DiskCheckpointLoads = !$ReuseCheckpointGraphics
    $manifest.ReuseCheckpointGraphics = $ReuseCheckpointGraphics.IsPresent
    $manifest.StagedSavestateIniSHA256 = (Get-FileHash -LiteralPath $stagedProviderIni).Hash
    Set-Content -LiteralPath (Join-Path $runDirectory 'disk-checkpoint-loads.v1') -Value 'VCTASJP-DISK1' -Encoding Ascii
}
if ($AssistedReplay) {
    Set-Content -LiteralPath (Join-Path $runDirectory 'assisted-replay.v1') -Value '1' -Encoding Ascii
    $profilePath = [IO.Path]::ChangeExtension($sourceMovie, '.recovery.tsv')
    if ($manifest.MovieSHA256 -eq '945366ED3B9304928FC353FDA6950E9E37FBB265AAC0C390B5B68222EC007F11' -and
        (Test-Path -LiteralPath $profilePath -PathType Leaf)) {
        if ((Get-Item -LiteralPath $profilePath).Length -gt 256KB) { throw 'Recovery profile is too large.' }
        $profile = @(Get-Content -LiteralPath $profilePath)
        if ($profile.Count -ne 1806 -or $profile[0] -ne "VCTAS-RECOVERY1 $($manifest.MovieSHA256)") {
            throw 'Recovery profile does not match the recording.'
        }
        Set-Content -LiteralPath (Join-Path $runDirectory 'world.txt') -Value $profile[1..1805] -Encoding Ascii
        Set-Content -LiteralPath (Join-Path $runDirectory 'continuous-86355.v1') -Value '1' -Encoding Ascii
        Set-Content -LiteralPath (Join-Path $runDirectory 'presentation-menu.v1') -Value '1' -Encoding Ascii
        Set-Content -LiteralPath (Join-Path $runDirectory 'rng-trace-frame.v1') -Value '70116' -Encoding Ascii
    }
}
if ($ShowReplayPanels -and $replayMovie) {
    Set-Content -LiteralPath (Join-Path $runDirectory 'replay-panels.v1') -Value '1' -Encoding Ascii
}
$manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $runDirectory 'manifest.json') -Encoding UTF8

$launcherId = $null
if (!$PrepareOnly) {
    if ($Control -or $FixedMenu) {
        . "$PSScriptRoot/probe-location.ps1"
        $null=Resolve-VCTASProbe (Join-Path $PSScriptRoot 'build') 'tas-jp-probe.dll'
    }
    if ($FixedMenu) {
        $controller = & (Join-Path $PSScriptRoot 'probe-jp.ps1') -Mode fresh -Background `
            -GameDirectory $gameRoot -RunDirectory $runDirectory -Trace $driveTrace -FixedMenu -WaitForWindow
        $watch = [Diagnostics.Stopwatch]::StartNew()
        do {
            $waiting = (Get-Content -LiteralPath $controller.ControlLog -TotalCount 1) -like 'Fixed menu waiting*'
            if ($waiting -or !(Get-Process -Id $controller.ControllerId -ErrorAction SilentlyContinue)) { break }
            Start-Sleep -Milliseconds 20
        } while ($watch.Elapsed.TotalSeconds -lt 5)
        if (!$waiting) {
            $reason = Get-Content -LiteralPath $controller.ControlErrorLog -TotalCount 1
            throw "The controller did not preload the fixed-menu test. $reason Logs are in $runDirectory"
        }
    }
    # Windows can consume the launcher's compatibility flag when PowerShell starts.
    # Apply it at the provider boundary and leave the calling shell unchanged.
    $previousLayers = $env:__COMPAT_LAYER
    try {
        if ($previousLayers -notmatch '\b(?:HIGHDPIAWARE|DPIUNAWARE)\b') {
            $env:__COMPAT_LAYER = "$previousLayers HIGHDPIAWARE".Trim()
        }
        $launcher = Start-Process -FilePath (Join-Path $runDirectory $launcherName) `
            -WorkingDirectory $runDirectory -ArgumentList ('"{0}"' -f $game) -WindowStyle Hidden -PassThru
    } finally {
        $env:__COMPAT_LAYER = $previousLayers
    }
    $launcherId = $launcher.Id
    if ($Control) {
        $providerLog = Join-Path $runDirectory 'savestate.log'
        $mode = if ($FreshTest) { 'fresh' } else { 'control' }
        $readyMessage = if ($FreshTest) { 'Fresh test ready*' } else { 'Control attached*' }
        $watch = [Diagnostics.Stopwatch]::StartNew()
        if (!$controller) {
            do {
                $runningGame = @(Get-Process -Name 'gta-vc' -ErrorAction SilentlyContinue |
                    Where-Object { $_.Path -eq $game -and $_.MainWindowHandle -ne 0 })
                if ($runningGame.Count -eq 1 -and (Test-Path -LiteralPath $providerLog -PathType Leaf)) {
                    $options = @{}
                    if ($driveTrace) { $options.Trace = $driveTrace }
                    $controller = & (Join-Path $PSScriptRoot 'probe-jp.ps1') -Mode $mode -Background `
                        -GameDirectory $gameRoot -RunDirectory $runDirectory -CheckpointRng:$CheckpointRng @options
                    break
                }
                Start-Sleep -Milliseconds 250
            } while ($watch.Elapsed.TotalSeconds -lt 30)
        }
        if (!$controller) {
            Write-Warning 'The game window or savestate log was unavailable. The controller did not start.'
        } else {
            $watch.Restart()
            $readyTimeout = if ($FixedMenu -and $experimentalPatches -and
                (!$hasSpeedrunSilentPatch -or !$gameFiles.Contains('ddraw.dll'))) {
                95 # The retail splash movies precede the fixed-menu sequence.
            } elseif ($openingRetake) { 55 } elseif ($FixedMenu) { 30 } else { 4 }
            do {
                $controlReady = if ($openingRetake) {
                    Select-String -LiteralPath $controller.ControlLog -Pattern '^Control attached at the frozen opening\.' -Quiet
                } else {
                    [bool](@(Get-Content -LiteralPath $controller.ControlLog -TotalCount 6) -like $readyMessage)
                }
                if ($controlReady -or !(Get-Process -Id $controller.ControllerId -ErrorAction SilentlyContinue)) { break }
                Start-Sleep -Milliseconds 100
            } while ($watch.Elapsed.TotalSeconds -lt $readyTimeout)
            if (!$controlReady) {
                $reason = Get-Content -LiteralPath $controller.ControlErrorLog -TotalCount 1
                if (!$reason) { $reason = 'The controller has not acknowledged startup.' }
                Write-Warning "$reason Logs are in $runDirectory"
            }
        }
    }
}

$result = [pscustomobject]@{
    Game = $game
    RunDirectory = $runDirectory
    Log = Join-Path $runDirectory 'savestate.log'
    LauncherId = $launcherId
    ControllerId = $controller.ControllerId
    ControlReady = $controlReady
    MissionAudioClock = $MissionAudioClock.IsPresent
    SettingsChanged = ($settingsChanged.Count -gt 0)
    PluginsChanged = ($sourcePluginDifferences.Count -gt 0)
    ControlLog = $controller.ControlLog
    ControlErrorLog = $controller.ControlErrorLog
}
if ($ResultJson) { $result | ConvertTo-Json -Compress } else { $result }
