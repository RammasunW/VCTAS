# Vice City TAS · Windows v0.1.0-rc.4

Record and edit inputs against the original **Japanese Capcom 2004** and **International 1.0 (EN)** PC executables. Freeze, step, record at 30 Hz, branch from checkpoints and compare playback against the recorded input, gameplay and RNG data.

[English guide](SHARING.md) · [简体中文](README.zh-CN.md) · [Known issues](docs/RELEASE-KNOWN-ISSUES.md) · [Standalone Road View](https://github.com/RammasunW/VCTAS/tree/codex/road-view)

| Component | JP 2004 | INTL 1.0 |
|---|---|---|
| TAS launcher, recording, verification, NoSSU opening and aim assist | Yes | Yes |
| Optional 4 GB LAA background verification | Yes | Yes |
| Standalone Road View | Yes | Yes |

## RC4 · Dual JP + INTL support

- **Both versions in one launcher.** Configure separate **JP game folder**, **INTL game folder**, **JP savestate provider folder**, **INTL savestate provider folder**, and default new-recording version in **Setup**. The library shows a **Game** column (`JP 2004` / `INTL 1.0`).
- **Bidirectional `gta_vc.set` guard.** Warns and blocks launch when `gta_vc.set` does not match the executable version (reads the language byte from the end of the file to handle CRLF table-length variations).
- **Optional local `userfiles` auto-detection.** When both `dinput8.dll` and `zz_VC-LocalUserFiles.asi` sit beside `gta-vc.exe`, VCTAS validates and hashes `<game>\userfiles\gta_vc.set` instead of `Documents\GTA Vice City User Files\gta_vc.set` (keeping `SpeedrunSilentPatchVC.WindowedMode.ini` under `Documents`). Falls back seamlessly to `Documents` otherwise.
- **Cleaner naming & name prompt.** New run folders use `<jp|intl>-<yyyyMMdd-HHmmss>-<shortid>` (legacy `jp-<32hex>` folders remain supported), and **New recording** / **NoSSU opening** prompt for a recording name saved to `movie.name.txt` and `manifest.json`.
- **INTL 1.0 NoSSU opening & 4 GB LAA.** Includes a verified INTL 1.0 opening clock reference (300/300 frames, `OpeningSkipFrame=17`) alongside the JP references, and supports `INTL 1.0` LAA (`prepare-laa.ps1`, SHA-256 `80F9E0D9...`) in background Verify mode.
- **Mission marker countdown fix.** Fixed the inverted completion-flag check in `jp_mission_marker.h` (`dword(done) == 1`) affecting all 46 standard mission-start loops on both JP and INTL, and fixed an unwrapped `menuManager+0x7c` read in `InSaveMenu()`.
- **`d3d8to9` note.** Left optional and untouched (long-replay divergence has been observed; use mainly as an OBS Game Capture workaround).

## Legacy timing recovery

Strict batched Replay and Retake automatically look for successful runs in the launcher recording directory and beside the source run (up to 16 recent matching control logs). Keep the original run directories with manifest.json, movie-input.vctas, control and drive logs. A matching movie SHA-256, starting snapshot, consecutive verified batches, gameplay and RNG are required. Recovery stops before the first logged correction. Older logs identify the streaming decision only. The second workload decision is learned after strict verification. Menus may have neither. No source movie or RNG is edited.

Look for Timing reference, Timing cache and Timing export in the control log. To reset learned decisions, close the game and move the matching timing-<movie SHA-256>.v2 file out of build/build. Reference logs may populate it again. Without a matching reference the first replay can still diverge. Assisted playback and the separate traffic search controller do not use this cache.

## What to trust

Keep an untouched movie and its initial snapshot. Checkpoints speed up editing but repeated restores can stretch meshes, lose textures, stall model loading or damage collision data. The 32-bit process can exhaust address space. Restart and replay from frame zero if a restore looks suspect. Matching hashes do not check every object or rendered pixel.


Use the original JP savestate provider separately. The experimental virtualized DLL is excluded pending redistribution permission. Native Direct3D 8 works without d3d8to9. The optional wrapper can help OBS Game Capture but can change memory pressure. Keep plugins, resolution and fade options consistent between takes.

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

## Features

- **Save menu** — advance with Page Down. Hold Escape for one step to cancel,
  then release it. The movie records the menu frames. Confirming an actual save
  is untested and could overwrite a game slot on replay.
- **Verify in background** — use windowed mode and keep the game focused until
  the readiness message. The verifier starts at the initial snapshot, skips
  later checkpoints and closes the game when finished.

- **Frame-exact control** — step one frame, freeze at a verified boundary, resume
  at 30 fps; the controller only mutates state at boundaries.
- **Checkpoint-based authoring** — save a checkpoint at any verified frame, retake
  from it after an error, and keep the take continuous: the exported movie is
  `prefix + corrected branch`, so it still starts at frame 0.
- **Verification** — per-frame input, gameplay-digest and RNG comparison in
  1,000-frame batches, with the first differing frame and component reported.
- **Savestate repair layer** — the controller checks for selected damage
  caused by the provider's word-pattern graphics remap. See
  [docs/SAVESTATE-FIXES.md](docs/SAVESTATE-FIXES.md).
- **Script command monitor** — `-TraceScriptCommands` shows every script command
  executed in the last frame, making `WAIT 0` polling loops and cutscene/mission
  skip windows visible instead of a frozen instruction pointer.
- **Tooling** — movie inspector, movie comparer, control-trace extractor for
  replaying an old movie's inputs into a new take.

## Requirements

- Windows, 32-bit target.
- Grand Theft Auto: Vice City, Capcom 2004 Japanese x86 retail executable.
- [gta_savestates](https://github.com/Crab1k/gta_savestates) savestate provider
  installed separately. It is **not** bundled here and carries its own terms; this
  repository only contains code that cooperates with it.
- Visual Studio with the Desktop C++ workload (MSVC 14.51 used for RC3) and the
  Windows SDK. The launcher builds with the .NET Framework C# compiler included in
  Windows.

## Build

From an **x86 Native Tools Command Prompt**:

```cmd
build.cmd
```

The build produces `tas-probe.exe`, `tas-jp-probe.dll`, `tas-launcher.exe`,
`tas-inspect.exe`, `tas-compare.exe` and `tas-extract-trace.exe` under `build`,
plus RoadView.exe, binding-audit.exe and the optional search tools. It runs test-camera.exe, aim-test.exe and `tas-test.exe` (fixture replays; the reported mismatch at frame 437 is the
deliberate negative case).

## Quick start

1. Extract the release ZIP or build from source, then open `build\tas-launcher.exe`.
2. Point the launcher at the game folder and the provider folder; choose the run
   mode (New recording / Replay / Retake / NoSSU opening).
3. Launch. In gameplay:
   - **Insert** — freeze / resume at a boundary
   - **Page Down** — advance one frame (starts recording)
   - **Home** or **Shift+Home** — start / stop continuous 30 fps recording
   - **F4** then **F5** — save checkpoint into the selected slot
   - **F8** then **F9** — load the selected checkpoint
   - **Ctrl+Z** or **Undo** in the timeline — recover the take before the last rerecord while frozen
   - **F10** — finish and export
4. Export produces `movie.vctas` and, for retakes, `branch.vctas`.

Undo restores the previous inputs and archived checkpoint markers. After undoing,
seek to a frame or click **Play from here** to load the restored take in-game. The
controller keeps one undo per recording session.

Full key list and workflows: [docs/TAS-FRAMEWORK.md](docs/TAS-FRAMEWORK.md).

## Repository layout

```
VCTAS/
  build.cmd                 build entry point
  jp_probe.cpp/.h           injected probe DLL: hooks, capture, checkpoint state
  probe_control.cpp/.h      controller: TAS loop, HUD, timeline, verification
  probe_run.cpp             probe harness entry
  control_hud.cpp/.h        overlay windows
  jp_movie.h, replay.*      movie format and replay core
  inspect_movie.cpp         offline movie inspector
  compare.cpp               offline movie comparer
  extract_trace.cpp         movie -> control-trace TSV
  recording_launcher.cs     recording library launcher
  launch-jp.ps1             staging and launch script
  docs/                     documentation (see below)
```

## Documentation

- [Framework overview](docs/TAS-FRAMEWORK.md) — components, frame pipeline, movie
  format, checkpoint model, UI, workflows, build.
- [Savestate fixes and evidence](docs/SAVESTATE-FIXES.md) — the damage classes the
  controller repairs after every load, with measurements and known gaps.
- [Working log](docs/WORKING-LOG.md) — per-feature history and investigation notes.

## Notes

- `movieFrameLimit` is 100,000 frames (≈55:33 at 30 Hz) and applies to the absolute
  movie cursor. A 47:50 run uses ≈86,100 frames.
- With `ForceRecreate` the provider recreates graphics objects at new addresses on
  every load, so all repairs are validated structurally before writing; address-only
  restoration is unsafe and is disabled behind a marker.
- Outside background verification, keep the game window focused: focus loss has been observed to crash inside the
  audio and D3D layers.

## Credits

- **Implementation and documentation** — built in collaboration by **GPT-6.2 Sol**
  (ChatGPT, OpenAI) and a **DeepSeek V4.1 Flash coding agent**, working under
  the direction of the project owner.
- **[gta_savestates](https://github.com/Crab1k/gta_savestates)** by **Crab1k** — the
  savestate provider this toolchain integrates with. It is installed separately,
  and is **not** bundled or redistributed here. All credit for the
  savestate implementation (SSS3 v5 format, graphics-object recreation, checkpoint
  save/load) belongs to its author.
- **[plugin-sdk](https://github.com/DK22Pac/plugin-sdk)** by **DK22Pac** and
  contributors — used as the reference for Vice City game structure layouts
  (`CBaseModelInfo`, `CPedModelInfo`, `CColModel`, …).
- Grand Theft Auto: Vice City is © Rockstar Games / Take-Two Interactive. No game
  assets or binaries are distributed with this project.

## License

No license file is present yet. Third-party components (the savestate provider and
the game itself) are not distributed with this project.
