# Known issues and recovery

| Symptom | What to check and how to recover |
|---|---|
| Save/load hangs or the game exits | This is a 32-bit process. Repeated restores can leave graphics allocations alive and fragment virtual address space even when physical RAM is available. Try **Load checkpoints from disk**, export regularly, and restart when loads become unreliable. Disk loads reduce some risks but can still fail. Keep the last known good take and checkpoint. |
| Spikes on peds, stretched bridges, missing textures, pink tint, or blank menus | These appeared after restores, sometimes only on the second load, and some also reproduced with the standalone provider. A clean launch can change the symptom. Save the logs and keep the suspect snapshot for investigation. Replay from a verified earlier point, preferably frame zero, to regenerate checkpoints if necessary. A matching gameplay digest does not verify rendered pixels. |
| Mission stalls in a model-loading loop or crashes near a bridge or island | Check the mission name and script offset in Gameplay Monitor. Streaming or collision state can disagree after restore. Compare a fresh launch or earlier verified checkpoint. Leave the script and collision data intact during verification. |
| RNG or gameplay mismatch | Record the first divergent frame and whether input, RNG, and gameplay differ. Match executable, plugins, resolution, provider, and starting snapshot first. Try strict background verification from frame zero to isolate checkpoint effects. Some failures start before the visible symptom. |
| Short dialogue, skipped lines, or wrong phone timing | Enable timed dialogue for new inputs. Record from before the line or call loads when comparing timings. Compare with retail at the same frame rate. Some dialogue and focus transitions still need live testing. |
| OBS Game Capture crashes or misses windows | Native D3D8 previously crashed in OBS's graphics hook. Use Window Capture or test d3d8to9 in a separate game install with **Try with different plugins**. Capture each visible TAS panel as its own Window Capture source. Panel availability depends on the build. |
| Video runs longer than the movie frame count | Movie time is frames ÷ 30. Wall-clock capture includes slow rendering and any extra footage. The helicopter-over-water section has exhibited slow presentation while gameplay verification still passed. Frame-accurate video and synchronized audio export are pending. |

Keep a backup of the complete run folder before retaking or diagnosing. If the game hangs, preserve the logs before relaunching. If it exits during recording, check **Last run folder** for any automatic export. Automatic recovery depends on the controller surviving and having a valid starting checkpoint.

## Strict verification and assisted replay

Strict verification is the default. In **Verify in background**, enter the frame to verify through. Enter the take's full frame count to verify the whole movie. Keep the game focused until the ready message. Enable **Show panels during replay** for the frame number, input display, and gameplay monitor. **Ctrl+F10** toggles the panels. In OBS, position and resize each source independently.

**Use recording RNG recovery** opts into bounded RNG corrections against the recorded samples. New movies can carry a pre-world RNG sample. Older movies may only have end-of-frame RNG data. The legacy finished NoSSU take requires its matching recovery profile and provider. Even with recovery enabled, a gameplay mismatch stops verification. Review the correction log when presenting an assisted replay. A successful assisted replay is distinct from strict input-only verification.

Changed settings and cross-plugin playback are explicit experiments. Match settings and plugins where practical. No full portability or compatibility guarantee exists across PCs, graphics drivers, or plugin combinations.
