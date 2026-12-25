$ErrorActionPreference = 'Stop'
$settingsRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'GTA Vice City User Files'
$gameSettingsRoot = $settingsRoot
$activeGameRoot = if ($gameRoot) {
    $gameRoot
} elseif ($folder -and (Test-Path -LiteralPath (Join-Path $folder 'manifest.json') -PathType Leaf)) {
    Split-Path -Parent (Get-Content -Raw -LiteralPath (Join-Path $folder 'manifest.json') | ConvertFrom-Json).Game
}
if ($activeGameRoot -and
    (Test-Path -LiteralPath (Join-Path $activeGameRoot 'dinput8.dll') -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $activeGameRoot 'zz_VC-LocalUserFiles.asi') -PathType Leaf)) {
    $gameSettingsRoot = Join-Path $activeGameRoot 'userfiles'
}
$settings = @{}
foreach ($name in 'gta_vc.set','SpeedrunSilentPatchVC.WindowedMode.ini') {
    $path = Join-Path ($(if ($name -eq 'gta_vc.set') { $gameSettingsRoot } else { $settingsRoot })) $name
    if ([IO.File]::Exists($path)) { $settings[$path] = [IO.File]::ReadAllBytes($path) }
}
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class TimelineTest {
    [DllImport("user32.dll")] public static extern bool RegisterHotKey(IntPtr hwnd, int id, uint mods, uint vk);
    [DllImport("user32.dll")] public static extern bool UnregisterHotKey(IntPtr hwnd, int id);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
    [DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls, IntPtr title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint msg, IntPtr wp, IntPtr lp);
}
"@
function CheckFocus {
    [uint32] $foregroundId = 0
    $null = [TimelineTest]::GetWindowThreadProcessId([TimelineTest]::GetForegroundWindow(), [ref] $foregroundId)
    $owner = Get-Process -Id $foregroundId -ErrorAction SilentlyContinue
    if ($owner.Path -ne $gameExe) { throw "Isolated game lost focus to $($owner.Name) ($foregroundId)." }
}
function Key([byte] $code, [uint32] $flags = 0) {
    CheckFocus
    [TimelineTest]::keybd_event($code, 0, $flags, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 65
    [TimelineTest]::keybd_event($code, 0, $flags -bor 2, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 150
}
function WaitLog($path, $pattern, $seconds=8) {
    $t=[Diagnostics.Stopwatch]::StartNew()
    do {
        if (Test-Path -LiteralPath $path) {
            $line = Select-String -LiteralPath $path -Pattern $pattern | Select-Object -Last 1
            if ($line) { return $line }
        }
        Start-Sleep -Milliseconds 85
    } while ($t.Elapsed.TotalSeconds -lt $seconds)
    if (Test-Path -LiteralPath $path) { Get-Content -LiteralPath $path -Tail 16 | Out-Host }
    throw "Missing $pattern in $path"
}
