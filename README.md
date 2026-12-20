# Vice City TAS · Windows development preview

Record and edit inputs against the original **Japanese Capcom 2004 PC executable**. Freeze, step, record at 30 Hz, branch from checkpoints and compare playback against the recorded input, gameplay and RNG data.

[English guide](SHARING.md) · [简体中文](README.zh-CN.md) · [Known issues](docs/RELEASE-KNOWN-ISSUES.md) · [Standalone Road View](https://github.com/RammasunW/VCTAS/tree/codex/road-view)

| Component | JP 2004 | INTL 1.0 |
|---|---|---|
| TAS launcher, recording, verification and aim assist | Yes | No |
| Standalone Road View | Yes | Yes |

## What to trust

Keep an untouched movie and its initial snapshot. Checkpoints speed up editing but repeated restores can stretch meshes, lose textures, stall model loading or damage collision data. The 32-bit process can exhaust address space. Restart and replay from frame zero if a restore looks suspect. Matching hashes do not check every object or rendered pixel.

A dedicated build completed an 86,355-frame NoSSU movie with logged RNG corrections. That was assisted playback. Strict verification requires zero corrections and matching inputs, gameplay and RNG throughout. A full run with this combined launcher remains unverified.

Use the original JP savestate provider separately. The experimental virtualized DLL is excluded pending redistribution permission. Native Direct3D 8 works without d3d8to9. The optional wrapper can help OBS Game Capture but can change memory pressure. Keep plugins, resolution and fade options consistent between takes.

## Aim Lab and Road View

These experimental tools are in the development source. The v0.1.0-rc.1 download predates them.

**One-frame aim assist (JP only).** Use a windowed game. Freeze during manual recording or after a retake has finished seeking. Hold the sniper scope or first-person rifle view and let the camera settle. Zoom before aiming.

1. Press numpad **/** to show head markers and **\*** to cycle candidates.
2. Press numpad **+** once to queue the displayed mouse movement. Keep the scope held and press **Page Down** once. Hiding the overlay cancels the queue.
3. Check the result and fire manually on a later frame. The movie stores the mouse movement. Playback does not search for the target again.

Use stationary targets. Only camera modes 7 and 34 are supported. Unknown sensitivity patches, stale head poses, motion and integer rounding can spoil the result. Each axis is limited to ±1,024 per step. Recalculate after a partial turn. A marker does not guarantee a clear shot.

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
- Visual Studio with the Desktop C++ workload (MSVC 14.44 used here) and the
  Windows SDK. The launcher builds with the .NET Framework C# compiler included in
  Windows.

## Build

From an **x86 Native Tools Command Prompt**:

```cmd
build.cmd
```

The build produces `tas-probe.exe`, `tas-jp-probe.dll`, `tas-launcher.exe`,
`tas-inspect.exe`, `tas-compare.exe` and `tas-extract-trace.exe` under `build`,
plus RoadView.exe. It runs aim-test.exe and `tas-test.exe` (fixture replays; the reported mismatch at frame 437 is the
deliberate negative case).

## Quick start

1. Build, then open `build\tas-launcher.exe`.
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
