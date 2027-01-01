# Architecture

The ROM and reviewed cfg feed snesrecomp's analyser, which emits C for proven
`(pc24, M, X)` execution variants. Unresolved execution uses the shared 65816
interpreter. The F-Zero host schedules execution and presents the shared SNES
hardware output through SDL3.

## Ownership

| Component | Responsibility |
| --- | --- |
| `src/main.c`, `src/config.c`, `src/save_location.c` | ROM verification, paths, audio, input, settings, and the desktop loop |
| `src/fzero_rtl.c`, `src/fzero_spc_player.c` | Game scheduling and audio integration |
| `src/fzero_records*`, `src/fzero_save.*` | Per-car records, compatible SRAM extension, Records presentation, and safe save replacement |
| `src/launcher_settings.*`, `src/launcher_controls.inc` | Launcher settings transfer and F-Zero menu controls |
| `src/runtime_ui*` | Settings adapter, paused menu, and FPS overlay |
| `src/presentation.c` | Scene/HUD composition, shaders, and scaling |
| `src/fzero_layers.c`, `src/fzero_scene.h` | Display-state eligibility, panorama extension, HUD capture and placement |
| `src/fzero_ground.c`, `src/fzero_vehicles.c` | Course sampling and vehicle reconstruction for the wider view |
| `snesrecomp/` | Analysis, C emission, interpreter, and SNES devices |
| `recomp-ui/` | Launcher and runtime UI, pinned at `773155ae7d3be80a21d40851b58f99c79e003de1` |

Generic dependency changes belong in snesrecomp. The reviewed integration and
recovery process are in [SNESRECOMP_PATCHES.md](SNESRECOMP_PATCHES.md).

## Frame scheduling

Reset/mainline execution uses the cooperative interpreter bridge. The host
calls the configured NMI and IRQ entries and preserves their hardware stack
model. Each scanline is drawn and captured before the next HDMA/IRQ update;
a handler's register changes affect the following row.

During CPU execution (reset, NMI and mainline) and the scanline walk, the host calls
`snes_set_hdma_beam_enabled(g_snes, false)` so the dependency's beam simulator
does not run a second HDMA engine. It saves the prior per-instance setting and
restores it after each operation, including when beam HDMA was already disabled.
Suppressing beam HDMA only during drawing is insufficient: CPU execution can
otherwise replay an old racing table over a menu's closed colour window,
leaving coloured bands on the Give Up page. The explicit scanline walk still
performs all authentic HDMA work. Preserve this ownership when changing the scheduler.

Course, vehicle, and scene-policy snapshots are taken before NMI with the
matching display upload. Reading them after the next guest update can combine
new positions or menu state with an older frame.

### Desktop pacing

The desktop host uses a monotonic game clock at approximately 60.098812 Hz,
matching the NTSC frame rate. This replaces the 60.000 Hz desktop limiter and
keeps game speed independent of display refresh. `src/game_clock.h` schedules
steps; `src/main.c` calls the runner and requests VSync for presentation.
The displayed FPS readout measures presentations, not simulation steps.

Each due step executes game logic, the records observer, and the full scanline
walk. Only the last image is uploaded when several steps are due together.
On a 60 Hz display this normally means an extra game step about every ten
seconds. Higher refresh rates can repeat an image without advancing the game.
The host sleeps only for time not already spent in game work and presentation.

Catch-up is limited to three steps. Longer stalls restart the clock without
accumulating a large backlog. Opening settings clears elapsed time and pending
input, and pauses audio. Resuming starts one immediate step. Short button
presses are retained until the next game step; additional steps in the same
host iteration use the current held controls. Changing input source or losing
focus clears retained input. The existing audio consumer adjusts its sample
rate for small differences between the game clock and the audio device.

## Display composition

The host retains Original 256x224, 16:9 398x224, and 32:9 796x224 scene/HUD
surfaces. The wider views add 71 and 270 columns per side. All three views
update each frame, so an aspect or style switch while paused needs no new
game frame. Both wider views use the same scene policy, HUD capture and
relocation, filters, transition guards, ground correction, and vehicle data.
HUD relocation captures coverage and restores the native scene once per line,
then applies that result to both wider views. Only placement depends on width.
Disposable sprite captures use the pinned PPU's OBJ sizes and wrapping Y
coordinates to skip rows with no eligible sprite. The authentic scanline walk
and its hardware work still run on every simulation step.

Side rendering operates on copied PPU state. The native centre is inserted
before HUD relocation. Live PPU state, guest memory, physics, object lifetime,
and native sprite limits are unchanged.

- **Ground:** resolve the frame's full course map instead of wrapping the
  moving VRAM cache. Check camera/raster alignment and render separate spans
  when margin samples conflict at one cache address.
- **Scenery:** unwrap recognised sky and horizon panorama strips, retaining
  each layer's scroll and repeat period. At 32:9, draw the left and right
  spans separately to prevent a 512-pixel tilemap address from representing
  two different panorama positions in one pass.
- **Vehicles:** project active cars with ROM perspective/layout data and current
  ROM/RAM graphics. Keep native pieces when available and preserve depth,
  upload timing, shadow cadence, and conservative exceptional-state guards.
  Start side reconstruction during READY as soon as the racing OAM upload
  is installed; opponents can already be outside the native horizontal view.
  During grid entry, hold reconstructed body anchors at the native lower
  limit until the slide reaches them. Entry shadows follow the animated body
  anchor with the guest's 252 cap; READY restores normal ground shadows.
  Culled cars need a reconstructed anchor because their native one is stale.
  Shadow table X words contain only nine coordinate bits. Sign-extend those
  bits before adding the signed car position, and test the full table word
  for the terminator so a tagged zero-offset piece is retained.
  Intact flashing bomb traffic uses the same side reconstruction as other
  traffic. Its bomb flag alone does not indicate an explosion. A collision
  latch or the explosion flag prevents reconstruction of an intact body;
  native explosion pieces remain under guest control.
  The short race-finish camera also retains racing vehicle reconstruction
  through deceleration, the orbit and the wait before results. Stop using
  those buffers when the standalone results upload takes ownership.
  For 32:9, retain signed positions for cars and each shadow piece. Rasterise
  OBJ in two bounded views with origins at -199 and +199, then insert their
  side priority pixels before the full-width PPU colour composition. This
  avoids nine-bit coordinate wrap while retaining PPU tile decoding, flips,
  priority, windows, brightness, and colour math. The line enhancer takes
  background priority buffers from an unmodified background pass, including
  each ground-alias pass. Skip that extra pass when no side OBJ is present.
  Hide unused full-width OAM by scanline distance, since X=-256 is visible
  at 32:9. The player's native pose buffer also uses X-high to hide unused
  pieces when switching between six- and eight-piece jump/landing poses.
  Reject those pieces before coordinate unwrapping, even when their Y and
  artwork remain populated. Opponent X-high bits retain their coordinate role. Pinned dependency sources and their ABI remain unchanged.
- **HUD:** capture final visible RGB, including brightness, windows, and colour
  math. Restore the scene beneath old instrument positions before placing the
  instruments at the wider edges. Keep messages and repair sprites centred;
  exclude slide sparks from HUD capture. Preserve opaque black power-bar fill.
  Treat sprite slots 126 and 127 as shadows in racing uploads; their counter
  role applies only to full native uploads. During the GP ending transition,
  keep the map, markers, lives and boost indicators at the wide edges. Below
  the top band, check both sprite slot and corner position because the results
  table later reuses the same slots for centred lettering. Crash animation
  retains HUD slots 0..46 and reuses slots 48 onward for explosion and smoke.
  This ownership starts at explosion counter 7, before the full native upload
  at counter 19. Keep those pieces filtered and at their live positions from
  the first explosion phase; the normal tail-counter rule does not apply.
  Intro and standalone results uploads can use slots 126..127 for lives.
  Recognise them only in the lower-right counter area: practice track selection
  reuses slots 120..127 for its map, which must remain together in that layout.
  Move recognised lives counters to the right edge and the results score in the upper-left
  BG3 band to the left edge. Keep other lettering centred, including text
  uncovered at an old counter position. These layouts have no racing power mask.
  Title and standalone results menus use X-high to hide unused sprites,
  including Records before any records exist and parked result-screen pieces.
  Respect that hide flag in copied side passes so the 32:9 margin does not
  expose hidden artwork. Available options retain their native positions in
  the centre. Racing, crash effects and the GP ending keep signed side positions.

| Layout | Wide view | Colour and HUD policy |
| --- | --- | --- |
| Racing, pause, recharge, recovery | Extended course and supported vehicles | Selected style; protected HUD; instruments at wider edges |
| Course intro and countdown | Extended course and backdrop | Selected style; lives at the wide right edge; centred intro lettering, then racing HUD |
| Crash explosion and loss animation | Extended course while its layout remains valid | Selected style through flashes and fades; protected HUD and centred message |
| Recognised finish and other loss | Wide while the racing layout remains valid | Instruments stay wide; unclassified full native effects retain Original colours |
| Race results and crashed-out page | Extended backdrop | Selected style; score and lives at wide edges; protected result lettering stays centred |
| GP ending camera | Extended backdrop and racing vehicles | Selected style; corner instruments at wider edges; protected results table stays centred |
| Title | Extended backdrop | Original colours; title text stays centred |
| Records: all 15 tracks | Tile-based header extensions; centred body | Original colours, including fades |
| Unrecognised layout or unsupported render mode | Native view | Original colours |

Object creation/removal and depth limits remain those of the game, so cars may
still appear or disappear at native simulation boundaries. Course and exceptional
animation coverage is incomplete. Widescreen adds no HD Mode 7 or interpolation.

## Records and saves

The records codec owns only the final 1,536 bytes of the 2 KB SRAM file. The
first 512 bytes retain their existing layout and remain under guest control.
Each track/car stores ten race times and five lap times using exact sorted-list
ranks. The versioned extension has its own CRC and a separate legacy-block
CRC for detecting external changes. See [RECORDS_EXTENSION.md](RECORDS_EXTENSION.md).

The desktop loop takes a records snapshot before game execution and observes
completion after it. Only a player race that finishes all five laps supplies
candidates. The host computes the fastest lap from the five cumulative times
and processes the event once. Later guest record updates also trigger saving;
they do not import laps from incomplete races during the session.

Transient highlights retain the inserted car-list positions for each track's
latest race and lap candidates. This identifies new entries even when times
tie. The mixed view maps those positions through the same stable car merge.
It replaces the guest's legacy marker sprites in the copied PPU, keeps their
palette animation, and uses separate slots from row car icons. No highlight
metadata is stored in SRAM. A retry clears that track's highlights; a new
selection, title reset, or save reload clears the session's highlights.

Records presentation uses a copied PPU below the backdrop, before scene/HUD
capture. It keeps the loaded lettering, car art, track name and map, aligns
the race column, and adds the lap column. Guest PPU state and memory are not
changed. A fifth mixed page selects the top ten race and top five lap times
across the four stored lists, preserving ties and source-car identity without
extra save data. Mixed rows use that identity for their car icon. Four car
tabs keep fixed positions with a one-pixel gap; inactive cars use greyed car
palettes only in the copied PPU. Title, map and text palettes remain intact.
Left/right is intercepted on Records pages, with one change per press.
Both menu and post-GP entry select the raced car. Page metadata remains
active through the exit fade, until the next menu loads, so the original
layout cannot appear during the transition. The guest retains track
navigation, exit and confirmation handling.
The host observes an accepted clear and clears every car on that track.

The Records headers have separate tilemaps from the racing panoramas. The
wider views cover all 15 tracks with eight shared tile arrangements, retaining
each track's resident palette. Each side uses a nine-column source recipe,
cropped to the 71-pixel margins at 16:9. At 32:9, repeat these recipes outward
with the same tile phase, using separate side passes to avoid tilemap aliasing.
Fixed column recipes continue the
low skyline, terrain and sky, preserving the central landmarks. Port Town
continues its horizontal sky edge tiles above the distant structures, so its
sloping bands do not restart in the margins. The
renderer copies the current PPU state, uses resident tile attributes and
palettes, and draws only BG1 and BG2 into a wide scratch surface. Composition
copies only the side columns into the protected colour layer. Native output
and the Records body remain unchanged. Page and resident-art guards reject
unsupported layouts and mismatched track uploads.

The host save module loads SRAM, preserves damaged input in a numbered recovery
file, and disables saving if recovery cannot be retained or the extension is
newer than this host supports. Writes stage a complete temporary file, retain
a previous valid backup, and replace the save only after closing the temporary
file successfully. Write failures leave the current save in place and disable
further attempts for that session. The launcher still imports or clears the
whole file through its existing backup path.

`save_location.c` resolves the save folder for the host and launcher. The
default remains `saves/` under the selected data root. A custom absolute folder
is recorded in local `config.ini` under `[Save]`, separate from the save itself.
All save operations stage, back up, recover, and replace within the selected
folder. A missing custom folder does not fall back to the default location.

## Shaders and UI

With SDL 3.4+, the GPU renderer runs a Metal scene shader on macOS, an
embedded DXIL scene shader on Windows, or an embedded SPIR-V scene shader
through Vulkan on Linux, then draws the protected HUD with its
original RGB. Original preserves colours; Enhanced
adds colour grading and bloom; Vivid adds saturation and contrast; Black & White
uses weighted greyscale. Other renderers use SDL composition with effects disabled.
The saved style remains available for a later supported run.

The shared Windows/Linux HLSL lives in `src/shaders/scene.hlsl`; CMake uses
DXC to compile and embed it in both the game and presentation tests. Windows
uses the SDK's DXC; Linux uses a compiler with SPIR-V support. Neither path
needs a shader compiler or loose shader files at runtime. Keep its equations
and style values aligned with the Metal source in
`src/presentation.c`. SDL's shipped DXIL vertex shader exposes colour as
`TEXCOORD0` and UV as `TEXCOORD1` (the original HLSL names are remapped by SDL's
shader build). A resource-compatible shader can still fail at pipeline creation
if these semantics do not match, so actual GPU readback is required.

For Vulkan, the texture and sampler share descriptor set 2, binding 0 as a
combined image sampler; the uniform buffer is at set 3, binding 0. Explicit
input locations keep UV at location 1 even if DXC removes the unused colour
input at location 0. The shader targets SPIR-V 1.0. Linux builds enable this
path by default and require SDL 3.4+ and DXC. `FZERO_LINUX_VULKAN=OFF` builds
the Original-colour SDL path without DXC. A runtime GPU or shader setup failure
also falls back to SDL composition and logs the reason.

GPU tests use visible windows and present after a synchronised resize before
reading the window image. SDL's GPU backbuffer adopts the swapchain dimensions
on presentation; reading new window dimensions against the old backbuffer can
fail inside the graphics driver. Scene/HUD readback uses fixed-size textures.

The runtime menu and FPS readout draw after game composition. Restore the game
viewport and logical presentation after ImGui. The local SDL3 renderer backend
is covered by [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The desktop menu scales its layout and text together each frame. The renderer
divides the smaller dimension of ImGui's `DisplaySize` by 720 and limits the
result to 1× through 3×. Layout and mouse input use the same window coordinates.
The host loads a second copy of Lato at 3× density for menu scales of 1.5×
and above. Both fonts use the same layout metrics.

The menu reserves space for Resume and status messages before it selects
the control hints. Below 360 units in height, the menu hides descriptions
and reduces the space between rows. At 1×, all seven Display settings fit
in 224 units with the bundled font. In narrow windows, Back stays above the
list. The list scrolls to show the selected row when the selection or list
size changes. The user can still scroll with the mouse wheel.

The FPS readout and notifications keep the original font. While the menu
is open in a small window, the host hides the FPS readout and shows the
screenshot result in the footer to keep the controls clear.

Opening settings pauses simulation and audio. Menu input is withheld from the
game; held navigation buttons are suppressed until released. The
runtime menu opens with Esc, F1 or the gamepad Guide button; each shortcut
also closes the menu from any section. Guide presses are edge-triggered and
its releases are consumed. Focus loss, pad disconnection and input-source
changes clear its held state along with the Select+Start chord. Xbox View
maps to SNES Select and Menu maps to SNES Start; their chord remains an
alternative menu shortcut when Guide is unavailable to SDL.
Backspace and gamepad B return from a settings page to the section list, or
resume from that list. Quit is an action directly beneath System in the
existing section list; Resume stays in the footer. There is one shared runtime
settings presentation, with its existing responsive layout. Highlighting Quit
keeps the last settings page visible and does not exit. Enter, gamepad A or a
mouse click requests normal main-loop shutdown immediately, including the
final records save. There is no confirmation. The host adapter extends section
navigation for Quit and uses the pinned model's section state. Three checked
patches add the row, automatic scaling and small window support to a copy
of the renderer in the build directory. The dependency stays unchanged.

### Startup and player data

The launcher and runtime menu share one data directory. The host selects it
before loading settings, seeding key bindings or checking for legacy saves.

1. A non-empty `RECOMPLAUNCHER_DATA` selects that absolute directory, including
   on first use and when Easy Setup is skipped.
2. Otherwise the host probes `recompdata/` beside the executable on Windows,
   Linux and source builds. In the Mac release it looks beside the app, three
   levels above SDL's `Contents/Resources/` base. The working directory does
   not affect this check. The host verifies the absolute path in `rom.cfg`
   against the USA payload SHA-256, allowing a 512-byte copier header.
   If the ROM is missing or invalid, a 2 KB `saves/save.srm` with a valid
   F-Zero legacy block or records extension also identifies the installation.
   The probe never repairs or writes a save. A folder name, generic settings
   or an unverified ROM path alone do not select shared storage.
3. Otherwise standalone builds use the executable directory or, for the
   packaged Mac app, `~/Library/Application Support/FZeroRecomp/`. Only
   standalone builds use custom save folders. Outside the Mac app the existing
   legacy save copy runs only if the destination is absent and keeps the source.

Both managed cases require a writable directory. Failure stops startup.
They share `config.ini`, `keybinds.ini`, `rom.cfg`, screenshots and the entire
`saves/save.srm`, including extended records. The host bypasses legacy copying,
the runner's executable-relative ROM cache and any custom save folder setting.
The launcher locks folder selection. No data moves between the two roots.
Assets still load from the executable or app bundle.

Storage selection does not skip the native launcher. A direct start honours
Skip Launcher only with a verified ROM. If it moved, the player can select
it again or cancel without changing records. RecompLauncher supplies its
Easy Setup selection as a positional argument and starts the game directly.
That argument takes priority and refreshes the shared cache after validation.
Changing the cache does not change the external launcher's Easy Setup input.
The packaged `recomplauncher.json` maps display and volume controls to the
same `config.ini` as F1. Only `{data}/saves/save.srm` is declared for backup
and optional cloud sync. RecompLauncher handles accounts and transfers.

### SDL and launcher lifecycle

The host owns SDL until process exit. It asks the launcher to preserve SDL
when it destroys its window and GL context, then initialises the game's
required subsystems. This avoids recreating libdecor's GTK decoration plugin
on Wayland, which warns if GTK has already been initialised. An exit handler
calls `SDL_Quit` after normal shutdown, launcher cancellation, or startup failure.

The standalone Linux package also uses executable-relative storage. Its CMake
`FZeroRuntime` install component sets the executable's runtime library path to
`$ORIGIN/lib`; source builds retain the configured SDL path. The package tool
copies SDL, named runtime assets and licence notices into a fresh directory.
It records ELF dependencies, required symbol versions and file hashes, then
checks relocation and ROM rejection before creating the archive. System
graphics drivers, glibc and desktop/audio libraries are not bundled.

The launcher's Display menu uses the same seven controls and order as the
in-game menu. `launcher_settings.c` transfers standard ABI fields and stages
Aspect Ratio, Race Filter and FPS Readout. The pinned launcher ABI has only a
boolean widescreen field; the host stages the three-way aspect choice and
uses that field for compatibility. The saved `Widescreen` key retains values
0 (Original) and 1 (16:9), and adds 2 (32:9). No existing setting is migrated.
Play accepts those staged settings; closing the launcher discards them. The
hotkey panel lists fixed Settings and Screenshot shortcuts, the Quit menu
action, and the existing FPS binding editor. The controller page offers the input sources and
keyboard bindings the host reads, with fixed gamepad mapping explained.

`cmake/fzero_launcher.cmake` applies the host adapter in `patches/recomp-ui/`
to a build-local copy of the pinned ImGui backend. The adapter selects the
host's control renderers and grows the Display card. The dependency checkout
and ABI stay unchanged. A patch mismatch stops configuration and requires
review when updating recomp-ui. See `patches/recomp-ui/README.md`.


## Diagnostics

Run with these environment variables as needed; keep captures and logs private.
Use isolated executable-relative settings and saves for comparisons.

| Variable | Purpose |
| --- | --- |
| `SNESRECOMP_VALIDATE_PRESENTATION=1` | GPU readback comparison; exits on a mismatch |
| `SNESRECOMP_HUD_DIAGNOSTIC=1` | Greyscale scene with coloured protected pixels; requires the shader path |
| `SNESRECOMP_PRESENTATION=legacy` | Compare with the older single-texture native presentation |
| `SNESRECOMP_FRAME_TIMING=1` | Log output size, display refresh, VSync, presentation and simulation rates, and average host stage times every 120 presentations |
| `SNESRECOMP_VSYNC=0` | Disable presentation VSync for diagnosis; retain the normal NTSC simulation clock and host limiter |

Readback checks all composite RGB in Original and protected HUD RGB in effect
styles. It checks composition, not whether every HUD item was correctly classified.
Use synthetic tests and interactive inspection for that distinction.

Frame timing reports host-call wall time, not GPU execution time. GPU queue
waits can appear under upload, draw, or present. The `raster` field includes
the scanline walk and scene/HUD extraction. Stage averages are milliseconds
per host presentation, including any catch-up simulation steps. Compare runs
with the menu closed and without screenshot or readback validation enabled.

For a Windows fullscreen slowdown, run from the executable's folder in
PowerShell, then compare the same attract sequence windowed and fullscreen:

```powershell
$env:SNESRECOMP_FRAME_TIMING = "1"
.\fzero_recomp.exe 2> timing-vsync.log
$env:SNESRECOMP_VSYNC = "0"
.\fzero_recomp.exe 2> timing-no-vsync.log
Remove-Item Env:SNESRECOMP_VSYNC, Env:SNESRECOMP_FRAME_TIMING
```

These overrides last only in that shell and do not change saved settings.
The no-VSync comparison can tear. It distinguishes presentation waits from
scene rendering cost without changing game speed or the selected filter.

### Linux desktop checks

CTest uses dummy video for the host UI tests. To check Vulkan on an active
Wayland desktop, run the same tests with real GPU readback in a separate
working directory:

```sh
mkdir -p build/linux-gpu-test
(cd build/linux-gpu-test && \
  SDL_VIDEODRIVER=wayland SDL_AUDIODRIVER=dummy FZERO_TEST_GPU=1 \
  ../fzero_host_ui_tests)
```

The log must report `renderer=gpu`, `GPU backend: vulkan`, and
`host UI tests: passed`. This checks all four styles, three aspect modes,
protected HUD colours, sampling, resizing, overlays, screenshots, and bloom.
To check fallback, use another test directory and replace `FZERO_TEST_GPU=1`
with `SDL_GPU_DRIVER=fzero-unavailable-test FZERO_TEST_FALLBACK=1`.

The launcher lifecycle check needs your ROM and an active desktop:

```sh
SDL_VIDEODRIVER=wayland python3 tests/test_launcher_lifecycle.py \
  build/fzero_recomp "/path/to/F-Zero (USA).sfc"
```

It checks Play with 30 frame readbacks, cancellation, and an intentional audio
startup failure. GTK warnings are fatal; settings and saves use a temporary
directory. These desktop checks are separate from CTest.

On Windows or Linux, run the following check with a local ROM and a build
or extracted release. Use `python` and the `.exe` path on Windows.

```sh
python3 tests/test_managed_data.py build/fzero_recomp "/path/to/F-Zero (USA).sfc"
```

The test uses disposable standalone, custom and managed folders. It checks
path priority, invalid installations, a moved ROM and legacy saves. Add
`--desktop` for Play, Skip Launcher, cancellation and direct game starts.
On macOS, use a disposable account and run the extracted app with
`recompdata/` beside it. Check that the bundle and standalone Application
Support files stay unchanged when using shared data. The packaging scripts
check the manifest, layout, version and absence of player files in each archive.
