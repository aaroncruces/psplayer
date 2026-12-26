# Bring the working MP3 player into line with the architecture

## Scope and review rule

Keep the behavior of revision `8ae3a3d`. Use its screenshots, audio and
controls as regression checks. Choose implementations from the
[architecture](architecture.md), [conventions](conventions.md) and
[first release](first-release.md). Review one change at a time. Record
evidence below before advancing. An emulator pass leaves the physical
checks open.

Keep Home, Files, Now Playing, the same navigation and START exit, folder
order, MP3 playback and errors, pause, skip, automatic advance, tags,
folder artwork, theme fallback and device indicators. Preserve full player
gain and the system volume readout. The meter currently needs the
[PSPLink reader](003-device-status.md). No new screens, commands,
file formats, settings or library features in this pass.

## Work in order

| Step | Gap at baseline and change to make | Evidence required | Status |
| --- | --- | --- | --- |
| 1. Draw the current UI | CPU loops in framebuffer.c expand colors and blend pixels. Send all existing primitives and cached text to libGU. | Compare both Home themes, fallback, navigation, art, status and audio against the baseline. Inspect on the LCD and measure frame cost. | Implemented. Emulator and silent PSP checks passed. Physical profiling open. |
| 1a. Share application state | Consolidate the screen, selected position, queue length and track details in one global record. | Verify independent browsing, Stop and replay, boundary handling, and the linked memory change. | [C and PPSSPP checks passed](#shared-state-evidence). |
| 2. Schedule frames | main.c repaints both buffers per event and polls during playback. Track visible changes and present once per change. | Count lists at idle, during playback and on input. Switch the capture test from matching both buffers to observing the displayed buffer. Check alternating screens for stale pixels. | [PPSSPP and silent PSP checks passed](#step-2-evidence). |
| 3. Isolate MP3 decoding | mp3_player.c owns both sceMp3 operations and playback policy. Separate open, refill, decode and close behind a small C interface. | Preserve PCM, elapsed time, gain, EOF, bad-file recovery and channel release. | [PPSSPP and PSP-3000 playback passed](#step-3-evidence). Intermittent firmware wait remains open. |
| 4. Coordinate audio | Replace volatile command flags, polling and blocking UI waits with bounded messages, explicit ownership and completion events. Keep audio independent of UI work. | Stress skip, pause, stop, error and exit during playback. Measure underruns, stack margins and response before tuning priorities. | [PPSSPP and PSP-3000 checks passed](#step-4-evidence). Physical timing and underrun counts remain open. |
| 5. Move file work | Directory enumeration and sorting, queue construction and tags can block the UI. Bound requests and results on a sleeping worker. | Check ordering and memory limits in large folders. Rapidly change selection and reject obsolete results. | [PPSSPP, host and PSP-3000 checks passed](#step-5-evidence). |
| 6. Prepare covers | Step 5 moved the existing crop and decode with the tag loader. Profile peak memory and compare the current stb_image path with libpng, libjpeg and native JPEG using the same fixtures. | Check JPEG, PNG, transparency, fallback and cancellation. Verify the GPU has finished before reusing memory. | Open |
| 7. Separate controls | Screen logic reads PSP button masks. Map the current bindings to actions at the input boundary. | Replay existing navigation, HOLD, playback and exit checks without changing any binding. | Open |
| 8. Verify resource budgets | Compare debug and optimized builds. Measure peak RAM, VRAM, stack, input latency, playback gaps and battery use on the same workload. | Record the build, model, fixture and measurements. Keep PSP-1000 hardware compatibility open until tested there. | Open |

Keep [theme packaging](theme-design.md), [editable mappings](controls.md),
a library index, persistent caches, new playback modes and other feature work
in the [backlog](../TODO.md). This sequence can change when measurements
show a more urgent problem.

## Step 1 evidence

### What changed

The [renderer](functions/framebuffer.md) submits solid rectangles, clears,
opaque images, translucent overlays and batched text through libGU. The
[page and region contract](theme-design.md#texture-pages-and-coordinates)
separates the stored texture, source crop and LCD position. The font is
the first atlas. Home images and the current cover keep independent pages.
The CPU still prepares the font at startup and converts covers when loaded.
No new icon assets or theme files are required.

### Regression checks

| Check | Result |
| --- | --- |
| SDK builds | Normal EBOOT, USB-input PRX, volume test and preview compiled with large memory disabled. Fresh build, assets, GDB source lookup and incremental rebuild passed. |
| Host | All 29 Python tests passed. |
| PPSSPP Headless 1.20.4, software graphics | Home, Files, folder order, stereo PCM, pause, resume, background listening, skip, stop, EOF, errors and recovery passed with the existing expected hashes. The demo completed with 3,609 output blocks at full player gain. |
| Status and artwork | Regular and preview indicator rows passed. JPEG priority, PNG, corrupt JPEG fallback, grayscale, grayscale with alpha, oversized and invalid covers passed. |
| Home before and after | The alternate theme and missing-asset fallback matched exactly. Hardware-style RGBA4444 blending changed 3,444 of 130,560 default Home pixels by at most 1 per RGB channel compared with CPU blending. |
| Atlas stress in disposable builds | The default background drawn in 441 regions of up to 23 × 13 and in 2,040 regions of 8 × 8 matched the normal libGU screen exactly. The latter exceeds the list capacity even for vertices alone. The test also submitted an out-of-bounds 2 × 2 crop at (511, 511), which drew nothing. |
| PSP-3000 via PSPLink | After resetting the old player, the USB-input build acknowledged Cross, Circle and START. Two silent Files captures matched each other. Home before and after matched PPSSPP exactly. START unloaded the player. The bridge was closed. |

An early PPSSPP capture accepted an unfinished back buffer twice. During
step 1 the player mirrored both buffers, so the test required them to agree.
[Step 2](#step-2-evidence) replaced this temporary check with a read of the
buffer selected for display. The earlier expected hashes are unchanged.

To repeat the automated checks from the project root, run the following
commands individually. The existing tests stage their own music fixtures.

```sh
./pspdev.sh make all usb-input volume-test volume-preview
python3 -B -m unittest discover -s tests
python3 -B tests/check-build.py
bash scripts/ppsspp-test.sh --folders
bash scripts/ppsspp-test.sh
bash tests/check-device-status.sh
bash tests/check-folder-art.sh
```

### Resource comparison

Both builds use two 512 × 272 × 4-byte color buffers, **1,114,112 bytes of
VRAM** in total. No depth buffer is used for drawing. Main RAM holds a
32 KiB list including vertices, a 32 KiB font atlas and a 128 KiB RGB565
cover page. The former packed thumbnail used 56,448 bytes. The loaded
Home background and overlay still occupy up to 768 KiB together.

| Normal debug ELF from psp-size | CPU baseline | libGU |
| --- | ---: | ---: |
| Text | 229,512 B | 235,360 B |
| Initialized data | 5,284 B | 6,204 B |
| Zero-initialized data | 183,012 B | 323,680 B |
| Total | 417,808 B | 565,244 B |

The linked sections grew by 147,436 bytes. Peak heap, stacks and VRAM must
be measured separately. The SDK symbol table confirms the three reserved
buffers. The build still uses `-O0`.

In disposable builds, force 32 consecutive draws of idle Home with the
default theme. Sample `sceKernelGetSystemTimeLow` before drawing, before
the swap function and after it returns. Discard the first two frames and
take the median of the remaining 30. Record samples in RAM and write them
after the loop. The libGU list used 2,052 bytes before termination.

| Emulated interval | CPU baseline | libGU |
| --- | ---: | ---: |
| Before drawing through return from screen rendering | 161,540.5 µs | 75 µs |
| Before drawing through presentation and vertical blank | 166,830 µs | 15,951 µs |

The first interval includes CPU pixel work in the baseline and command
submission in the new build. The GE can still be busy at the second sample.
These are PPSSPP guest clock intervals under forced redraw. They cannot
establish physical CPU utilization, speedup or battery savings.

### Remaining checks

- Compare the same screen on physical hardware with fixed brightness and
  clock settings. Include peak memory and idle redraw counts.
- Check the LCD for tearing and listen through a track change on this build.
  PSPLink captured silent frames only. Avoid debugger captures while audio
  is playing.
- Confirm PSP-1000 behavior on an actual PSP-1000. The large-memory flag
  alone does not establish compatibility.

## Shared state evidence

The [application state](architecture.md#application-state) increment
precedes frame scheduling. The main thread owns one record. Use
`print app_state` in GDB to inspect it. Browser rows and audio resources
retain their separate lifetimes.

| Debug PSP build | Before | After |
| --- | ---: | ---: |
| Initialized data | 6,204 B | 6,200 B |
| Zero-initialized data | 323,680 B | 322,380 B |
| Combined static data | 329,884 B | 328,580 B |

`psp-nm` reports one 308-byte `app_state` symbol. Its fields replace
existing storage. The queue now builds the selected path on demand,
removing its permanent 1,280-byte path buffer. The player still owns
the resolved path for the audio thread. Combined static data decreased
by 1,304 bytes including layout changes. With `-O0 -fstack-usage` the
PSP compiler reports 1,304 bytes for the new `play_track` stack frame,
including the temporary path. This excludes nested calls. Peak stack use
on the physical PSP is still unmeasured.

The [standalone C test](functions/app-state-test.md) passed with warnings
treated as errors at default optimization and at `-O2`. PPSSPP passed the
folder playback suite, full demo, both indicator builds and all seven cover
cases. The cover suite needed an isolated rerun after one unstable
Playing capture. No expected hashes were changed. The earlier hardware
result applies to the renderer. This state change has no new LCD or
physical playback measurement.

## Step 2 evidence

The [main loop](003-now-playing.md#main) collects visible changes into
a single redraw flag. Every draw covers the whole display. After the GE
finishes, libGU still swaps the buffers at vertical blank. The old screen
can stay in the other buffer until the next real change. The main thread
continues to handle controls and sample device status when drawing is idle.

### Before and after on PPSSPP

Compared the same one-song fixture and the same folder inputs on PPSSPP
Headless 1.20.4 using software graphics. Counts come from [the emulator
log](003-playback-tests.md#displaystats). The initial black buffer is
excluded from the presentation count. Two setup lists are included in
the GE list total.

| Workload | Previous build | Single presentation |
| --- | ---: | ---: |
| Ready through Finished, UI presentations | 196 | 98 |
| Ready through Finished, total GE lists | 198 | 100 |
| Stereo output blocks during that run | 3,609 | 3,609 |
| Initial Home, UI presentations | 2 | 1 |
| Up on Home, additional presentations | 2 | 0 |
| Open Files, additional presentations | 2 | 1 |
| Up at first Files row, additional presentations | 2 | 0 |
| Enter album folder, additional presentations | 2 | 1 |

The demo's Ready, Playing and Finished digests matched across builds.
The [folder checks](003-playback-tests.md#checkfolders) also measured
zero extra lists and presentations during a pause, a rejected skip at the
end and more than one second of audio on Home. Files resumed the correct
clock and queue when reopened. A preliminary folder run hit a PPSSPP
debugger memory-read timeout. Both subsequent folder runs passed.
The demo, normal and preview indicators, seven artwork cases, standalone
C state test and clean SDK build passed.

The [UI sample](architecture.md#application-state) moves status and elapsed
seconds from main's local variables into the global record. The PSP symbol
grew from 308 to 316 bytes. The debug ELF gained 8 bytes of zero-initialized
data and 336 bytes of text. The two VRAM allocations are unchanged.

### Silent PSP-3000 check

The USB-input build showed Home at `0x04000000`, Files at `0x04088000`
and Home again at `0x04000000`. Up on Home and Up on the first Files
row each preserved the display address and pixels. Returning to Home
matched the original screenshot pixel for pixel. START unloaded the player
and the host bridge was closed.

These are framebuffer captures. Visual LCD stability, listening on this
build, physical CPU utilization and battery life remain unmeasured.

## Step 3 evidence

The [decoder](playback-review.md#decoder_open) owns file I/O, the two
firmware modules, the MP3 resource pool, the stream handle and both buffers.
The [player](playback-review.md#output_track) owns pause, stop, time and
completion. The [output module](playback-review.md#audio_output_write)
owns the sample rate conversion channel. All three run on the existing
audio worker. The UI and queue still use the same player API.

### Regression checks

- The normal, USB-input, volume reader and preview builds succeeded.
  The build test checked symbols, dependencies and clean rebuilds.
  The host state and queue check and all 29 desktop tool tests passed.
- The pre-split and post-split PPSSPP runs matched on Ready, Playing
  with the moving progress area masked, and Finished at 01:34. Both
  logged 3,609 stereo blocks at 44.1 kHz, 98 presentations and 100
  GE lists including startup.
- The [decoder check](003-playback-tests.md#checkdecoder) matched every
  full block's address to the submission at full gain. It checked native
  EOF in the demo and channel, handle and pool teardown in both runs.
  The folder run covered six playable streams, pause, resume, skip, stop,
  malformed input and recovery. Both device-status cases and seven cover
  cases passed on rerun after two debugger capture failures.
- A one-off host test with simulated SDK calls failed each of 14 setup
  calls in turn. The decoder unwound resources in reverse order and
  reopened successfully. It also handled both EOF results, bad block
  lengths, channel resizing and exhaustion of the release retries.
- In both the old and new builds a separate 48 kHz stereo tone reached
  `sceMp3Init` in PPSSPP, which returned `SCE_MP3_ERROR_BAD_SAMPLE_RATE`.
  Both produced the same “Cannot play” screen, submitted no audio and
  released the handle and resource pool. The regression fixtures remain
  at 44.1 kHz. The PSP-3000 accepted a 48 kHz test file.

### Memory and hardware

The debug ELF grew from 235,600 to 236,320 bytes of text and from
322,388 to 322,400 bytes of BSS. The extra 12 bytes of static storage
track the decoder stage, file and handle. Initialized data stayed at
6,200 bytes. The 16 KiB input ring and 9 KiB PCM buffer are unchanged.
The worker keeps two integers for the output channel on its stack.

The PSP-3000 USB build matched PPSSPP's Ready screen pixel for pixel.
The [hardware retest](003-playback-tests.md#decoder-retest-on-psp-3000)
found two firmware waits on Loading after Ready captures. With no
pre-playback captures, silent 44.1 and 48 kHz MP3s reached Finished at
00:03. The listener confirmed piano playback on the retry. The PSP
reached Finished at 01:34. A second listening run confirmed playback,
system volume indication and exit with the read-only PSPLink reader.
The intermittent Media Engine wait remains open.
The emulator checks the API calls. It cannot measure physical Media
Engine utilization, CPU load or battery life.

## Step 4 evidence

The [UI](003-now-playing.md#main) applies input before it
[consumes worker events](playback-review.md#mp3_update). A new track
can replace the pending path while the previous worker drains. A Stop
clears the request. A late completion cannot advance a cancelled queue.
The worker sleeps on a PSP event flag while paused. Only process exit
uses a bounded wait. The decoder and channel still have a single owner.

### Checks and measurements

- The demo reached 01:34 with 3,609 output blocks, 98 UI presentations
  and 100 GE lists. The folder test covered six playable tracks and three
  invalid opens. Resume, Skip and Stop each woke a sleeping worker.
  A debugger timeout reading the finished screen cleared on rerun.
  The [exit test](003-playback-tests.md#checkexit) verified START during
  active output, cleanup of the channel, decoder, thread and event flag,
  then application exit.
- Three runs of a temporary PPSSPP stress build each issued 50 rapid
  replacements followed by the real selection, 100 pause toggles,
  repeated Stop, a missing file, recovery and replay from pause. All
  completed with four output reservations and five worker lifetimes.
  Superseded paths never launched workers. A separate simulated two-second
  stall returned from shutdown in 500,009 emulated microseconds. A timeout
  leaves live objects for process exit. It cannot repair stalled firmware.
- Both device indicator cases, all seven cover cases, the host queue
  and state check, all 29 desktop tests and the clean build check passed.
  The debug ELF gained 1,092 bytes of text. Initialized data and BSS
  stayed at 6,200 and 322,400 bytes. The kernel allocates one event flag
  per active worker. The path uses space in its existing 32 KiB stack.

Temporary instrumented builds ran the same demo in PPSSPP three times
each. Immediately after ten seconds of submitted audio, main called Stop.
The times below use the emulated system clock. All three runs agreed.

| Measurement | Before | After |
| --- | ---: | ---: |
| Time inside Stop | 57,892 µs | 2 µs |
| Stop request through decoder close | 57,879 µs | 57,880 µs |
| Longest interval between accepted blocks after warmup | 26,131 µs | 26,131 µs |
| Audio stack free after decoder close | 32,288 bytes | 32,248 bytes |
| Main stack free after cleanup | 258,328 bytes | 258,328 bytes |

There were no gaps longer than two 1,152-frame blocks after warmup.
These intervals measure submission cadence. They cannot establish a
hardware underrun count or physical button latency. Keep priority 24 and
the existing stack budget until physical measurements justify tuning.

### PSP-3000

The test used the read-only system volume reader and the piano demo.
During pause the worker was asleep on the `psplayer_audio` event with
only STARTED set. Two checks showed 2,756 releases and identical run
clocks. The worker had 32,208 bytes of stack free and the UI had 258,312.
The listener reported success, but the bridge still showed a paused
worker and the volume reader loaded. We reset that session and verified
that both modules were gone before checking exit independently.

The separate USB input test used a silent 44.1 kHz stereo MP3 verified
in PPSSPP first. The local file position advanced from 29,900 to 44,812
bytes, then held at 44,812 across two samples during pause. Square closed
the file while paused. Cross opened it again and the same two offsets
repeated. START during playback returned to PSPLink. The player was
absent from the module list and the project bridge was closed. This
checks file activity and exit. Listening quality requires an audible song.

## Step 5 evidence

The [file worker](005-file-worker.md) sleeps at priority 48. The UI
submits a directory or track request and continues taking input. During
a scan, Files preserves the previous frame until the worker hands back
a complete listing. Back and exit remain available while rows are pending.
The first device reading and the completed demo probe share one Ready frame.

Two fixed listings replace the browser rows and the separate queue of
copied names. Each holds a path, 128 rows and the index of the first
playable file. The [queue](002-folder-playback.md#folder_queue_start)
retains the selected listing while later scans reuse the other buffer.
The worker also runs the existing tag and cover loader. A new selection
removes the old thumbnail reference before the worker can reuse its page.
The decoder implementation and the one-page cover cache are unchanged.

### Host and emulator

- The [C queue test](functions/app-state-test.md) traversed 128 tracks,
  checked the longest supported joined path, rejected directory rows and
  out-of-range selections, and verified replay after the other buffer
  was overwritten. The 29 desktop tests and the clean build check passed.
- The demo reached 01:34 with 3,609 stereo submissions, 98 presentations
  and 100 GE lists. Both device configurations and all seven artwork
  cases passed. The exit test verified deletion of the file worker
  before its event flag and before the application exited.
- The [folder run](003-playback-tests.md#checkfileworker) completed
  16 alternating work and result signals on one thread, with the existing
  screen hashes and six playable tracks. An earlier debugger timeout
  reading a screen cleared on rerun.
- A temporary stress build scanned 150 MP3 names, kept 128 sorted rows
  and marked truncation. It replaced 40 scans and 40 metadata requests
  both before and after giving the worker time to finish. The final
  folder, title and cover always matched the latest selection. A missing
  directory returned a notice, cancellation discarded the abandoned scan,
  and audio advanced nine seconds during the exercise.

### Resource cost and PSP-3000

| Debug ELF section | Before | After | Change |
| --- | ---: | ---: | ---: |
| Text | 237,412 | 240,232 | +2,820 bytes |
| Initialized data | 6,200 | 6,204 | +4 bytes |
| BSS | 322,400 | 327,920 | +5,520 bytes |

The worker additionally reserves a 64 KiB stack and one event flag.
The PSP reported 61,128 stack bytes free after the demo JPEG and the
Memory Stick scan. Two idle samples showed the same release count of
150. The silent USB test matched PPSSPP's Ready screen pixel for pixel.
Circle opened Files and R returned to the identical Ready frame.

In a separate listening run with the real volume reader, the listener
confirmed uninterrupted piano while browsing and the same cover on
return. START unloaded the player and reader. The bridge was closed.
The physical MUSIC folder had zero visible entries, so large lists and
rapid replacements were exercised in PPSSPP. The current image decoder
can finish an obsolete image before processing the next job. Its peak
memory and worst-case latency remain for step 6.
