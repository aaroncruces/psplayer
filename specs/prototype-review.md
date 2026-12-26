# Prototype review

## MVP cleanup

The MP3 player keeps Home, Files and Now Playing. The cleanup removed
unused screen values, the duplicate startup setter and settings with no
reader. New settings files contain only the active theme. Existing settings
and local artwork stay in place.

- [Home](playback-review.md#home_screen_render) draws the two 16-bit
  texture slots the app loads. The [theme loader](functions/theme.md)
  keeps only pixels and stride after reading them. The 32-bit framebuffer
  remains unchanged.
- The [startup cleanup](004-mvp-alignment.md#startup-cleanup) removed
  the last placeholder letters. With no pictures installed, the menu
  sits on a white background. The regular font atlas draws every label.
  Main requests digital buttons, and the [settings reader](functions/settings.md)
  checks each location once.
- Use `scripts/psplink-run.sh` for a managed build and run. It starts
  the Python session directly. The old build-run, run-and-wait and
  session wrappers have no remaining project callers. Use
  `scripts/prepare-theme-assets.sh` for the active asset workflow.
  The standalone sync wrapper and its unused mode were removed.

Before the startup cleanup, PPSSPP showed zero changed pixels on Home with the default theme, the
local temporal theme and missing theme files. The default EBOOT shrank
from 287,322 to 282,662 bytes with the project SDK. Folder navigation,
playback, cover fallback, device indicators and the clean build passed.
The last PSP-3000 listening session used the build before cleanup.

## Historical prototype

Baseline commit `fd63b71`. Keep the current build and deployment workflow.
The first changes should make it safe to rerun and reproducible on a second
computer. Keep the graphical prototype available until replacement screens
work through both launch paths.

## How graphics reach the PSP

1. The VS Code build, PPSSPP runner, and managed PSPLink session invoke
   `scripts/prepare-theme-assets.sh` on the host. It calls ImageMagick and
   `transform-png-raw.sh`, which uses Python for 16-bit pixel packing.
2. `pspdev.sh` runs the SDK in Docker. The makefile builds the app and calls
   `sync-runtime-assets.sh` to mirror the theme tree into both output folders.
   Invoking `./pspdev.sh make all` directly skips image preparation.
3. PPSSPP runs `release/EBOOT.PBP`. The USB workflow serves `tmp/` through
   `usbhostfs_pc` and runs `host0:/psplayer.prx` via `pspsh`. That gives the
   program access to `tmp/themes/` without installing the theme on the PSP.
4. `src/state/theme.c` selects hard-coded background files. `src/lib/theme.c`
   reads them into heap memory. The CPU drawing routines in
   `src/lib/graphics/framebuffer.c` write pixels to two VRAM framebuffers.
   This gives us a baseline for comparing a future GPU renderer.

## Keep and improve

| Components | Decision and reason |
| --- | --- |
| `pspdev.sh`, `makefile`, `.vscode/`, `sync-pspsdk-headers.sh` | Keep the SDK container, host-owned artifacts, editor tasks, and header cache. Make the compiler, header sync, and debugger honor one image setting. Add compiler-generated header dependencies and a separate optimized build for timing tests. |
| `ppsspp-run.sh`, `ppsspp-reload.sh`, `ppsspp-stop.sh` | Keep the persistent Xephyr window and reload command. Share the duplicated process cleanup code. Verify ownership before sending signals and remove the broad display-name kill fallback. |
| `psplink-run.sh`, `psplink-session.sh`, `psplink-rebuild-reload.sh`, `psplink-clean.sh` | Keep manual reload over an existing shell. Bound writes to the command pipe. Track the real shell or its owned process group. The current pipeline saves the PID of its last process, `tee`. Cleanup runs even at session startup and can kill other projects' `pspsh` or `usbhostfs_pc` processes by name. Remove the obsolete `entr` cleanup when replacing that logic. |
| `psplink-debug-prepare.sh`, `psplink-host.sh`, `psplink-wait-ready.sh`, `psplink-send.sh`, `psplink-reset.sh`, `psp-gdb-mi.sh` | Keep the separate debug and reset commands. Verify the GDB connection and source paths on hardware. A timeout in the send helper currently reports success without confirming that the command took effect. |
| `prepare-theme-assets.sh`, `transform-png-raw.sh` | Reuse PNG/BMP input, pixel packing, and incremental conversion. Move generated files out of the source tree. Track converter settings as well as source changes. Generate the selected format per element and its metadata as described in [theme design](theme-design.md). |
| `sync-runtime-assets.sh` and store copy rules | Limit mirroring to disposable build output. The script removes destination-only files, including custom themes. Seed missing settings without overwriting user edits when source templates get newer. |
| `init_sampling_analog`, `psp_callbacks`, `init_store`, `lib/store.c`, `state/settings.c` | Keep input initialization, callback registration, defaults, INI parsing, and theme-name checks. Coordinate saving playback state on exit. The callback currently exits directly. Consolidate duplicated settings paths and defaults. |
| `lib/theme.c`, `graphics/framebuffer.c` | Retain as tested building blocks and a rendering reference. Check texture size calculations and file sizes before accepting designer-supplied metadata. Measure before choosing which drawing routines to retain. |

## Replace or retire

| Candidate | Disposition |
| --- | --- |
| `src/screens/hello_world.{c,h}` and `src/lib/init_subsystems/init_debug_screen.{c,h}` | First removal candidates. Only the demo calls the debug initializer. A clean build excluding all four files succeeded. Update the makefile examples and README alongside removal. |
| `psplink-build-run.sh` | It prepares and builds, then calls the regular session which repeats both steps by default. Consolidate the builds. Keep a forwarding entry point if another computer relies on it. |
| `psplink-run-and-wait.sh` | Manual experiment with no current task or script caller. Retire if no external workflow uses it. Its Cross-to-exit message describes the old demo. |
| `main.c` screen dispatch, `state/app_state.c`, Home and File Browser placeholders, `graphics/block_font.c` | Replace incrementally with the four tabs, modal menus, mapped input, and text rendering for real filenames. The block font draws only seven letters. START currently exits the prototype. |
| Fixed paths and sizes in `state/theme.c` | Replace with per-element lookup and default fallback once the desktop converter supplies metadata. Preserve local artwork, including the temporal theme, during migration. |

Keep `src/psp_example.jpg` while the README references it. Update the
README's machine-specific paths, image preparation steps, runtime asset
instructions, and outdated demo controls when consolidating the workflows.

## Checks performed

- All 20 shell scripts passed `bash -n`. The 13 VS Code tasks and three
  launch configurations reference existing executable paths and task labels.
- An isolated `git archive` build produced the EBOOT, PRX, and ELF. The
  deployed theme directories were empty. Only placeholders are tracked
  under `src/themes/`. The broad image rules in `.gitignore` exclude local
  originals. Track the intended default source artwork in a dedicated
  directory or supply a reproducible default. Keep generated files ignored.
- With copies of the local originals, both output trees matched. Each held
  24 files totaling 8,362,461 bytes, including originals, intermediates,
  and three raw formats. A second preparation reused all 12 raw outputs.
  Separate PNG and BMP samples both converted successfully.
- A host C test loaded the default settings and two textures in each output
  layout. The two textures occupied 768 KiB combined. The two framebuffers
  use another 1,088 KiB of VRAM by calculation. Package size, heap use, and
  framebuffer use are separate measurements. Host warnings flagged two
  partial `ThemeTexture` initializers in `state/theme.c`. Use `{0}` for both.
- Touching `framebuffer.h` in the isolated build caused no recompilation
  in a subsequent SDK make dry run. A reload against a test pipe with no
  reader blocked until an external timeout stopped it.
- The host detected a Sony PSP Type B device. Existing local logs record
  an earlier successful PRX launch. No current PSPLink session, on-screen
  graphics, PPSSPP window, or GDB connection was tested live in this review.

No source files, scripts, or local artwork were removed during the review.
