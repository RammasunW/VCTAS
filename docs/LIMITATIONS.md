# Replay and checkpoint limitations

The strict replay results below refer to the original 86,326-frame take. The later 86,355-frame take completed a frame-zero replay in one process using the dedicated RNG-assisted build. See [current known issues](RELEASE-KNOWN-ISSUES.md) for release guidance.

Status on 13 December 2026 · Japanese Capcom 2004 retail executable · 30 Hz

## What the long run established

A NoSSU take reached 86,326 movie frames (47:57.533 at 30 Hz). This is movie
duration, not a certified speedrun time. The run used an experimental external
savestate build. Its binaries, private recordings and diagnostic controller
are excluded from this repository. Results may differ with the stock provider.

| Test | Result |
| --- | --- |
| Initial snapshot through 70,115 | All strict comparisons passed |
| Frame 70,116 | Input and gameplay digest matched. Expected RNG 0x4B67DE8F, observed 0xDD16B9EE, one draw behind |
| 70,116 through 71,000 | All 885 gameplay digests matched. RNG differed throughout. Strict verification failed |
| 71,001 through 86,326 | Unverified from frame zero |
| Restore 70,062 and play through 70,125 | All 63 frames matched, including RNG |

Frame zero means restoring the starting snapshot in a new game process. It
does not reproduce everything before that snapshot. An intermediate restore
can bring back history missing from a continuous replay. Neither the first
divergent RNG caller nor a connection to graphics corruption is established.
The first run logged seeds but lacked a per-call trace at the mismatch.

## How to check a take

1. Preserve the whole run folder, including the chosen movie or branch,
   starting snapshot, checkpoint index, snapshot files and configuration.
   Match the executable, patches, provider, resolution and settings.
2. Select **Verify in background** in windowed mode. Keep focus until the
   readiness message. The helper sends Insert, F8 and F9 during setup.
   It closes the test process on completion or failure.
3. Inspect the new run's control log for the first difference and final
   result. A batch ending at 71,000 can fail at 70,116. A zero engine error
   code alone does not mean verification passed. Compare drive and gameplay
   logs and retain savestate.log. Report the first frame, take, restore origin,
   settings and whether the issue reproduces after restarting.
4. For diagnosis, use a retake with -TraceRngFrame and the same target on
   both paths. Add -FromFrameZero to skip intermediate snapshots. Compare
   the RNG callers before changing inputs. Never force a seed to obtain a pass.

## What can still go wrong

- **Graphics and streaming.** Repeated restores can produce stretched pedestrians,
  broken bridges, missing textures or invisible menu text. Missing models can
  also leave a mission waiting indefinitely. The digest covers selected game
  fields, not every entity, graphics buffer, streaming request or collision
  structure. A match or a clean repair report cannot certify a snapshot.
- **Memory and stability.** The 32-bit process can run short of contiguous
  address space during saves and restores. Disk loads can help but have also
  shown corruption. Export before long checkpoint sessions. If symptoms
  appear, preserve the old take, restart and replay from an earlier clean
  point. Create replacement checkpoints separately and test a fresh restore.
- **Capture and timing.** OBS Game Capture crashed in graphics-hook32.dll
  after one Direct3D 8 restore. Try Window Capture. Audio timing, focus and
  asynchronous loading can differ between sessions. A passing digest does
  not establish real-time dialogue timing or identical rendered frames.
- **Save menu.** Opening, waiting and cancelling replayed in short tests.
  Menu-only ticks consume movie frames even when world simulation is paused.
  Avoid confirming slot writes in a verification movie. Back up real saves.

See [repair notes](SAVESTATE-FIXES.md) for the individual checks.
