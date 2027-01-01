# F-Zero UI adapters

The launcher remains pinned to `773155ae7d3be80a21d40851b58f99c79e003de1`.
The patch selects project-owned Display, Hotkeys and input-source renderers,
allows the Display card to fit seven rows, adds the host save-folder picker,
and hides unsupported pad remapping. When RecompLauncher manages the save
folder, the adapter replaces the folder picker with a status message.
The host Aspect Ratio selector stages Original, 16:9, and 32:9 without changing
the pinned boolean widescreen ABI.
It changes no shared ABI, emulator behavior or other game.

CMake normalises the backend's line endings, copies it into the build directory,
and applies the patch there with Git outside the source checkout's repository
scope. It checks for adapter markers because Git can otherwise report success
while skipping an ignored build-local file. The original submodule stays clean.
The generated copy is disposable and must not be committed. This adapter and
`src/launcher_controls.inc` belong to F-Zero; they are not a generic upstream
feature. The patched backend retains recomp-ui's MIT licence and notices.

When changing the dependency pin, review and refresh the adapter, configure
from a fresh build directory, run the host/UI tests, and inspect the launcher
at its default and minimum sizes. Verify that Play transfers and saves settings,
that the runtime reads them, and that closing the launcher discards staged
Display edits. FPS and keyboard binding editors persist edits immediately,
matching the pinned launcher's existing binding behavior.


## Runtime menu

`0002-fzero-runtime-quit.patch` adds Quit directly below System in the existing
runtime settings sidebar and compact section list. Resume remains in the
existing footer. The game host owns Quit selection, keyboard/gamepad routing,
and the immediate shutdown request. Moving the pointer selects rows; a
stationary pointer does not override keyboard/gamepad focus. Highlighting Quit
keeps the current settings page visible.

`0003-runtime-menu-scaling.patch` backports the desktop scaling from
[recomp-ui a615111](https://github.com/mstan/recomp-ui/commit/a6151117f5cfd91565cd4d9c0155f6418c83e6d4).
It applies after the Quit patch and uses the pinned renderer's section and
style functions. The menu scales with the shorter window dimension from
1× at 720 to 3× at 2160. The host supplies higher density glyphs for large
menus in `src/runtime_ui_imgui.cpp`.

`0004-runtime-small-windows.patch` adapts upstream changes for the
[footer](https://github.com/mstan/recomp-ui/commit/310c855dd2432acb61672d0c567dcd77bf528ac1),
[description wrapping](https://github.com/mstan/recomp-ui/commit/ec08bdd32853cab8dbf12428adbd2f6ae803160c)
and [selection scrolling](https://github.com/mstan/recomp-ui/commit/b2db2f590f408c8d73d244628ae864939e9e3df1).
At 224 units high, wrapped hints leave too little room for the list.
The patch reserves space for Resume and status messages, then selects the
longest hint that fits on one line. It also keeps Back outside the list
and hides descriptions in short windows.

`fzero_target_runtime_ui()` applies all three patches to a build-local renderer
copy for the game and host/UI tests. A patch mismatch or missing marker
stops configuration. The pinned model, public ABI and dependency checkout
stay unchanged. The renderer copy retains recomp-ui's MIT licence and notices.
When updating the pin, remove the scaling backport if the new renderer
includes it. Check resizing between small windows and 4K, both sidebar and
compact layouts, and keyboard, gamepad and mouse selection of Quit.
Check all three aspect ratios at 1×. Verify that the user can increase
Window Scale, return to 1× and select Resume with a status message visible.
