# 001 · Implementation checklist

Use the IDs from the [specification](spec.md#acceptance-checks). Baseline
results describe the prototype and do not establish that a fix works.

## Baseline

- [x] Record the [prototype audit](../prototype-review.md) and the isolated build without the demo.
- [x] Reproduce a blocked reload, missing header rebuild, and missing graphics on a fresh checkout.

## Emulator and USB input

- [x] 001-I · Exercise the automated PPSSPP navigation command and inspect the captured frames. See the [function walkthrough](navigation-review.md).
- [x] 001-I · Verify five consecutive passes on PPSSPP Headless 1.20.4, a run with fallback graphics, and an expected failure using Triangle instead of Cross.
- [x] 001-I · Press F5 in VS Code 1.119.0 on the current Nix computer using an isolated workspace, profile and Xvfb display. The Docker build and PPSSPP test passed.
- [ ] 001-I · Repeat F5 on the second laptop when its development environment is synced. Deferred by the user.
- [x] 001-J · Check both RemoteJoy module paths, the missing module case, and all 12 button pairs with simulated PSPLink tools.
- [x] 001-G · Launch the prototype from `host0:/` on the PSP-3000 with PSPLink 3.2.1 and restart the session to load a rebuilt PRX.
- [x] 001-G · Fix [incomplete frames](navigation-review.md#preventing-partial-frames-on-the-psp-3000) and retest physical Cross. The LCD showed a stable FILE label and all eight Files captures matched PPSSPP across both buffers.
- [x] 001-G · Confirm that physical Circle returns to a stable Home screen. Both return captures matched PPSSPP.
- [ ] 001-J · Resolve the missing RemoteJoy thread on the PSP-3000. The module appeared in `modlist`, but USB Cross and Circle left the display unchanged. Verify each button with a screen change.
- [x] 001-K · Verify direct USB Cross and Circle on PSPLink 3.2.1 with matching receipts and pixel-identical Files and Home screenshots. See the [two C functions](usb-input-review.md).
- [x] 001-K · Check all 12 button messages and four error cases with a simulated socket. Verify the isolated USB build matches the tested PRX and the regular binaries are unchanged.
- [x] 001-K · Exercise the VS Code launch and reload commands with simulated PSPLink processes.
- [x] 001-K · Run F5, USB reload and debugger Stop in VS Code on this machine with simulated host tools. Confirm two PRX launches and removal of the owned session.
- [x] 001-K · Run F5, reload and Stop in an isolated VS Code window with the PSP-3000 connected. PSPLink reported module IDs `0x00EF2837` then `0x00EF2839`. The test PRX acknowledged START. Stop removed the shell, pipe and bridge ownership records. The second laptop is deferred.

## 1. PSPLink reload

- [x] 001-D · Test a missing pipe, an abandoned pipe, a full pipe and a live reader without connecting a PSP.
- [x] 001-D · Bound the operation, test the recovery message, and verify the live reader receives exactly one launch command.
- [x] 001-G · Test the [reload command](reload-review.md) on PSPLink 3.2.1 with a running USB build, after Start and when switching builds.

## 2. Session ownership

- [x] 001-E · [Isolate session cleanup](session-review.md). Verify stale IDs, copied ownership records, a busy port, signal handling, child processes and forced termination.
- [x] 001-E · Verify unrelated sessions survive and repeated Stop calls succeed for PSPLink, PPSSPP and Xephyr.
- [x] 001-G · Report an unconfirmed debugger command on timeout. A simulated timeout returned 124 and failed the task.

## 3. Builds and assets

- [x] 001-B · Generate header dependencies and verify incremental rebuilds.
- [x] 001-A · Share the SDK setting and build steps across entry points.
- [x] 001-A · Supply default graphics and compare both output trees from a fresh checkout.
- [x] 001-C · Check preservation of custom assets and edited settings during rebuilds.

- [x] Run the [disposable build test](../../tests/check-build.py) with the MP3 player. A framebuffer header change rebuilt 5 of 16 objects. Repeating the build recompiled none.

## 4. Cleanup and final checks

- [x] 001-L · Test C/C++ 1.31.5 in a disposable VS Code 1.119.0 workspace
  on NixOS. Before installation there was no C/C++ provider. Installing the
  workspace recommendation enabled descriptions for `mp3_play`, `current`
  and `FOLDER_CAPACITY` in `folder_queue.c`. The `if` keyword had no hover.
  A profile containing only the test harness verified workspace scope.
  Keep the explicit `.js` entry point and local `dist` directory in
  [the setup script](../../scripts/project-code.sh). The extension host
  needs these to validate the entry and associate it with its debugger.
- [x] 001-H · Phase 1 kept both manual helpers. The [MVP cleanup](../prototype-review.md#mvp-cleanup) later consolidated them into the managed launcher.
- [x] 001-H · Retire unused demo code and correct the build and control instructions.
- [x] 001-F · Run PPSSPP 1.20.4 inside Xephyr on a private Xvfb display. Reload preserved the wrapper PID. The held runner stopped only the emulator. Explicit Stop closed both. The headless reference test passed separately.
- [x] 001-G · Retest the managed launcher on the PSP-3000. PSPLink confirmed both USB PRX launches across a reset, acknowledged START and passed repeated host cleanup.
- [x] 001-G · Verify the local C/C++ extension, SDK headers and source mapping. The debug adapter loaded the ELF and verified a breakpoint at `psp_setup_callbacks()` in `src/main.c` without a target.
- [x] 001-G · Run the project C/C++ adapter with PSPLink and the regular PRX. Continue past the SDK startup frame. GDB stopped in `main()` at `src/main.c:71`, address `0x0880762c`. The stack trace resolved to the local file.
- PSPLink rejected GDB detach. A PSPLink reset restored the shell. The reset command itself timed out, so we verified `pwd` worked and `modinfo @psplayer` reported no module before running post-debug cleanup.
