# Vice City JP Retail TAS

**RC1 · Checkpoint loaders.** Select your original JP savestate provider in Settings. The public ZIP uses that provider with disk loads by default. The experimental virtualized loader appears only with a separately authorized, hash-checked `virtualized\savestate.dll` beside the launch script. Select Original to switch back. The modified DLL and its shutdown fix are excluded pending redistribution permission. Back up movies before switching. Keep the same plugins and fade settings. Checkpoint corruption, crashes and replay divergence remain possible. Assisted RNG corrections invalidate strict verification.

Toolchain for tool-assisted speedruns of **Grand Theft Auto: Vice City** on the
**Capcom 2004 Japanese x86 retail build** — frame control, checkpoint-based
authoring, and frame-exact verification of long runs.

**RC1.** The dedicated replay build completed the 86,355-frame NoSSU take
from frame zero in one process with logged RNG corrections. The bundled
launcher still needs a full live replay test. Native Direct3D 8 is supported,
and d3d8to9 is optional for D3D9 compatibility or OBS Game Capture testing.

[English setup and controls](SHARING.md) · [简体中文说明](README.zh-CN.md) ·
[Known issues and recovery](docs/RELEASE-KNOWN-ISSUES.md)

## Status

| Area | State |
| --- | --- |
| Frame stepping, freeze/resume, 30 fps continuous recording | Working |
| Checkpoint save/load, retakes, timeline playback | Working |
| Movie format, offline inspector/comparer, batched verification | Working |
| Savestate damage repairs (transmission, streaming, entities, model arrays, collision, path tables) | Partial coverage |
| Long-run verification | 86,355-frame take completed in the dedicated assisted replay build |
| Checkpoint cleanliness | Graphics corruption, stalls and crashes can recur after loads |
| Ped pool / ped instance state | Not covered |
| HUD message state (e.g. mission banner) | Cosmetic, not part of the gameplay digest |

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
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 -vcvars_ver=14.44
build.cmd
```

The build produces `tas-probe.exe`, `tas-jp-probe.dll`, `tas-launcher.exe`,
`tas-inspect.exe`, `tas-compare.exe` and `tas-extract-trace.exe` under `build`,
then runs `tas-test.exe` (fixture replays; the reported mismatch at frame 437 is the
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
tas/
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
- Keep the game window focused: focus loss has been observed to crash inside the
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
