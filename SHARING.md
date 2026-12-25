# Vice City TAS for Japanese PC retail

**Checkpoint loaders.** Select your original JP savestate provider in Settings. The public ZIP uses that provider with disk loads by default. The experimental virtualized loader appears only with a separately authorized, hash-checked `virtualized\savestate.dll` beside the launch script. Select Original to switch back. The modified DLL and its shutdown fix are excluded pending redistribution permission. Back up movies before switching. Keep the same plugins and fade settings. Checkpoint corruption, crashes and replay divergence remain possible. Assisted RNG corrections invalidate strict verification.

[简体中文使用说明](README.zh-CN.md)

This Windows 10/11 test build targets the 32-bit Capcom 2004 Japanese release of GTA Vice City. The launcher uses .NET Framework 4.8 and Windows PowerShell. The archive contains the TAS tools, a verified New Game timing reference, and this guide.

## Legacy timing recovery

Strict batched Replay and Retake automatically look for successful runs in the launcher recording directory and beside the source run (up to 16 recent matching control logs). Keep the original run directories with manifest.json, movie-input.vctas, control and drive logs. A matching movie SHA-256, starting snapshot, consecutive verified batches, gameplay and RNG are required. Recovery stops before the first logged correction. Older logs identify the streaming decision only. The second workload decision is learned after strict verification. Menus may have neither. No source movie or RNG is edited.

Look for Timing reference, Timing cache and Timing export in the control log. To reset learned decisions, close the game and move the matching timing-<movie SHA-256>.v2 file out of build/build. Reference logs may populate it again. Without a matching reference the first replay can still diverge. Assisted playback and the separate traffic search controller do not use this cache.

## Install and launch

1. Use your own matching Japanese installation. **d3d8to9 is optional.** Native Direct3D 8 works with the tested JP setup. Try [d3d8to9](https://github.com/crosire/d3d8to9) in a separate game install if you need Direct3D 9 compatibility or want to test OBS Game Capture. For OBS with native Direct3D 8, use Window Capture. The standard setup uses [Speedrun SilentPatch Build 13 for Vice City](https://github.com/Grovespaz/SpeedrunSilentPatch/releases/tag/SSP-Build-13). See [Optional patches](OPTIONAL-PATCHES.md) if included for other tested setups. Start the game once, choose the recording's resolution, and close it before opening the TAS launcher.
2. Obtain the Vice City build of [Crab1k's savestate provider](https://github.com/Crab1k/gta_savestates) from the author. Its folder needs `GTAVC-Savestates.exe`, `savestate.dll`, and `savestate.ini`. Use the default F5, F6, F7, and F9 bindings. The provider's source documentation describes its `GTAVC-Savestates.zip` packaging workflow if you already have authorized source access.
3. Extract the whole TAS archive into a writable local folder. Keep the scripts next to `build`, and leave `tas-launcher.exe.config` beside `tas-launcher.exe`. If Windows marks a trusted copy of the ZIP as downloaded and blocks its scripts, use the ZIP's **Properties → Unblock** before extracting it. Your Windows PowerShell script policy still applies.
4. Open `build\tas-launcher.exe`. Click **Setup…** (**设置…**), select the JP game folder and the savestate provider folder, and click **Save setup**. Choose **Auto (Windows)**, **English**, or **简体中文** under **Language**. The launcher reopens when the display language changes. New TAS windows and the input inspector use that language. Keep the game focused during startup and playback.

New runs go into the `build` folder beside `tas-launcher.exe` (package path `build\build\jp-…`). Place complete exported recording folders there and click **Refresh**. Earlier exports beside the executable are also listed. Playback-only copies named `movie-input.vctas` are excluded.

The tested JP `gta-vc.exe` SHA-256 is `D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8`. The provider fingerprints for this test build are below. Use these exact files to reproduce recordings from the same setup.

| Provider file | SHA-256 |
| --- | --- |
| `GTAVC-Savestates.exe` | `4D9FC44AF857E34D1659C25C23A9DD564AE8A725F820CE8116640A64BDAE6806` |
| `savestate.dll` | `99B6C0EDD7F50B5D03C86C359A0884D24362E8854D6219F0492A934F8CB3E8E3` |

## RC3 · Editing and replay

- **Name checkpoints.** Freeze, select an existing checkpoint on the timeline and click **Name / Rename**. Enter saves and Esc cancels. Export the take to keep the names. In the launcher, paste a run folder or its parent, select the take, then choose a checkpoint by frame and name. **Replay** needs a saved snapshot for a direct jump. In **Retake from frame**, the checkpoint sets the target frame. A marker alone may require replaying from an earlier snapshot. Keep the entire run folder, including the names, checkpoint indexes and snapshots.
- **Mouse.** Press **End** with the game focused. When unlocked, the pointer is visible inside the window and desktop movement no longer turns the camera. Lock again to aim. Recorded mouse deltas still play normally.
- **Traffic.** Enable **Traffic and RNG monitor** to see loaded models, possible PCJ draws and actual insertions. Road View can show PCJ distances. A model draw may fail placement. See [Traffic notes](TRAFFIC.md). **Find vehicle** requires two separately authorized experimental loaders, absent from the public ZIP. The local experiment tries 25–2,000 input variations with up to four camera gestures and checks candidates from frame zero. It never forces a spawn.
- **Road View.** Tommy’s teal skeleton now draws over vehicles, even with other pedestrians hidden. Keep the game focused during recording.

### Retake with different controls

1. Start with an exported JP take. For **Replay** or **Verify in background**, select **Recorded actions (bindings only)** if your controls differ. Keep resolution, sensitivity and other settings unchanged. The check compares all bytes after the binding table, so even unrelated saved preferences can block it.
2. For **Retake from frame**, enable **Use my bindings at retake**. Freeze with Insert in gameplay. If waiting for a restore, use F8 then F9. Wait for the target before entering new inputs. Checkpoint loading restores the author’s controls. RC3 reapplies the local controls at takeover and after subsequent restores while editing. The input panel still shows the original keys for recorded frames.
3. Export and verify the new take from frame zero. A local mixed-binding test replayed 1,073 frames with zero differences. Long runs, custom plugins, menus and raw-key shortcuts still need testing. **Allow changed game settings** is broader and does not itself switch bindings.

New recordings made with supported JP v3 settings include `binding-profile.json`. Keep it beside the movie. For an older export, the author can run `.\export-binding-profile.ps1 -RunFolder "D:\Runs\MyTake" -SettingsFile "D:\Backup\gta_vc.set"` from the package root. The file must match the original movie configuration. Only hashes and layout information are exported. If the original settings are unavailable, the bindings-only check cannot validate a different setup.

## RC3 · Replay with original fades

1. Add the exported run folder and select the take. Choose **Verify in background** first, then set **Frame** to the last frame. Changing modes resets the target to 300 or less.
2. Clear **See through fades** for the original overlay. For a movie recorded with the preview, RC3 keeps the extra rendering and isolated draw RNG while displaying the retail fade. Keep the run manifest and fade marker files with the movie. A legacy export missing both may replay differently. Turning the preview on for a movie recorded without it can still change results.
3. Keep **Use recording RNG recovery** off for strict checks. For assisted playback, enable it and keep the matching recovery profile beside the movie. Check the control log for RECOVERY lines and the final frame count.
4. Use windowed mode. Launch and keep focus until the launcher says you can switch apps. Keep the recording resolution. Background verification starts from the initial snapshot and skips later checkpoints.

The prior Fade Lab build completed 86,355 frames with original fades, d3d8to9, expanded address space and the experimental loader. All 25 RNG corrections matched the native D3D8 baseline. That was assisted playback. The public RC3 package uses your original provider and needs independent full-run verification.

**RC3 attachment hotfix.** Windows can accept a previously used probe path while rejecting new paths with error 126. Before opening the game, RC3 checks registration in a temporary helper. It tries a stable copy under %LOCALAPPDATA%\VCTAS\JP, the extracted DLL, then a remembered compatible location. If all fail, save work and sign out of Windows before retrying. A restart of the launcher alone may not free the Windows session resources. No game or provider files are replaced. Keep a working installation until you have verified your movie.

If savestate.dll differs, select a trusted provider folder matching the movie in Settings. Never run a DLL supplied in an untrusted recording.

### Optional expanded address space

**Expanded address space (LAA)** is off by default. It is available only for background verification of original JP movies on 64-bit Windows. It gives the 32-bit game more address space. Allocation failures and checkpoint damage remain possible.

- Keep the regular game folder in Settings. In a separate folder, copy the game contents **except gta-vc.exe**. From PowerShell in the package root, substitute your own folders and run the following command.

~~~powershell
.\prepare-laa.ps1 -SourceFolder "D:\VC-JP" -CopyFolder "D:\VC-JP-LAA"
~~~

- The helper verifies both images, changes only the LAA flag and refuses to overwrite an existing executable. Keep this copy local. The launcher checks its exact fingerprint.
- Enable LAA and select the prepared folder when prompted. **Use d3d8to9 (OBS)** is optional. Check it only for a copy with the wrapper installed. It allows different plugins and user settings. Right-click LAA to change the saved folder for the current graphics mode. Native and wrapper folders are remembered separately. To revert, clear LAA.

## Aim Lab and Road View

### GPU and interior views

Road View uses its own Direct3D 11 device independently of the game's D3D8 or D3D9 setting. The footer shows D3D11 or CPU. On failure it falls back to software and writes Renderer.log. Create an empty software.flag next to RoadView.exe before starting to force software rendering. Remove it to retry the GPU.

Tommy appears as a teal skeleton on foot and inside vehicles when bone data is valid, otherwise as a simple marker. P toggles other pedestrians. The area number selects local collision geometry automatically. The mansion, North Point Mall and Malibu Club were checked on JP snapshots. Use Tab for overhead view if a wall blocks the camera. Geometry is approximate and transitions can briefly show the exterior.

**One-frame aim assist (JP only).** Use a windowed game. Freeze during manual recording or after a retake has finished seeking. Let the on-foot mouse camera settle. For first-person weapons, enter aim view and finish zooming first.


**Setup → Hotkeys** lets you double-click an action and press a new combination. Save keys and relaunch the game. The instructions below use defaults. Bindings live in tas-keys.txt beside the launcher. The provider owns F5, F6, F7 and F9. Keys and modifiers may still trigger gameplay actions.

**RC3.2 helicopter tracking.** For helicopter model 217, the tool can reconstruct head positions from passenger position and orientation after observing a suitable seated pose. Pink ~ and EST indicate estimates. For long shots, zoom to 15° and wait for a cyan or gold marker before scouting. Missing initial poses, animation changes and seeks can interrupt tracking. Markers do not test whether a bullet can pass through an obstacle. Firing stays manual.

**Optional diagnostics.** Create an empty aim-debug.txt beside tas-launcher.exe before launching. Showing markers writes passenger-heads.csv in the run folder. Queuing an observed shot starts sniper-shots.csv. Step individually with the overlay open to sample each frame. Remove the flag after testing as logs can grow quickly.

**Auto Scout (numpad 0).** Freeze in a retake with a steady sniper scope. Select with numpad / and *, enable Num Lock, keep holding only the scope button, then tap numpad 0. Keep focus while the tool saves to a free slot, observes up to 32 unrecorded frames and rolls back. At AIM QUEUED, tap Page Down to aim, then hold fire and step once. The scratch save stays on disk. If rollback fails, restore a known good checkpoint before recording. A change in target motion can still cause a miss.

**Experimental sniper scout.** Use a separate retake and save a fresh checkpoint in an unused slot with the scope settled. Select the head with numpad / and *, then press numpad minus. Tap Page Down one frame at a time without firing until Head sampled. Restore that checkpoint without hiding the overlay or changing targets. At Observed head ready, press numpad +, step once, then hold fire and step once more. Minus clears the sample. Scout steps are ordinary recorded inputs replaced when you branch. Changes to animation, target motion or RNG can spoil the estimate.

1. Press numpad **/** to show head markers and **\*** to cycle candidates.
2. Press numpad **+** once to queue the displayed mouse movement. Keep the same camera mode and press **Page Down** once. Hiding the overlay cancels the queue.
3. Check the result and fire manually on a later frame. The movie stores the mouse movement. Playback does not search for the target again.

Supports normal on-foot mouse aiming (4), sniper (7), rocket launcher (8) and first-person rifle (34). The marker shows the current head. Sniper mode 7 estimates flight in simulation updates from the last time step. Queue the aim, advance once, then fire on the very next step. Other modes use one update of relative movement without projectile travel. Riders use vehicle velocity. Animation, turns, delayed fire, time-scale changes and camera collisions can invalidate the estimate. Recheck before firing. Unknown sensitivity patches, stale head poses, motion and integer rounding can spoil the result. Each axis is limited to ±1,024 per step. Recalculate after a partial turn. A marker does not guarantee a clear shot.

**Road View.** Enable **Show Road View** in the launcher before starting the game. The launcher remembers the choice and supplies your game folder. The separate window follows the player facing forward even while you look back. Focus it to use **Tab** for overhead/chase, **wheel** for distance, **P** for pedestrians and **T** for always on top. Arrange it before recording, then return focus to the game.

The viewer reads memory and draws an approximation from local collision geometry. Teal marks the player, orange marks traffic and pink shows skeletons. Yellow indicates possible collector riders. Walls may be cut away. Interiors, water and moving objects can be incomplete. Unspawned traffic is invisible. The tick counter can differ from the movie frame.

## Game window

In **Setup**, use **Game window** to choose **Automatic**, **Show title bar**, or **Borderless**. Enable **Set starting position (px)** and enter the X and Y of the window's top-left corner. Coordinates use desktop pixels, with `0, 0` at the top left of the primary display. A display to the left or above can have negative coordinates. The settings apply the next time you launch the game.

Window placement keeps the selected game resolution. If the saved point is outside the connected displays, the game keeps its default position. Moving the game between recordings does not require **Allow changed game settings**.

With the savestate provider's windowed mode, a window that is too tall for the desktop stays borderless at its current resolution.

Press **End** while Vice City is focused to lock or release the mouse during play, recording, or frame stepping. This overrides the automatic confinement settings until the next launch. Switching focus temporarily releases the cursor. **Lock mouse during frame stepping** sets the default for frozen play.

## Record, retake, and review

1. Click **New recording**. Enter gameplay and press **Insert** to freeze. **NoSSU opening** starts a New Game and freezes at the first playable input automatically.
2. In the timeline, click **Record from here** to save the start and record at 30 FPS. For frame-by-frame work, click **Set start** and use **Page Down**. **Home** starts or stops continuous recording.
3. Stop recording, select the frame you want to redo, and click **Add checkpoint**. The timeline goes to that frame and saves a retry marker. Click **Record from here** to start the retake. The first changed input creates an Alternate with the original opening and the new section.
4. Stop recording, choose **Original** or **Alternate**, and select a checkpoint or frame. Click **Play from here** to review at 30 FPS through the end of that take. Select **Start** for the whole take. **Stop review** or **Home** freezes playback.
5. Click **Export take** to finish the session and save the selected take. **Refresh** in the launcher lists it. **F10** still exports both takes when an Alternate exists.

The timeline uses the savestate provider's default keys and chooses cache slots automatically. Keep the game focused while using the timeline. Each take keeps one checkpoint per frame and saves its snapshot as soon as you add it. Use **Previous** and **Next** to browse checkpoints. When reopening with **Retake from frame**, enter a frame and press **Insert** in gameplay. If a saved snapshot exists, the tool loads the nearest one at or before the requested frame and plays only the remaining input. You can also click **Seek** on the timeline afterward. Older takes with frame markers alone still use the normal replay path. Each stored snapshot uses roughly as much disk space as a standalone savestate.

For playback, select a take, choose **Replay**, and click **Launch recording**. Once in gameplay, press **Insert**, then **F8 → F9** in slot 1. **Retake from frame** uses the same load keys and freezes at the chosen verified frame. Match the source game's resolution and settings. **Last run folder** opens the controller and provider logs if something fails. The two TAS windows require room outside the game window.

If the game closes during authoring, the controller attempts to export the completed movie frames and checkpoint index to **Last run folder**. Refresh the launcher to find the recovered take. This requires a matching starting checkpoint and a controller that is still running when the game closes.

During recording, **F1** plays or exits the game's recent replay, **F2** saves a clip, and **F3** opens a saved clip. To use one of these keys while frozen, hold it and tap **Page Down**. All in-game replay updates count toward the TAS movie. Save checkpoint snapshots before or after the replay.

The controls window and timeline show elapsed movie time in **MM:SS** at 30 FPS. Frame 12,000 reads **06:40**. The separate **Gameplay monitor** updates while playing, recording at 30 FPS, or stepping. It shows vehicle and player movement, weapons, pickup checks, cutscene cues, the JP phone cooldown, both dialogue slots, the on-mission flag, kept cars and active mission scripts. If desktop space is tight, the monitor uses the upper-right corner of the game window. **Ctrl+F10** hides or shows the TAS windows.

The phone countdown estimates when the cooldown clears. The script still checks whether a call can ring. Keep timed dialogue enabled for new inputs to time all JP scripted dialogue and phone calls in simulation frames. The tool pauses active mission voice and cutscene soundtrack streams during a TAS freeze. Dialogue counts marked with `~` estimate the remaining time from the live audio position. To correct short lines in an existing movie, retake from before the affected dialogue loads. The first changed finish reply starts an Alternate even with the same controller input.

## PowerShell launch error

If Windows PowerShell blocks `launch-jp.ps1` with `UnauthorizedAccess` and mentions `about_Execution_Policies`, check the source of the download. For a trusted copy, right-click the original ZIP, select **Properties → Unblock → Apply**, and extract it again to a fresh local folder. Windows can carry the download mark over to the scripts when it extracts them.

If there is no **Unblock** option or the script is still blocked, open **Windows PowerShell** and run `Get-ExecutionPolicy -List`. On a personal PC where both `MachinePolicy` and `UserPolicy` are `Undefined`, a user who chooses to allow local scripts can set `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned` and retry with the unblocked archive. For a managed PC, consult the administrator. A policy that requires signed scripts also applies to this launcher.

## Send a recording separately

When you choose to share a recording and its snapshot, make a folder with `movie.vctas` or `branch.vctas`, `manifest.json`, `movie-configuration.json`, `checkpoint.v1`, and `savestates\slot01.sast`. Keep original filenames. Include `retail-clips` if the run folder contains it. Include the matching `.vctas.checkpoints.v1` file to share timeline markers and the matching `.vctas.snapshots.v1` file plus the `checkpoint-snapshots` folder to share the saved snapshots. The matching `.name.txt` and `.notes.txt` files are optional. Recipients can add the folder with **Add run folder**. They need matching game and provider files and the same video and user settings for strict verification.

The tools archive contains the launcher and its `.config`, the x86 probe/controller, the movie inspector and comparator, and the PowerShell scripts they use. Recipients supply the game and savestate provider separately. Strict movie verification checks the installed patch files and their hashes.

## Replay problems and AI troubleshooting

Read [Known issues and recovery](docs/RELEASE-KNOWN-ISSUES.md) before troubleshooting a mismatch or savestate failure. [The bilingual AI prompt](docs/AI-TROUBLESHOOTING.md) describes the framework and which logs to collect. Open it, fill in the placeholders, and paste it into an assistant with the relevant logs and release version. When sharing an assisted take, include the matching .recovery.tsv if present. The finished NoSSU recording is distributed separately.

## Replay timing

Select Replay or frame-zero verification and enable **Show panels during replay**. The frame panel compares ideal movie time (frame count divided by 30) with elapsed real time. The clock starts when the controller releases playback after the initial load. It includes stalls and batch transitions. Positive drift means the replay took longer. A repeated frame-zero replay resets the clock. The controller logs REPLAY_TIME at batch completion. These measurements exclude OBS startup and do not detect dropped capture frames when the game itself stays on time.
