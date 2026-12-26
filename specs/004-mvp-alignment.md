# Bring the working MP3 player into line with the architecture

## Scope and review rule

**Paused after the Home texture change.** The outstanding measurements
and broader review remain open. The [roadmap](roadmap.md) now prioritizes
player features, beginning with [Browse](002-folder-playback.md#browse-tab).
The scope below describes the alignment work only.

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

The [startup cleanup](#startup-cleanup) changes one visual reference.
Home without a background now has a white surround with no partial letter.

## Work in order

| Step | Gap at baseline and change to make | Evidence required | Status |
| --- | --- | --- | --- |
| 1. Draw the current UI | CPU loops in framebuffer.c expand colors and blend pixels. Send all existing primitives and cached text to libGU. | Compare both Home themes, fallback, navigation, art, status and audio against the baseline. Inspect on the LCD and measure frame cost. | Implemented. Emulator and silent PSP checks passed. Physical profiling open. |
| 1a. Share application state | Consolidate the screen, selected position, queue length and track details in one global record. | Verify independent browsing, Stop and replay, boundary handling, and the linked memory change. | [C and PPSSPP checks passed](#shared-state-evidence). |
| 2. Schedule frames | main.c repaints both buffers per event and polls during playback. Track visible changes and present once per change. | Count lists at idle, during playback and on input. Switch the capture test from matching both buffers to observing the displayed buffer. Check alternating screens for stale pixels. | [PPSSPP and silent PSP checks passed](#step-2-evidence). |
| 3. Isolate MP3 decoding | mp3_player.c owns both sceMp3 operations and playback policy. Separate open, refill, decode and close behind a small C interface. | Preserve PCM, elapsed time, gain, EOF, bad-file recovery and channel release. | [PPSSPP and PSP-3000 playback passed](#step-3-evidence). Intermittent firmware wait remains open. |
| 4. Coordinate audio | Replace volatile command flags, polling and blocking UI waits with bounded messages, explicit ownership and completion events. Keep audio independent of UI work. | Stress skip, pause, stop, error and exit during playback. Measure underruns, stack margins and response before tuning priorities. | [PPSSPP and PSP-3000 checks passed](#step-4-evidence). Physical timing and underrun counts remain open. |
| 5. Move file work | Directory enumeration and sorting, queue construction and tags can block the UI. Bound requests and results on a sleeping worker. | Check ordering and memory limits in large folders. Rapidly change selection and reject obsolete results. | [PPSSPP, host and PSP-3000 checks passed](#step-5-evidence). |
| 6. Prepare covers | Step 5 moved the existing crop and decode with the tag loader. Profile peak memory and compare the current stb_image path with libpng, libjpeg and native JPEG using the same fixtures. | Check JPEG, PNG, transparency, fallback and cancellation. Verify the GPU has finished before reusing memory. | [PPSSPP and silent PSP-3000 checks passed](#step-6-evidence). |
| 7. Separate controls | Map the current bindings to actions at the input boundary. | Replay existing navigation, HOLD, playback and exit checks without changing any binding. | [Desktop, PPSSPP, PSP navigation and listening passed](#step-7-evidence). Physical HOLD remains open. |
| 8. Verify resource budgets | Compare playback continuity, control response, RAM, VRAM, stack use and battery drain. | Record the build, model, fixture and measurements. Keep PSP-1000 hardware compatibility open until tested there. | [Playback baseline](#runtime-measurements) and [304 KiB Home saving](#home-texture-memory) measured on PSP-3000. Battery and heavier workloads remain open. |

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
Home background and overlay occupied up to 768 KiB together in Step 1.
[Step 8](#home-texture-memory) reduced that to 464 KiB.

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

## Step 6 evidence

The [cover walkthrough](006-artwork.md) explains how libjpeg and libpng
now write sampled rows into the existing 128 KiB RGB565 page. A frame ends
with a GE synchronization before main can schedule another selection.
Selection drops the previous borrowed region first. A cancelled worker
can leave partial texels in the page, but it cannot publish those pixels
as a complete cover.

### Same images on the PSP-3000

A temporary SDK benchmark built at `-O2` opened the same fixture bytes
in memory for each decoder. The table gives one observed run on the
physical device. Times include decoding and preparing the crop. File
transfer, staging the input and saving the result are outside the timer.
Allocation wrappers summed requested bytes still live and recorded the
highest total. Excluded costs include the staged input, destination page,
thread stack, allocator overhead and private firmware memory. The first
stb_image call also retained 412 bytes of one-time stream overhead.

| Fixture | stb_image peak bytes | Row decoder peak bytes | stb_image ms | Row decoder ms | sceJpeg ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Demo JPEG, 250 × 250 | 305,469 | 32,367 | 46.3 | 35.5 | 8.2 |
| Baseline JPEG, 256 × 256 | 314,191 | 32,367 | 47.9 | 36.7 | 8.2 |
| Baseline JPEG, 512 × 512 | 1,199,695 | 41,071 | 165.7 | 124.1 | Failed |
| RGBA PNG, 256 × 256 | 526,592 | 53,455 | 76.6 | 70.1 | — |
| RGBA PNG, 512 × 512 | 2,101,760 | 57,551 | 239.3 | 227.8 | — |
| Progressive JPEG, 512 × 512 | 3,165,820 | 1,607,535 | 320.6 | 246.7 | — |
| Adam7 RGBA PNG, 512 × 512 | 3,675,136 | 57,551 | 321.1 | 325.8 | — |

The native trial used [sceJpeg](https://pspdev.github.io/pspsdk/pspjpeg_8h.html)
only for baseline 4:2:0 JPEGs. It was faster for the two smaller images.
The 250-pixel demo returned dimensions of 256 × 256 on hardware and
250 × 250 in PPSSPP. The 512-pixel fixture succeeded in PPSSPP and
returned `0x80650020` on hardware. That result applies to this image
and setup. It does not establish a general dimension limit. Native output
also needs a separate RGBA destination, 1 MiB at 512 × 512, alongside
the compressed input. The shipping path uses libjpeg throughout, avoiding
that allocation and a second owner for the AV codec module during MP3 playback.

### What improved and what it cost

The fixed texture remains 256 × 256 with a 168 × 168 visible crop. A
2,048-byte scratch row and coordinate table fit on the 64 KiB file worker
stack. The memory budget passed to libjpeg guides its virtual array
allocator. Progressive scans still retain coefficients and can take time
before the first row. Cancellation checks cannot interrupt a library call
already in progress.

| Debug ELF section | Before | After | Change in bytes |
| --- | ---: | ---: | ---: |
| Text | 240,232 | 739,548 | +499,316 |
| Initialized data | 6,204 | 6,464 | +260 |
| BSS | 327,920 | 328,456 | +536 |

The larger linked libraries cost 500,112 bytes across these sections.
For the demo alone that exceeds the temporary allocation savings. For
the largest fixtures the reduced peak more than covers that increase.
The interlaced PNG took slightly longer in this run. Whole-player peak
memory, optimized build size and loading time from the Memory Stick still
need measurement in step 8.

### Verification

- The [artwork cases](003-playback-tests.md#folder-artwork) passed in
  PPSSPP. Comparing the 28,224 visible RGB565 pixels per benchmark image
  in PPSSPP gave identical PNGs. JPEG rounding differed at 208 to 819
  pixels per fixture. The largest mean absolute difference for any color
  channel was below 0.1 on a 0–255 scale. The new demo image is therefore
  not pixel-identical to the previous decoder's output.
- A temporary stress build replaced 40 scans and 40 track requests.
  Instrumentation counted 20 abandoned decodes. Audio advanced four
  seconds, the last title and cover matched the requested track and the
  missing-directory and 128-row limit checks passed.
- The demo submitted 3,609 stereo blocks, with 98 presentations and
  100 GE lists. Folder playback, shutdown during playback, both status
  configurations, the C queue check, 29 desktop tests and clean build
  passed. The [source review check](../tests/check-c-docs.py) verifies
  the accompanying documentation and exact function bodies.
- In a separate silent USB run, the PSP-3000 Ready frame matched the
  new PPSSPP capture pixel for pixel. Circle opened Files and R returned
  to the identical frame. The file worker reported 58,364 stack bytes
  free and the same release count in two idle samples. START exited and
  the bridge closed. This step did not include a new listening session,
  physical rapid selection test or PSP-1000 trial.

## Startup cleanup

**Try this.** Start without a demo or theme, press Cross to open Files,
then Circle to return. Home should show the menu on white both times.
The [folder test](003-playback-tests.md#checkfolders) checks that screen
and the contents of the settings file created on first launch.

The old fallback drew HOME using 16 rectangles. The menu starts at
column 157 and hides the last three letters and part of the H. Only
the 10 × 76 left stroke and 33 × 10 more pixels of its crossbar survived.
Removing that drawing changed exactly those 1,090 pixels from black to
white on the first Home frame, while listening and after returning from
Files. The retired Home renderer used the shared
font atlas for the menu. None of the atlas storage was removed.

[Main](003-now-playing.md#main) now asks for button readings only.
[Settings](functions/settings.md#initsettingsstate) opens each candidate
once and gives that open file to the [INI reader](functions/settings.md#storereadstring).
With a valid installed file, PPSSPP logged one open instead of two.
The default and temporal themes matched the earlier captures exactly.
An invalid path, an empty name and a 32-byte name left the settings files
unchanged. A valid later copy still worked after an invalid first one.

| Same SDK and debug flags | Before | After | Bytes saved |
| --- | ---: | ---: | ---: |
| EBOOT.PBP on disk | 848,178 | 845,650 | 2,528 |
| ELF code and read-only data | 739,548 | 737,452 | 2,096 |
| Initialized data | 6,464 | 6,448 | 16 |
| Zero-initialized storage | 328,456 | 328,456 | 0 |

The cleanup removed 11 C functions. Following references from main,
including callback addresses, reached the remaining 96 player definitions.
That check can find a function with no callers. It cannot tell whether
every branch matters or whether a draw ends up hidden behind a later draw.

All four builds, clean and incremental builds, 29 desktop tests, the queue
check, artwork and status tests passed. PPSSPP played the demo through all
3,609 audio blocks and passed folder playback, error recovery and exit
during playback. Physical controls, first launch on a Memory Stick, peak
memory and battery use remain unmeasured for this change.

## Step 7 evidence

[controls_read](functions/controls.md#controls_read) reads the PSP once per
turn and remembers the last successful sample. Main gets action bits and
the current HOLD position. Pressing Square on Now Playing stops the song.
Pressing it in Files toggles pause. Neither screen decodes PSP button bits.
The [current commands](controls.md#current-player) remain fixed.

- The [desktop test](functions/controls.md#try-the-desktop-test) passed for
  held presses across transitions, failed reads, HOLD and combined buttons.
  A separate local comparison ran the old and new handlers with simulated
  playback and folder calls. All 8,192 combinations of 13 button bits
  matched across three screens, two queue states, two startup states
  and three cursor positions. The 294,912 comparisons checked exit,
  commands, screen, cursor, scrolling, redraw and the HOLD value passed on.
- PPSSPP passed folder navigation, playback, error recovery, START during
  playback and both status-display cases. The first demo run timed out
  reading the final frame through the debugger after audio release.
  Two repeats passed with 3,609 output blocks each. Ready and Finished
  matched the preceding build pixel for pixel.
- On the PSP-3000, the silent USB test acknowledged Cross, Circle and START.
  Files reported that the music folder could not open. Circle returned to
  the identical Home frame. START unloaded the player and the bridge closed.
  That navigation test used no song and did not exercise the HOLD switch.
  This launch omitted the demo. The captured [prototype Home](theme-design.md#current-visual-baseline)
  matched the default Home capture from before the startup cleanup.
- In a [separate listening test](003-playback-tests.md#listening-after-separating-the-controls)
  the listener confirmed normal sound and responsive controls on the PSP-3000.
  The piano reached Finished at 01:34 and START returned to PSPLink.
- All four builds, clean and incremental build checks and 29 desktop tests
  passed. The debug EBOOT grew from 845,650 to 846,458 bytes. The ELF's
  code and read-only data grew by 768 bytes. Initialized data and
  zero-initialized storage stayed the same size.

## Step 8 evidence

### Compare compiler settings

We kept the regular build intact and made three temporary copies of the
same sources. Each used PSP GCC 15.2.0, the normal SDK libraries and
`PSP_LARGE_MEMORY=0`. We changed only the optimization flag and added
`-fstack-usage` to get a report for each function. The temporary debug
EBOOT matched the regular EBOOT byte for byte.

| Compiler setting | EBOOT bytes on disk | Code and read-only bytes | Initialized bytes | Zero-initialized bytes |
| --- | ---: | ---: | ---: | ---: |
| Debug, `-O0` | 846,458 | 738,220 | 6,448 | 328,456 |
| Optimize for size, `-Os` | 831,570 | 724,664 | 6,432 | 328,456 |
| Optimize for speed, `-O2` | 834,786 | 727,324 | 6,432 | 328,456 |

`-Os` saved 14,888 bytes on disk. The three columns from `psp-size`
describe the linked program. They exclude allocations made while it runs.
For example, the cover page already accounts for 131,072 zero-initialized
bytes. Adding it again would count the same storage twice. The two screen
buffers occupy a separate 1,114,112 bytes of VRAM in all three builds.

The largest individual stack frame in the project's compiler reports
belonged to `decode_jpeg`. It took 2,904 bytes with `-O0`, 2,912 with
`-Os` and 2,920 with `-O2`. The file thread also needs space for its
callers and for functions inside the JPEG library. Keep its 64 KiB
stack and the audio thread's 32 KiB stack until we measure actual peaks.

### Check playback before choosing a build

PPSSPP ran the same [piano demo](../tests/fixtures/README.md), folder
test and exit-during-playback test on each EBOOT. Each demo submitted
3,609 stereo blocks at full gain, released the audio channel once and
presented 98 frames. The Ready and Finished frames matched across builds.
The Playing pictures matched with the moving progress area masked.
These checks compare output counts and pictures. They cannot establish
sample-by-sample equality or reveal every audible gap.

All three folder and exit tests passed. On the first `-Os` folder attempt,
the debugger timed out reading the first Home frame before any song
started. Repeating the test with the same EBOOT passed.

Only the regular debug volume build was listened to on the PSP-3000.
Storage is plentiful. Use the runtime results below to judge the builds.

### Runtime measurements

We tested the same short song with the normal debug settings and with
`-O2`. On the PSP-3000 the optimized build used fewer main-thread ticks
and spent less time preparing the screen. Both builds showed Playing
about 83 ms after the test sent Cross. Keep debug settings for development.
The shorter CPU work makes `-O2` worth testing over a longer session.

Each cell below is the middle of three PSP-3000 readings. The
[raw measurements](measurements/step-8-playback.csv) include all six
physical runs and six PPSSPP runs.

| What the listener experiences or the player does | Debug `-O0` | Optimized `-O2` |
| --- | ---: | ---: |
| Startup to Ready | 279.06 ms | 287.54 ms |
| Read track details and prepare the JPEG | 54.56 ms | 45.97 ms |
| Simulated Cross to first accepted audio block | 51.57 ms | 51.77 ms |
| Simulated Cross to Playing frame swap and refresh wait | 82.81 ms | 82.81 ms |
| Longest time between accepted blocks after warmup | 26.177 ms | 26.172 ms |
| Time preparing all 16 frames combined | 7.91 ms | 5.78 ms |
| Main thread counter change during playback | 42,979 ticks | 37,854 ticks |
| Audio thread counter change through decoder close | 38,821 ticks | 37,817 ticks |
| Heap in use while playing | 787,480 B | 787,480 B |
| Highest observed heap in use | 821,096 B | 821,096 B |
| Free stack reported for main, file and audio threads | 259,476 / 58,356 / 32,192 B | 259,548 / 58,236 / 32,216 B |

All twelve runs reached Finished with 462 accepted blocks. A block holds
1,152 stereo frames, about 26.12 ms at 44,100 Hz. After the first three
blocks the longest gap across all runs was 26.182 ms. This measures when
the PSP accepted samples. Audible gaps and the time between a physical
button press and sound at the speaker need separate tests.

**Where the RAM went in the baseline.** Home keeps its two pictures in main memory even
while Now Playing is visible. Each stored pixel uses two bytes. The two
pages take (512 × 512 + 512 × 256) × 2 = 786,432 bytes. That is 768 KiB
of the 787,480 bytes in use on the heap during playback. The
[visible rectangles](theme-design.md#texture-pages-and-coordinates)
contain 382,720 bytes of pixels. The other 403,712 bytes are padding.
The graphics chip uses the stored row lengths and page dimensions.
Simply cutting off the padding would make it read the wrong addresses.
The [next measurement](#home-texture-memory) checks a different layout
with the same art, visible geometry and thread stacks.

This heap count excludes the program's fixed buffers, thread stacks,
firmware allocations and VRAM. The two display buffers still reserve
1,114,112 bytes in VRAM. The current cover texture is already part of
the 328,456 bytes of zero-initialized storage in the ordinary build.

#### Measurement method and limits

- We used temporary copies built with PSP GCC 15.2.0 and the normal
  memory setting. Each ran a 12-second silent stereo MP3 at 44.1 kHz
  and 128 kb/s with the [demo JPEG](../tests/fixtures/README.md) and
  both default Home textures. We ran PPSSPP with software graphics
  first, then the PSP-3000 over PSPLink in the order O0, O2, O2, O0,
  O0, O2. The test sent one Cross on the fifteenth controller reading
  after Ready and wrote the measurements after shutdown of the workers.
  It had no system volume helper. The normal build contains no probes.
- Times use the PSP microsecond clock. `ready_us` starts in main.
  `first_us`, `ui_us` and `elapsed` start at the simulated press.
  `cover_us` includes tags and image loading. `maxgap` is in microseconds.
  `late` counts intervals over 52,245 µs. `render_us` and `render_max`
  measure total and longest frame preparation before the GPU completion
  and refresh wait. `frame_deadlines` counts preparations over 16,683 µs.
  File reads over USB and scheduling can affect these timings. Startup
  ranges overlapped, so three samples do not establish a startup winner.
- The thread counters come from `sceKernelReferThreadStatus`. PPSSPP
  returned zero counter changes, so use only the physical readings for
  this comparison. Fewer ticks on one thread do not establish total
  system CPU use or battery savings.
- The stack columns give free bytes reported after track loading,
  decoder close and the Finished frame for their respective threads.
  Heap samples use `mallinfo().uordblks` at the named stages and after
  calls to malloc, calloc, realloc and memalign. `arena` includes unused
  allocator space. `peak` is the highest observed in-use value. The
  measurements add work themselves and can miss internal allocations.
- Still open are simultaneous playback and folder changes, larger artwork,
  peak memory across the whole player, physical button timing and battery
  drain. For the battery comparison, use the same brightness, output,
  volume, clock settings and music from the Memory Stick with USB and
  external power disconnected. Run long enough to measure discharge.

### Home texture memory

Historical measurement. The player now opens [Browse](002-folder-playback.md#browse-tab) directly and no longer loads these pictures.

**Result on the PSP-3000.** The same default Home picture needs 464 KiB
of texture storage in main RAM, down from 768 KiB. The saving is 304 KiB
(39.6%). The two display buffers in VRAM, cover and font atlas are unchanged.
The normal debug ELF grew by 1,160 bytes of code and read-only data and
32 bytes of initialized data. Zero-initialized storage stayed the same.

1. Keep the installed files and the 512-pixel distance between row starts.
   At two bytes per pixel, leaving one unused row on disk saves 1 KiB.
2. Load 256 + 16 background rows
   and 128 + 64 panel rows. The background saves 240 rows. The panel saves
   another 64. The loader checks that even the unused tail exists.
3. Draw the two parts of each
   picture in order. This costs two extra texture draws for a full default
   Home repaint. The lower panel uses 62 of its 64 rows. Both pages share
   a single allocation per image. There is no file access or image copying
   in the draw path. An unchanged screen still needs no redraw.

| PSP-3000, debug build | Heap after loading, before → after | Median Home draw, before → after |
| --- | ---: | ---: |
| Default, background and panel | 787,480 → 476,184 B | 4.162 → 4.130 ms |
| Temporal, background only | 525,320 → 279,560 B | 2.942 → 2.922 ms |

**How to read the [samples](measurements/step-8-home.csv).** Each column
comes from one silent launch of a temporary `-O0` build. We ran PPSSPP
software graphics first, then the same workloads over PSPLink. We sampled
`mallinfo().uordblks` before and after `initThemeState` and after cleanup.
Every launch returned to 1,016 bytes in use. A loaded value of 1 means
success. A layers code of 1 means both pictures loaded and 2 means only
the background loaded. The load time includes file access over the test
setup and cannot predict Memory Stick speed.

Only the test builds forced 120 Home redraws. The PSP microsecond clock
started immediately before `framebuffer_begin_frame` and stopped after
the graphics chip finished, before swapping buffers or waiting for the LCD.
The table uses frames 11 through 120. This includes CPU work and the wait
for the GPU. The small timing difference in one run per layout does not
establish a speedup. PPSSPP's default median rose from 93 to 115 µs.
Battery life and CPU-only time remain unmeasured here.

**Regression evidence.** All seven before and after PPSSPP pairs matched
pixel for pixel. We used the default theme, Temporal, no theme, just the
default background, each default file shortened by one byte in separate
runs and a generated pattern.
A short panel looked like the background alone. A short background gave
the white fallback. Both installed themes also matched their original
PPSSPP captures on the PSP-3000 at launch and after entering Files and
returning. START unloaded each player. The hardware checks were silent.

The clean build, 29 desktop tests and PPSSPP demo, exit and folder tests
passed. Two folder runs timed out on debugger memory reads at different
screens before the same checks passed on retry.
