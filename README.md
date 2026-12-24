# Road View · Standalone Windows viewer for Vice City · RC3
[简体中文](README.zh-CN.md)

Road View follows Tommy or his vehicle in a separate window. Look behind you
in the game and the viewer still faces forward. During a fixed-camera scene,
it follows the player's current position, even if the game later moves him.

## QUICK START
1. Extract the entire ZIP to a writable folder. If building from source, run build.cmd in a Visual Studio x86 Native Tools prompt with C++20 and the Windows SDK, then copy GameFolder.example.txt to GameFolder.txt. Supply your own game files. No TAS or savestate provider is required.
2. Open GameFolder.txt in Notepad. Replace the example with the full path to
   the folder containing gta-vc.exe, data and models. Use one line, no quotes
   and no executable filename. Save the file. Example
   D:\Games\GTA Vice City
3. Double-click RoadView.exe. Alternatively, drag the game FOLDER onto
   RoadView.exe to override GameFolder.txt for this session. Try this method
   if the folder name contains Chinese or other non-ASCII characters.
4. Start the game normally and enter gameplay. Starting the game first is
   also fine. Run only one copy of gta-vc.exe. The viewer detects JP 2004
   and INTL 1.0 automatically. Other releases are unsupported.

### GPU and interior views

Road View uses its own Direct3D 11 device independently of the game's D3D8 or D3D9 setting. The footer shows D3D11 or CPU. On failure it falls back to software and writes Renderer.log. Create an empty software.flag next to RoadView.exe before starting to force software rendering. Remove it to retry the GPU.

Tommy appears as a teal skeleton on foot and inside vehicles when bone data is valid, otherwise as a simple marker. P toggles other pedestrians. The area number selects local collision geometry automatically. The mansion, North Point Mall and Malibu Club were checked on JP snapshots. Use Tab for overhead view if a wall blocks the camera. Geometry is approximate and transitions can briefly show the exterior.

## CONTROLS
Click the viewer before using these controls. Return focus to Vice City to
play. The viewer keeps updating in the background. Switching windows may
pause the game, so arrange the viewer before a run.

- **Tab** — Switch between forward chase and overhead views
- **Mouse wheel** — Adjust camera distance
- **P** — Show or hide other pedestrians and their skeletons
- **T** — Toggle always on top

Use a second monitor or run the game in windowed mode. Drag the title bar
to move the viewer and the edges to resize it. Close normally to save the
window position, size, camera, distance, pedestrian display and pin setting.

## READING THE VIEW
- **Teal** — Tommy or his vehicle
- **White arrow** — Facing direction
- **Blue line** — Distance at current velocity over 0.25 seconds, ignoring turns
- **Orange** — Other vehicles
- **Pink** — Pedestrian skeletons. Muted marks indicate approximate positions.
- **Yellow** — Possible Cap the Collector riders
- **tick** — Game counter, not a TAS movie frame number

Road View reads game memory without changing it. The map uses local collision
geometry. Nearby walls may be cut away, and markers can show through walls.
They do not indicate a clear shot. Interiors, water, movable objects and
vehicle shapes can be incomplete. Unspawned traffic cannot be shown. The
viewer may miss ticks or briefly show an old pose during loading.

## TROUBLESHOOTING
- **Waiting for gta-vc.exe** — Check the executable name and version. Run both
                          programs as the same Windows user and privilege level.
- **Waiting for player** — Enter gameplay or wait for loading to finish.
- **Map error or wrong map** — Check GameFolder.txt and restart the viewer. Use
                          the matching game's original data and models folders,
                          including gta3.img and gta3.dir.
- **Window off screen** — Close the viewer and rename RoadView.settings.
                          The next launch uses defaults.
- **Diagnostics** — RoadView.log is beside the executable.

Optional offline preview for JP v5 snapshots only, from Command Prompt
RoadView.exe "D:\Games\GTA Vice City" "D:\Snapshots\slot01.sast"
