# YAPMP technical architecture

## Selective redesign

Preserve the Docker build, editor integration, PPSSPP reload workflow,
PSPLink hardware loop, and useful native C helpers. Use revision `8ae3a3d` as
the CPU renderer reference for
behavior and measurements. Keep one active rendering path in the player.
Use the [MVP alignment tracker](004-mvp-alignment.md) to distinguish
current implementation, measured results and remaining design goals.

The [prototype review](prototype-review.md) records the dependency checks,
build results, and removal candidates. See the [project checklist](../TODO.md)
for the order of work.

## Choosing a decoder

Use the PSP hardware first. Test the result with a recording that exposes
the feature, such as two different sounds in the left and right channels.
If hardware cannot reproduce that feature, try a dedicated software codec,
then the shared FFmpeg module. Keep an Unsupported label for known layouts
with no usable route. A temporary file read error is a separate problem.

For example, [mono HE-AAC v1](aac-playback.md#mono-he-aac-v1) works on the
Media Engine. The same hardware loses the stereo information in v2.
Each of [HE-AAC v2](he-aac-stereo.md) and [AAC Main](aac-main.md) gets its own decoder, heap and 64 KiB
stack for the duration of the song. Keep the shared audio worker at
32 KiB. Check that each new codec releases its private resources before
the next format starts.

## Where to find loadable modules

When you press Play on a FLAC song, the player opens `codecs/flac.prx`
beside the executable. A PRX is a separate PSP program that can lend a
function to the player. The decoder stays available for the next FLAC song.
Switch to MP3 and the player can return the FLAC code and its heap to the
system. If the file is missing, that FLAC selection fails and you can
still choose an MP3.

Find the source by what the listener is doing.

| What you see or hear | Source | Files the PSP opens |
| --- | --- | --- |
| A song starts | [Audio decoders](../src/modules/codecs/) | For example, `flac.prx` or `aac.prx` |
| A folder cover appears | [Image conversion](../src/modules/graphics/artwork.c) | `artwork.prx` when the file worker needs to prepare a cover |
| The volume bar moves | [Volume reader](../src/modules/system/volume_reader.c) and [adapter](../src/modules/system/volume.c) | `volume-reader.prx` and, on a card launch, `volume.prx` |
| HOLD protects the switch | [POWER guard](../src/modules/system/power_guard.c) and [adapter](../src/modules/system/guard.c) | `power-guard.prx` and, on a card launch, `guard.prx` |
| The PSP prepares to play WMA | [Firmware loader](../src/modules/system/wml.c) and [audio startup](../src/modules/system/wma_helper.c) | The card uses `wml.prx` and `wmb.prx`. PSPLink loads the same helper from `wma/helper.prx`. |

For example, the [build](../makefile) compiles `src/modules/graphics/artwork.c`
into `tmp/codecs/artwork.o`. It links that object with the image libraries
and [shared module entry points](../src/modules/exports.exp) to produce
`tmp/codecs/artwork.prx`. The release receives an identical copy under
`release/codecs/`. This keeps existing installations and PSPLink launches
on the same relative path. The build skips the entire `src/modules/` tree
when gathering the main player's objects, so installing a decoder adds
no permanent copy of it to the main executable.

The SDK can generate `name.c` beside `name.exp`. A list called
`volume.exp` beside the handwritten `volume.c` would overwrite the
adapter. Use [volume_exports.exp](../src/modules/system/volume_exports.exp)
and generate both sides of the call in `tmp/volume/`. The
[clean build check](../tests/check-build.py) compares every module source
before and after compilation. The separate [WMA test screen](wma-probe.md#draw_song)
stays in tests and uses the same firmware calls as the player.

### Checks for the source move

- The clean SDK build preserved the module sources, both dictionaries and
  Classic assets. The 15 installed PRXs, EBOOT and five development binaries
  matched their previous bytes. The WMA comparison program also linked.
- The [ATRAC1 comparison](minidisc.md) checked 5,193,728 samples within one
  rounding unit and rejected an invalid width.
- PPSSPP played FLAC and WAV at both rates and MP3 at 44.1 kHz. Removing
  FLAC in an isolated test still allowed WAV and MP3 playback. The emulator
  rejected native 48 kHz MP3. The shared FFmpeg test switched between three
  decoders and released the module before MP3. The artwork test kept audio
  playing during conversion.
- All six [indicator readings](003-device-status.md#emulator-and-hardware-checks)
  matched their reference images. The [demo](003-playback-tests.md#checkalbum)
  returned to the empty player and the separate SELECT check released audio.
- On PSPLink, the PSP-3000 generated the cover and paused a silent MP3 at
  00:03. Two runs with screenshots stalled in `SceMediaEngineRpcWait`,
  once during opening and once after resuming. The same pause and resume
  sequence with no captures until after playback reached the empty player.
  These observations do not establish the cause of the stalls.
- In a separate run the PSP loaded the volume reader, switch guard, ASF
  reader and WMA helper. The Spanish player showed Kaizin, its cover and
  volume 26. A fresh standalone launch remains pending. The installed
  player and wake experiment were left in place.
- During the listener's turn an accidental sleep interrupted the test.
  PSPLink still answered after wake and listed two breakpoint exceptions
  at `0x08CBC600`. This does not identify the cause. After a PSPLink
  reset the same build launched again. The listener confirmed playback,
  pause and resume, the Kaizin cover and the volume bar.

## Hardware target

Target all PSP models for the [first release](first-release.md). Use the
PSP-1000 as the baseline for one shared implementation. All first-release
features must work without depending on extra memory in later models.

Budget for the busiest playback scenario, including MP3 buffers, the library,
album artwork, theme assets, and display buffers in use at the same time.
Measure peak usage during track changes while browsing.

## Memory management

Prioritize responsive playback, RAM, VRAM and battery life. Storage on the
Memory Stick is a separate concern. For example, a prepared texture can
take more space on disk and still save work at startup. Measure how much
memory it occupies after loading and how quickly the screen becomes usable.
Keep the simpler implementation when measurements show no useful benefit.

Use hybrid allocation. Reserve and reuse buffers for recurring work.
Allow bounded dynamic allocations during initialization and occasional
operations such as opening a track. Keep routine rendering and steady
audio playback free of heap allocations and frees.

| Resource | Allocation and lifetime |
| --- | --- |
| Audio input and PCM output | Preallocate buffers and reuse them for each refill. |
| Framebuffers and GPU command lists | Reserve fixed space during graphics initialization. |
| Theme textures | Allocate when loading the active theme at startup. |
| Current cover | Reuse the artwork slot once the GPU finishes reading it. |
| Library pages | Refill fixed-size buffers as the user scrolls. |
| Scanning and image decoding | Give the worker bounded, reusable scratch space. |

Track main RAM and VRAM separately. Measure peak usage during concurrent
playback, browsing, and cover changes before setting final buffer sizes.
If a cover exceeds the available workspace, keep playing with the theme
placeholder.

## Native PSP capabilities

For each subsystem, first look for a native PSP API and opportunities to
use dedicated hardware. Verify the benefit on the device by measuring CPU
time, memory, responsiveness, and battery use. Keep the PSP-1000 baseline
in mind when deciding whether to use a model-specific capability.

## Application state

Keep one [global AppState](functions/startup.md#shared-application-state)
for values that multiple UI modules use. Give each field an explicit writer.
On the main thread, read fields directly and pass a pointer when a function
needs to fill a record. Avoid copying application state between screens.

| Value | Who writes it | Who uses it |
| --- | --- | --- |
| `app_state.active_screen` | Main and the active screen's input handler | Input routing and rendering |
| `app_state.queue.position` and `.count` | Folder queue | Main, Files and Now Playing |
| `app_state.track` | Queue sets fallback labels. Main applies accepted file results. | Now Playing |
| `app_state.playback` and `.elapsed` | Main after input and automatic advance | Main compares the last sample. All screens read status. Files and Now Playing read the clock. |

The [exit bookmark](003-now-playing.md#session_save) keeps the song path
and whole seconds in `store/session.ini`. Main holds a 1,280-byte name
buffer for the life of the player. Each startup lookup borrows 1,312 bytes
of stack for a line, so even the longest path fits with its key. Rewinding
one open file lets either key come first. Only normal shutdown saves the
bookmark. A scan reuses the existing folder lists. The
[MP3 adapter](mp3-module.md) reads packet headers in its 16 KiB buffer only on a saved start.

Keep the browser cursor independent of the selected song. The browser and
queue share a published folder until the browser leaves it. The worker
can overwrite only the unselected buffer. Cover pixels, theme pages,
decoder handles and audio buffers stay with their owners. The cover field
borrows one texture region. The main loop samples the audio API and uses the same
status and elapsed second for change detection and drawing. These fields
describe the last UI sample. The audio worker owns live progress.

Global storage gives no synchronization guarantee. Only the main thread
accesses this record. When adding workers, use bounded handoffs across
thread boundaries and let the main thread apply results in place. Avoid a
second copy of the whole state or a message per UI field.

## Interface language

Main owns [one table of labels](functions/language.md). Each field keeps
the same address when the words change. A tab can keep a pointer to
`ui.settings` and see either Settings or Ajustes at draw time. Folder
requests return error codes so the worker never reads a changing label.
Read the selected UTF-8 dictionary on startup or a confirmed language
change. Convert Spanish accents to the existing font once. The render
loop needs neither a filesystem lookup nor another texture.

## Threading

Start with three application roles and retain the existing exit callback
thread. The following priorities are initial tuning suggestions. The
[PSPSDK thread manager](https://pspdev.github.io/pspsdk/pspthreadman_8h_source.html)
gives smaller numbers higher priority.

| Thread | Priority | Work and waiting behavior |
| --- | --- | --- |
| Exit callback | 17 (existing) | Sleep until a system callback arrives. Coordinate shutdown with the main thread. |
| Audio | 24 in the current build | Read the song and submit decoded audio. Wait for output capacity or a playback command. |
| Main | 32 | Process controls and playback events, update the UI, and submit GPU commands. Wait between updates. |
| Worker | 48 | Process short batches of directory, metadata, and cover art requests. Sleep when the queue is empty. |

The [playback handoff](playback-review.md#starting-a-track) has one
active track and one replaceable request. While the old channel drains,
the UI keeps the latest path. The kernel copies the path onto the next
worker's stack at startup. Pause removes permission to continue. Resume
restores it and Stop wakes a paused worker. The worker signals completion
after cleanup and publishes elapsed seconds through one atomic integer.

The UI checks the event once per frame while a worker exists. It collects
the old thread before starting a replacement. No interactive command waits
for a thread to exit. Only shutdown waits, for up to 500 ms. A firmware
stall can delay a replacement until the old worker exits.

The [file worker](005-file-worker.md) accepts one waiting scan and one
waiting track behind a single active job. The worker builds the playable
order during enumeration and sorts up to 128 rows. Main can retain that
order with one pointer. Neither worker writes application state.

Main releases the previous thumbnail after the synchronized GE frame.
The worker can then reuse the existing RGB565 page. While work is pending,
the new selection has filename labels and no borrowed artwork. Newer
requests invalidate old results before publication. Cancellation takes
effect between directory reads or after a running decoder call returns.

Pass future work and results through bounded queues. Keep the audio path
independent of the worker and avoid holding shared locks during file reads
or image decoding. Cancel stale artwork requests when the selection changes.

Measure unused stack space, audio buffer underruns, input response, and
worker progress during playback and scanning. Adjust priorities and stack
sizes on hardware. Add a thread only if a measured delay warrants it.

## Audio playback

The [decoder interface](../src/audio/decoder.h) opens one track, lends
interleaved stereo samples to the audio worker and closes the stream.
All three [format paths](007-formats.md) use this interface. The worker
keeps its original mp3_ entry points so the queue has one owner.

1. Stream the selected file into a bounded input buffer.
2. Use native `sceMp3` for MP3, libFLAC on the CPU for FLAC or direct PCM reads for WAV.
3. Pass the returned pointer and stereo frame count directly to
   [native audio output](../src/audio/audio_output.h). Drain the channel
   before closing the decoder.

The [worker](playback-review.md#audio_thread) owns an open song and calls
the decoder. Main can unload a closed module once the last worker is gone.
The UI requests playback
through `mp3_play` and never touches the codec handle or borrowed samples.
Firmware initialization failure follows the existing playback error path.

Keep additional software decoders out of the main executable. Use the
[FLAC module](007-formats.md#what-stays-in-ram-during-an-mp3) as the
first example of the [shared interface](../src/audio/codec.h). Read tags
and rates without loading executable code. Load only a known module from
the application directory when playback needs it. Reuse it across songs
of the same format and release it before switching to another decoder.
Check the module and heap budget for each new format on the PSP-1000
baseline. A single module can use more RAM while active than the same
decoder linked into the player.

The player owns playback state, position, and track order across all tabs.
Keep MP3 handles and stream refill logic inside the decoder. Report end of
track separately from a decoding error so the player can follow the
[Normal playback rules](first-release.md#playback-order).

Test playback, seeking, and paused resume with constant and variable bit
rate MP3s. Check for audio gaps while loading artwork and browsing folders.

## Library cache

Keep a [versioned binary index](library-format.md) at `cache/library.dat`
in the application folder. The [startup refresh](library-refresh.md)
loads bounded album and playlist names and checks them on the file worker.
Keep the previous list available until a complete replacement succeeds.
Read songs and tags on demand. Store cover textures separately. The desktop
inspector exports JSON. Paging and manual refresh remain future work.

## Album artwork cache

Theme authors prepare textures on a computer. For music, let listeners
copy ordinary MP3s and covers directly to the PSP.

### Discovery and refresh

#### Large folder covers

The worker [decodes smaller JPEG rows](006-artwork.md#large-folder-jpegs)
after the startup folder walk, using the final album order. A temporary 128 KiB scratch
page keeps the current album's texture intact until the walk finishes. It opens album files for reading only. The album directory and its
parents must stay free of generated textures, hidden files, temporary
writes and cache indexes. Keep the artwork cache entirely under
`cache/artwork/` in the application folder. If that location is unavailable,
a conversion can still update the currently selected album in RAM.

The [current reader](006-artwork.md#when-do-we-decode-again) checks the
cache on song selection. The worker loads `codecs/artwork.prx` only for
a miss found by the startup walk with a source to try and enough free
memory. Choosing a song alone cannot start the reader. A manual refresh
remains future work.

#### Discovery and embedded artwork

- Follow the [folder-first lookup order](first-release.md#album-artwork)
  before processing embedded images. With a usable folder cover, store one
  artwork reference on the album. Read song metadata as usual but skip ID3
  picture payloads. Never extract, decode, compare, or cache them.
- Otherwise use the [full MP3 path](006-artwork.md#embedded-mp3-front-covers) as the cache key for its embedded front cover.
  Identical pictures in two MP3s may occupy two entries. No content hashing
  or deduplication pass is needed.
- Have the worker check source dimensions and estimated peak memory before
  decoding. Downsample within the PSP-1000 budget where possible. Skip
  oversized or malformed inputs safely and continue to the next source.
- Use [libpng and libjpeg scanlines](006-artwork.md) for the current
  folder thumbnail. The [PSPSDK JPEG API](https://pspdev.github.io/pspsdk/pspjpeg_8h.html)
  restricts sampling formats. The [PSP-3000 trial](004-mvp-alignment.md#step-6-evidence)
  found a further failure on a baseline JPEG accepted by the emulator.
- On refresh, check the source path, size, modification time, and texture
  format version. Reuse unchanged entries, rebuild changed entries, and
  reclaim unused files after the updated library index is saved. Recheck
  folder precedence when a folder cover is added or removed.

### Storage and playback

- Keep disposable textures in `cache/artwork/` under
  the application folder. The current 256 × 256 RGB565 page takes 128 KiB
  in RAM. Only the first 168 rows and a header go to disk. Store only
  references in the future library index.
- Keep the current texture in memory while its source stays the same.
  Otherwise, show the theme placeholder until the worker reads and validates
  the cached texture. Only display results for the current request.
- Rebuild missing or corrupt entries on demand, including songs opened
  directly from Files before scanning. Avoid duplicate requests for the
  same cover. Keep file access and decoding off the audio and rendering threads.
- Set the disk cache limit at compile time, initially 64 MiB. Keep it out
  of Settings and INI files. Today 769 [folder or song entries](006-artwork.md#what-stays-on-the-card)
  fit with room for a temporary write, counting file contents.
- When discovery fills the cache, keep indexing tracks and defer additional
  conversions until requested. On a playback miss, evict the least recently
  used entries as needed. Refresh scans must not evict recently played covers
  just to fill the cache with unplayed ones.
- Write each entry to a temporary file and publish it only after a successful
  write. If storage is full or read-only, use the prepared image in memory
  for this session where possible. Playback must continue.

Keep libpng, zlib and libjpeg in the artwork module. libGU stays in the player.

## GPU rendering

Use the PSP Graphics Engine through `libGU` for the full interface. The goal
is to leave CPU time available for audio, input, and library operations.

- Have the GPU draw backgrounds, selection bars, gradients, icons, album
  covers, text from cached glyphs, progress bars, and translucent menus.
- Have the CPU update application state, calculate layout, and submit drawing
  commands. Keep pixel conversion, image decoding, and glyph preparation
  outside the drawing loop. Avoid CPU pixel loops and full-frame copies.
- Use fixed-size texture atlases for small [theme elements](theme-design.md).
  Group draws that use the same texture where layer order permits. Reserve
  space for display buffers before choosing atlas dimensions and page count.
- Budget GPU memory independently of the disk cache. Give the current album
  cover a reusable texture slot so a track change leaves the UI atlases intact.
- Submit a frame when the visible state changes. For example, while a song
  plays unattended, redraw when the displayed time or progress bar changes.
  Keep playback and input processing independent of frame submission.

The [current implementation](functions/framebuffer.md) uses two RGB565
buffers, a reusable command list, a glyph atlas and separately owned image
pages. Two RGBA4444 [Classic icon pages](theme-design.md#classic-icons) occupy the
last 32 columns of the framebuffers. Two shared RGB565 texture pages
(512 × 256 and 512 × 64) follow the framebuffers. [Tab files](theme-design.md#one-file-per-vram-page)
use 469 KiB of main RAM and the ten theme colors use 40 bytes.
Selectable icons have [independent
artwork](theme-design.md#selectable-icons) for each state. After the initial clear, keep all
draws and clears inside the visible 480 columns. A change to stride,
format or buffer count needs a new check of the icon addresses.
The [coordinate table](theme-design.md#texture-pages-and-coordinates)
documents how the GE selects a rectangle from a page. The [main loop](003-now-playing.md#main)
combines visible changes into one redraw request. Every screen repaints
the whole visible area before presenting. The old front buffer may keep
an earlier screen until it becomes the next drawing target. Idle updates
still process input and wait for vertical blank without a GE list.

The renderer [reuses background VRAM across tabs](theme-design.md#reuse-background-vram-across-tabs).
The first draw on a new tab queues transfers before sampling. Later
draws reuse those pages. Adding a tab costs main RAM for its independent
artwork. The GPU memory budget stays fixed if the layout fits both pages.

## Validation

- Use PPSSPP for quick checks against the PSP-1000 target.
- Use the available PSP-3000 with PSPLink for physical playback, controls,
  responsiveness, and battery tests.
- Compare CPU time per frame and memory use on the same sample screen with
  both renderers. Test rapid scrolling and track changes during playback for
  input lag and audio gaps. Measure idle redraws and battery use separately.
- Record the model and test environment with each result. Keep physical
  PSP-1000 compatibility unverified until tested on that hardware.

## Later releases

Consider model-specific enhancements when a new feature can benefit from
additional resources. Keep the baseline playback experience available.
