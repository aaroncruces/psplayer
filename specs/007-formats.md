# Comparing MP3, FLAC, WAV, WMA, AAC and ATRAC

Open **Kaizin Formats** in Browse. Pick a folder, then choose the same
track number in each folder. The highlighted row should show the speed
and format before you play. Press R to check the credits, duration and
cover. FLAC and ATRAC1 show a chip with an exclamation point as a warning
about possible extra battery use. It identifies CPU decoding even while
paused. The player does not measure battery drain or processor load.

## What the numbers mean

At 48 kHz the speakers need 48,000 pairs of left and right samples every
second. A pair of 16-bit values takes four bytes. At this rate one second
of WAV audio occupies 192,000 bytes before headers. A 320 kbps MP3 uses
about 40,000 bytes per second. FLAC storage depends on the material.

| Input for this comparison | How the player gets pairs | Pairs in a regular submission |
| --- | --- | ---: |
| Stereo MP3 at 320 kbps | Native PSP MP3 decoder | 1,152 |
| Stereo signed 16-bit PCM in RIFF/WAVE | Direct file read | 1,024 |
| Native stereo FLAC with 16 bits per channel | CPU through libFLAC | 1,024 |

The comparison runs at 44,100 and 48,000 Hz. The PCM reader accepts FLAC frames
up to 4,608 pairs. Other channel layouts, depths, rates, compressed WAV
and extensible WAV are outside this comparison. The MP3 decoder still
accepts its existing formats. The new path adds two 4 KiB output banks.
Only the loaded FLAC module holds an 18 KiB frame plus libFLAC's workspace.
These figures exclude library code, internal allocations and file buffers.

## MiniDisc ATRAC1

Row 5 of **Kaizin Formats → ATRAC** is an [original MiniDisc recording](minidisc.md)
encoded from the same local WAV as rows 1 and 2. AT1 has a chip beside
the rate in both views because its decoder runs on the CPU. Separate
selected and normal images use the existing atlas space.

## ATRAC3 and ATRAC3plus

Compare **Kaizin Formats → ATRAC** rows 1 and 2 for OMA, then 3 and 4
for RIFF .at3. The [decoder walkthrough](atrac-playback.md) explains why
AT3 submits 1,024 pairs per call and AT3+ submits 2,048 at the same
44,100 Hz. User testing and automated results are recorded there.

## AAC in M4A and ADTS

The [standalone .aac reader](aac-playback.md#standalone-aac-with-adts-headers)
uses the same decoder. In **AAC ADTS** the sizes travel with the packets.
In **AAC M4A** the player follows a separate size table.

Choose **Kaizin Formats → AAC M4A**. The two songs have different rates.
Look for AAC beside 44.1k or 48k, with no CPU warning. The application
reads the song table and the hardware handles the compressed audio.
Follow the [file layout and decoder calls](aac-playback.md) for the
exact supported subset and the [two-rate test](003-playback-tests.md#aac-in-browse).

## WMA feasibility

[WMA playback](wma-playback.md) now uses the ordinary folder queue,
buttons and Now Playing screen. On firmware 6.61 the PSPLink volume
launcher prepares two services. The [standalone ARK build](wma-startup.md)
starts them on demand. Choosing a WMA then loads the decoder.
Check an unprotected Standard v2 file with one 16-bit stereo stream.
Each submission carries 1,024 pairs. A system without the services can
still list these files and play the other formats.

### Native route

Sony lists [unprotected WMA](https://manuals.playstation.net/document/en/psp/current/music/filetypes.html)
and documents [activation](https://manuals.playstation.net/document/en/psp/current/settings/wma.html)
for the system player. Homebrew has its own startup path. Our SDK includes
[sceAudiocodec](https://github.com/pspdev/pspsdk/blob/master/src/audio/pspaudiocodec.h)
but supplies neither a WMA constant nor an ASF parser library.

Think of ASF as the file layout around the song. The parser finds the
compressed audio packets and timing information. The decoder turns those
packets into the left and right samples the player sends to the speakers.
[LightMP3's WMA player](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/players/wmaplayerME.c#L158-L207)
uses Sony's ASF parser and passes codec number `0x1005` to the PSP. Its
format tag `0x0161` makes WMA Standard v2 the first candidate. Leave
Pro, Lossless, Voice and protected files outside this experiment.

LightMP3's [startup code](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/players/player.c#L125-L147)
loads `flash0:/kd/libasfparser.prx` and uses a separate [kernel helper](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/cooleyesBridge/src/main.c#L55-L76)
to start the Media Engine. That helper varies by firmware. Whether our
player can do this in user mode alone remains open.

### First test and fallback

The [isolated PSPLink test and function review](wma-probe.md) confirmed
that Sony’s ASF parser and Media Engine decoded short WMA v2 stereo tones
at 44.1 and 48 kHz on firmware 6.61. The kernel helper requested mode 3
on its own startup thread. The ordinary program could read only its
result. The PSP reported 43,232 bytes for the decoder’s workspace. This
excludes the parser, output buffers and module code.

PPSSPP lacks the installed Sony parser. Its [codec memory check](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceAudiocodec.cpp#L784-L789)
also has a special case for WMA. The emulator verified cleanup on missing
input. Actual sound samples were checked on hardware. See [standalone checks](wma-startup.md#how-we-checked-it) for the
card installation and the separate listener report. The [album experiment](wma-probe.md#private-album-test)
checks sustained playback from the Memory Stick with a known packet
count per file. It has its own controls and leaves Browse unchanged.
The [direct output test](wma-probe.md#why-alternate-two-buffers)
alternates two aligned 16 KiB destinations. An empty decode leaves
the same destination free. Only successful nonempty submissions allow
the next decode to use the previous row. The [integrated reader](wma-playback.md#wma_read) now follows
that same rule inside the regular audio worker.

If the firmware route proves unreliable, evaluate [Rockbox's ASF reader
and WMA player](https://github.com/Rockbox/rockbox/blob/master/lib/rbcodec/codecs/wma.c)
in an on-demand `codecs/wma.prx`. Its fixed-point [libwma](https://github.com/Rockbox/rockbox/blob/master/lib/rbcodec/codecs/libwma/wmadec.h)
supports v1 and v2 and derives from FFmpeg. It can avoid linking the FFmpeg
libraries while still using code from that project. Check the port's
licensing, playback continuity, CPU and memory costs before adopting it.

## What stays in RAM during an MP3

Start PSPlayer, browse a FLAC album and play only MP3s. The two 4 KiB
PCM output banks remain in the player. The FLAC decoder, its 18 KiB
frame and libogg stay on disk. The first FLAC song loads a user module
from `codecs/flac.prx` beside the executable. Install only the matching
module from a trusted build. Like the player, it runs executable code.
If it is missing, Browse still recognizes FLAC and that song reports
Cannot play. Selecting MP3 or WAV still works.

```mermaid
flowchart TD
    A[Browse or play an MP3] -->|Select FLAC| B[Load and start flac.prx]
    B -->|Version matches| C[Open song]
    B -->|Missing or incompatible| D[Stay on selected row with error]
    C -->|Pause and resume| C
    C -->|End or skip| E[Drain output and close song]
    E -->|Next FLAC| C
    E -->|WAV or MP3| F[Stop module and unload code]
    E -->|No next song| F
    C -->|Stop or shutdown| G[Drain output and close song]
    G --> F
```

Follow [load_flac](playback-review.md#load_flac) and [module_start](playback-review.md#module_start).
The player lends a slot for the decoder's function address. Open takes a
path and a whole-second bookmark. Read fills a block in player memory.
[Close](playback-review.md#pcm_close) releases the song. If the next
worker needs that same decoder it reuses the code. If there is no next
worker, [main](playback-review.md#mp3_update) releases the module on
the next poll. After a shutdown timeout the old worker still owns it.

### Reserved RAM and occupied RAM

The PSP C runtime asks for its heap when it first needs space for
`malloc`. Its default in our SDK is the largest free block minus 512 KiB.
PSPLink counts the whole reservation even if the program has used only
a fraction of it. With a 20 MiB block available, our earlier FLAC build
reserved 18 MiB for the player. The current player uses
`PSP_HEAP_SIZE_KB(4096)` to reserve 4 MiB. The PSP can use the rest for
stacks and independently loaded modules. The artwork reader reserves
12 MiB only during conversion and gives it back before the cache write.

| Regular build | Loadable code and data including zero-initialized storage |
| --- | ---: |
| Player before either separation | 1,330,148 bytes |
| Player after moving FLAC alone | 1,103,076 bytes |
| Player with both readers separate | 536,868 bytes |
| FLAC module including its frame | 403,056 bytes |
| Temporary JPEG and PNG module | 726,228 bytes |

These are sums of ELF LOAD memory sizes. Separating the picture reader
saves 566,208 bytes in the resident player. Each module includes its own
C runtime. FLAC can also reserve a private 512 KiB heap. Both readers can
be present when a FLAC starts in an uncached album. The [artwork
walkthrough](006-artwork.md#what-stays-in-memory) follows the unloading
step. These image sizes exclude heap reservations, alignment gaps, thread
stacks and firmware allocations. They do not measure peak heap use, CPU
time or battery life.

### Why use a heap at all?

The [theme reader](functions/framebuffer.md#read_atlas) loads the Classic
backgrounds into 64-byte-aligned memory. Browse keeps 152 KiB and Now
Playing keeps 256 + 61 KiB. All 469 KiB must survive the return from
the loading function. A local array on its stack would no longer belong
to it on return. Icon upload buffers can be freed immediately after the
graphics chip finishes copying them.

The file worker has a 64 KiB stack. Some [progressive JPEGs](006-artwork.md#large-folder-jpegs)
need several MiB of temporary library storage while decoding. The final
128 KiB cover is a separate fixed array. Likewise, the 32 KiB audio
stack holds function calls and local variables. The two output banks
are fixed arrays in the player and the decoded frame is a fixed array
inside the FLAC module. None of those three arrays requires malloc.

## Trace a song through the code

1. [scan_folder](005-file-worker.md#scan_folder) reads each candidate
   on the file worker. The [header probe](playback-review.md#audio_probe)
   checks the speed before drawing. A readable extension can still have a
   broken header. The player keeps its format badge and omits the speed.
   Two 16-bit fields replace the old 32-bit directory flag. Each row still
   takes 260 bytes on the PSP.
2. [song_badges](003-now-playing.md#song_badges) uses the rate and file type
   to choose [Classic pictures](theme-design.md#song-rows-in-browse). The desktop
   [packer](functions/asset-tools.md#prepare) creates the sheet. The PSP
   [uploads it](functions/framebuffer.md#load_theme) once at startup. Scrolling
   changes the choice of drawing without another read.
3. Selecting a track starts [two independent reads](003-now-playing.md#track_info_load).
   The file worker reads MP3 ID3, FLAC Vorbis comments or WAV LIST/INFO
   and the folder cover. A missing title falls back to the filename.
   [decoder_open](playback-review.md#decoder_open) runs on the audio worker
   and directs WAV and FLAC to [pcm_open](playback-review.md#pcm_open).
4. Try a five-second bookmark at 48 kHz. The first wanted pair is number
   240,000 counting from zero. A WAV seek starts 960,000 bytes into the
   data section. A FLAC seek can return part of a frame immediately.
   [flac_read](playback-review.md#flac_read) consumes those pairs before
   asking for another frame. Skipping them would cut off music on resume.
5. [Output](playback-review.md#audio_output_write) keeps full player gain
   and lets the system volume buttons control loudness. Stop and end of
   track both drain the channel before [cleanup](playback-review.md#pcm_close).
   A WAV that ends before its declared length fails instead of playing
   bytes left over from a previous read.

## Technical checks

The on-demand build passed the disposable clean build and copied the
same decoder to both output folders. In PPSSPP, Browse loaded no FLAC
code. Two FLAC songs shared one module. The first WAV unloaded it before
reserving output. A separate test ran five FLAC play, stop and unload
cycles. Without the module both FLAC rows failed and WAV and 44.1 kHz
MP3 still played. Bookmark restoration passed. The emulator reported
some buffer underruns during the format test, so these checks establish
sample delivery and module lifetime, not uninterrupted listening.

**PSP-3000 listening check.** The listener confirmed the on-demand
build worked in the FLAC → FLAC → MP3 → FLAC test with the volume
reader. SELECT unloaded the player and codec. The listening run did
not measure peak heap use or check a standalone Memory Stick install.

The local [conversion recipe](../tests/fixtures/README.md#private-format-comparison)
produced 84 files from the 14 MP3s on the owner's Memory Stick. Each
folder uses the same cover. Re-encoding an MP3 cannot restore details
lost in compression. These versions test the player and its readers.

- FFmpeg decoded each complete file. The host build of the player's
  tag reader agreed with FFprobe on all 84 titles, artists, albums and
  sample rates and on the 56 WAV and FLAC whole-second durations.
- A host harness compared the stereo output of the actual C readers
  for all 28 WAV and FLAC pairs. The samples matched from the beginning
  and from a five-second seek. Both rejected invalid headers.
  Additional host checks covered an odd-sized WAV section, final blocks of
  1, 16, 17 and 18 pairs, truncated sound and rejection of mono, 24-bit
  and 32 kHz FLAC inputs.
- [The PPSSPP test](003-playback-tests.md#checkformats) inspected channel
  reservations, submitted samples, full gain and the new texture after
  changing tabs. It ran with 440 Hz tones and with track 2, Kaikai Kitan.

| PPSSPP output | 44.1 kHz | 48 kHz |
| --- | --- | --- |
| MP3 | Audio | Emulator rejected sceMp3Init with SCE_MP3_ERROR_BAD_SAMPLE_RATE |
| FLAC | Audio | Audio |
| WAV | Audio | Audio |

The emulator recognized 320 kbps and 48 kHz before rejecting MP3.
The [earlier real PSP check](003-playback-tests.md#decoder-retest-on-psp-3000)
used different test material. Keep a separate verdict for this album.

## PSP-3000 listening check

All six folders reached `ms0:/PSP/MUSIC/Kaizin Formats/`. File sizes
matched all 84 songs and six covers. The 14 original 44.1 kHz MP3s were
already 320 kbps and the test copies matched byte for byte.

The first listening run exposed intermittent MP3 failures and rapid skips.
See [the investigation and follow-up](003-playback-tests.md#early-mp3-ends).
The listener reported that playback worked after the fix. They found the
original labels too large and asked to pause the current song from Browse.

## Compact labels and Browse playback

The [Classic layout](theme-design.md#song-rows-in-browse) now uses 56 × 10
pixels for all three symbols together, down from 88 × 16. The saved 32
columns let Browse show four more filename bytes. The chip alone carries
the warning. Normal and selected drawings are still independent.

Try [Cross on the playing song](002-folder-playback.md#can_toggle_selected).
The hint should change to Resume and the clock should stay still. Cross
again should continue the song. A file with the same name in another
folder should start that version. The host test checks both filenames
and folder paths. PPSSPP checks the hint, output and channel lifetime.

**Personal check on the PSP-3000.** The listener approved the build with
compact labels and Browse pause/resume. PSPLink confirmed the player had
unloaded after the test. The listener gave an overall verdict without
reporting individual seek times or a separate rating for each format.
