# Comparing MP3, FLAC, WAV, WMA, AAC, Opus, Vorbis and ATRAC

Use the [decoder compatibility table](decoder-compatibility.md) to look up
a profile, channel count, sample rate, bit depth or tested bitrate.

[AAC Main with prediction](aac-main.md) uses a private FAAD2 module for mono and stereo M4A, audio MP4 and ADTS recordings. AAC-LC and HE v1 stay on the Media Engine.
[Long-window AAC-SSR](aac-ssr.md) uses a separate FAAD2 build. Its 512 KiB
heap and worker are reserved only while its own PRX is loaded.

For the mixed album, open [Format Battery](format-battery.md). Known unsupported songs stay visible. The player skips them once their badges are ready.

For the older comparison, open **Kaizin Formats** in Browse. Pick a folder, then choose the same
track number in each folder. The highlighted row should show the speed
and format before you play. Press R to check the credits, duration and
cover. Opus, Vorbis, FLAC and ATRAC1 show a chip with an exclamation point as a warning
about possible extra battery use. It identifies CPU decoding even while
paused. The player does not measure battery drain or processor load.

## Ogg Vorbis

[Follow one song](vorbis-playback.md) from the 58-byte identification
page to a speaker bank. The reader supports single-stream stereo Vorbis
at both rates. Ogg is a container, so the player checks its contents
before showing a format badge.

## Opus

[Compare six songs](opus-playback.md) in Ogg, Matroska and WebM.
Kotonoha shows 44.1k because the encoder recorded that source rate.
The decoder still sends 48,000 pairs per second to the PSP. A .ogg file can say OPUS or VORBIS.

## Sample rate coverage

The rate badge describes the source rate stored in the file. Seeing a codec
name alone does not guarantee that every file with that name can play.

| Current reader | Rates in kHz | Limits and checks |
| --- | --- | --- |
| MPEG-1 Layer III | 44.1 and 48 tested on PSP | The header reader also recognizes 32. No 32k drawing or confirmed listening result. |
| [WAV](#wav-recordings) | 44.1 and 48 | Direct 16-bit or packed 24-bit integer PCM. [FFmpeg](ffmpeg-08.md#wav-fallback) handles unsigned 8-bit and floating 32-bit samples. Mono or stereo. |
| Native FLAC | 44.1 and 48 | Mono or stereo, 16 or 24 bits per sample. Maximum block of 4,608 samples per channel. |
| HE-AAC v1 and v2 | 44.1 and 48 | [Explicit M4A and music-only MP4](aac-playback.md#he-aac-music). [Implicit HE subset in ADTS and M4A](implicit-he.md). Native mono and stereo for v1, [dedicated stereo](he-aac-stereo.md) for v2. |
| [AAC-LD](aac-ld.md) | 44.1 and 48 | Mono and stereo in M4A and audio MP4, 480 or 512 samples per channel per packet, no additional protection. |
| [AAC-ELD](aac-eld.md) | 44.1 and 48 | Mono and stereo in M4A and audio MP4. 480 or 512 samples per channel. Four-byte descriptions use plain ELD. [Single-rate SBR](aac-eld.md#eld-with-sbr) uses six or seven bytes. No extra protection. |
| [xHE-AAC (USAC)](xhe-aac.md) | 44.1 and 48 | FDK handles tested exhale mono and stereo music with a 17-byte configuration and 1,024 samples in M4A or audio MP4. |
| [AAC Scalable](aac-scalable.md) | 44.1 and 48 | Mono and stereo single layers in audio MP4 and M4A, with prediction and TNS disabled. |
| [ER AAC Scalable](aac-scalable.md#er-scalable) | 44.1 and 48 | Mono and stereo, one independent layer with the optional tools off in M4A or audio MP4. The Scalable module prepares LC packets for Sony AAC. |
| [ER AAC-LC](er-aac-lc.md) | 44.1 and 48 | Mono and stereo M4A and audio MP4, ordinary or section-resilient frames with no extra tools. |
| [ER AAC-LTP](er-aac-ltp.md) | 44.1 and 48 | Mono and stereo M4A and audio MP4 with long-term prediction, ordinary or VCB11 sections and no external protection. |
| AAC Main and AAC-LTP | 44.1 and 48 | Mono and stereo M4A, audio MP4 and [standalone ADTS](ffmpeg-aac.md). LTP requires MPEG-4. |
| AAC-LC | 44.1 and 48 | [Mono and stereo](aac-playback.md#mono-aac) in M4A, [music-only MP4](aac-playback.md#music-only-mp4) and ADTS. |
| WMA Standard v2 | 44.1 and 48 | Stereo. The 48 kHz tone passed on PSP. Standalone 48 kHz music still needs a listening check. |
| Vorbis | 44.1 and 48 | Stereo in Ogg, Matroska and WebM. |
| ATRAC1, ATRAC3 and ATRAC3plus | 44.1 | ATRAC1 accepts mono and stereo. The other two readers target stereo. |
| Opus | 48 output | Mono and stereo. The badge follows the original rate in OpusHead. See the [44.1 kHz input check](opus-playback.md#direct-441-khz-source-check). |

## Mono badges

Open **Kaizin Formats → AAC MP4**. The first two songs have the same
title, rate and AAC-LC profile. Only the second has MONO. Change tabs
or browse another album. Now Playing keeps the channel information
for the playing song.

Both screens use the same rule for every supported one-channel layout.
The label describes a single channel sent to both ears. A stereo
recording with identical left and right samples is still stereo.
HE-AAC2 stores one core channel and instructions for reconstructing
stereo. Both tabs show the chip for that work.

| Reader | What sets MONO |
| --- | --- |
| MP3 | Single-channel mode in the MPEG-1 frame header |
| WAV | The channel count comes from the format section. Two bytes could hold one 16-bit sample or two 8-bit samples. |
| FLAC | STREAMINFO describes one channel |
| AAC-LC, Main and LTP | One channel in the M4A, MP4 or ADTS description |
| AAC SSR, xHE, Scalable, ER Scalable, ER LC and ER LTP | One channel in the M4A or audio MP4 description |
| HE-AAC1 | A one-channel core with no stereo extension |
| MiniDisc ATRAC1 | One 212-byte sound unit per packet |
| Opus in Ogg or Matroska, including WebM | One channel in OpusHead |

```mermaid
flowchart TD
    A[Read the song header] --> B{Valid mono playback?}
    B -->|Yes| C[Set the mono flag]
    B -->|Stereo or unknown| D[Clear the flag]
    C --> E[Copy result to the requesting screen]
    D --> E
    E --> F[Browse row after the group completes]
    E --> G[Now Playing song after selection]
    F --> H[Choose the theme pictures]
    G --> H
```

The [file worker](005-file-worker.md#read_badges) reads the same bytes
it already needed for each song. The [renderer](003-now-playing.md#song_badges)
uses the existing MONO image and independent selected image. No sample
comparison, new file read or additional texture is needed.

**Automated verification.** The release player passed eleven PPSSPP
checks. The mixed MP3 and Opus folder showed the correct badges on
both tabs. WAV, FLAC and ATRAC covered mono and stereo rows. The six LC
checks covered M4A, audio-only MP4 and ADTS with both channel layouts.
The original native HE test retained the v2 warning. The clean build checked both
AAC-LC images in the existing 16 KiB sheet.

**PSP-3000 review.** The listener confirmed that the badges worked in
the PSPLink build opened on AAC MP4. This was an overall verdict.
The installed Game launch and individual non-AAC formats were not
confirmed separately on hardware.

## FLAC recordings

Open **Kaizin Formats → FLAC Checks**. Bouto should play in stereo.
Aisai should have the same sound in both ears. Although both files
contain 24-bit samples, each output sample on the PSP has 16 bits.
The files themselves stay unchanged. These excerpts exercise the decoder.
Their source was a previous test conversion, so listening cannot tell
us how a native 24-bit master would compare with a 16-bit master.

| Row | Excerpt | File | Expected badge |
| --- | --- | --- | --- |
| 1 | Bouto | 24-bit stereo | 44.1k |
| 2 | Aisai | 24-bit mono | 48k |
| 3 | Taikutsuwo Saienshinaide | 16-bit mono | 44.1k |
| 4 | Yoruwahonoka | 16-bit stereo | 48k |

[Browse](playback-review.md#audio_probe) reads the first 42 bytes.
The first eight identify the file and the first metadata block.
The next 34 are [STREAMINFO](https://www.rfc-editor.org/rfc/rfc9639.html#section-8.2),
the description of the recording. Its packed fields store one less
than the channel count and bit depth. A stereo 24-bit file stores 1
and 23. Only the decoder needs libFLAC, so scrolling through filenames
uses the same small header check even when no module is loaded.

```mermaid
flowchart TD
    A[Browse reads STREAMINFO] --> C{Supported layout?}
    B[Cross opens FLAC with libFLAC] --> C
    C -->|No| D[Show Unsupported for a known incompatible layout]
    C -->|Yes in Browse| E[Show source rate, FLAC and chip]
    C -->|Yes on Play| F[Read one frame and verify its layout]
    F --> G[Use both channels or read mono twice]
    G --> H[Keep the high 16 bits for each ear]
    H --> I[Fill the next stereo output bank]
```

Both paths call [flac_format_supported](playback-review.md#flac_format_supported).
A rejected layout stays in the list. Once its Unsupported badge appears,
pressing × leaves the playing song alone. A supported header can still be followed by corrupt audio, so
[flac_frame](playback-review.md#flac_frame) checks every frame too.
It reads directly from libFLAC's temporary arrays into the existing
18 KiB stereo buffer. The 512 KiB module heap limit and both 4 KiB
output banks are unchanged. The [test](003-playback-tests.md#flac-layouts)
checks positive and negative sample values and the next valid song.

**PSP-3000 listening check.** The listener confirmed all four excerpts
worked in YAPMP through PSPLink. The clean standalone package shipped
the same FLAC module. Its EBOOT passed in PPSSPP. A Game menu launch on
the console has not been tested for these four files.

## WAV recordings

Open **Kaizin Formats → WAV Checks**. Each row plays for 42 seconds.
When Yoku changes to Gunjo Sanka, the music should move to the center
and stay audible in both ears. The test uses conversions of local FLAC
excerpts. These files check compatibility, not the quality of an original
24-bit recording.

| Song | Input | Rate badge | Bytes per instant on disk |
| --- | --- | --- | ---: |
| Yoku | 24-bit stereo | 44.1k | 6 |
| Gunjo Sanka | 24-bit mono | 48k | 3 |
| Avant | 16-bit mono | 44.1k | 2 |
| Ao No Waltz | 16-bit stereo | 48k | 4 |

One instant is called a frame. At 48 kHz, five seconds of Gunjo Sanka
take 240,000 frames × 3 bytes = 720,000 bytes. The same time in Ao No
Waltz takes 960,000 bytes. Both produce 240,000 left and right pairs.
This is why the player reads the frame width again when it opens a song.
Browse and playback have separate files and never share a seek position.

```mermaid
flowchart TD
    B[Browse reads a filename] --> H[audio_wave checks the header]
    P[Press Cross to play] --> H
    H -->|Unsupported layout| X[Keep the filename and show Unsupported]
    H -->|Browse| T[Divide data bytes by frame width for duration]
    H -->|Unsigned 8-bit or float32| F[ffmpeg.prx owns conversion and seeks]
    F --> O
    H -->|Signed 16 or 24 bits| S[pcm_open skips saved seconds × rate × frame width]
    S --> R[pcm_read requests up to 1024 frames]
    R -->|4 bytes| D[Read stereo directly]
    R -->|2, 3 or 6 bytes| C[read_wave converts up to 256 frames at once]
    D --> O[Send one bank of 16-bit pairs to the PSP]
    C --> O
```

The [header check](playback-review.md#wave_frame_bytes) verifies the
[frame alignment](https://learn.microsoft.com/en-us/windows/win32/api/mmreg/ns-mmreg-waveformatex).
For an [extended WAV header](https://learn.microsoft.com/en-us/windows/win32/api/mmreg/ns-mmreg-waveformatextensible)
it also checks the integer or float identifier, full sample precision and
speaker positions. An unspecified speaker mask is allowed. Compressed
audio, surround, 32-bit integers, 64-bit floats, 24 bits in 32 and other rates
remain unsupported. The reader checks up to 128 sections for the music.

The [conversion](playback-review.md#read_wave) keeps the two most
significant bytes of each 24-bit sample. For example, the three bytes
`80 00 20` become `00 20` in each ear for mono. This keeps the sign
and level. The scratch array uses 256 × 6 = 1,536 bytes of audio thread
stack and expires on return. The two existing 4 KiB speaker buffers
stay in use. The direct reader needs no decoder module or extra heap allocation.

**Verification.** See the [sample checks and bookmark test](003-playback-tests.md#wav-layouts).
The listener confirmed playback and sound on the PSP-3000 through PSPLink.
The exact left and right values were checked in PPSSPP. A separate
Game menu launch on the console remains untested for these recordings.

**Avant listening retest.** The listener found the mono excerpt less
sharp than the original. For comparison, play track 14 in **WAV 44100**
from 00:36. This matches 00:01 in the mono excerpt. Comparing the next
40 seconds skips both fades. In the local files, all 1,764,000 mono
samples matched the average of left and right within half a 16-bit step.
The mono file measured 0.6 dB quieter overall and 1.7 dB quieter through
a 2 kHz high-pass filter, relative to the average energy of the stereo
channels. These measurements describe the files before PSP playback.

## What the numbers mean

At 48 kHz the speakers need 48,000 pairs of left and right samples every
second. A pair of 16-bit values takes four bytes. At this rate one second
of stereo 16-bit WAV audio occupies 192,000 bytes before headers. A 320 kbps MP3 uses
about 40,000 bytes per second. FLAC storage depends on the material.

| Input for this comparison | How the player gets pairs | Pairs in a regular submission |
| --- | --- | ---: |
| Stereo MP3 at 320 kbps | Native PSP MP3 decoder | 1,152 |
| Stereo signed 16-bit PCM in RIFF/WAVE | Direct file read | 1,024 |
| Native stereo FLAC with 16 bits per channel | CPU through libFLAC | 1,024 |

The comparison runs at 44,100 and 48,000 Hz. The PCM reader accepts FLAC frames
up to 4,608 pairs. See the separate [WAV](#wav-recordings) and
[FLAC](#flac-recordings) checks for mono and 24-bit input. The MP3 decoder still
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
44,100 Hz. [Format Battery rows 122 and 123](atrac-playback.md#lp4-in-format-battery)
use 192-byte LP4 packets with the same 1,024 pairs per call as 384-byte
ATRAC3 on row 124. User testing and automated results are recorded there.

## AAC in M4A and ADTS

The [HE-AAC investigation](he-aac.md) measured the PSP decoder
separately. The player frames v1 packets for the hardware. LC and the dedicated
v2 decoder receive raw packets.

[Music-only MP4](aac-playback.md#music-only-mp4) follows the same table
as M4A. Browse shows the AAC profile badge only after checking the sound track.

The [standalone .aac reader](aac-playback.md#standalone-aac-with-adts-headers)
selects hardware for LC and HE v1, FDK for HE v2 and FAAD2 for Main and MPEG-4 LTP. In **AAC ADTS** the sizes travel with the packets.
In **AAC M4A** the player follows a separate size table.

Choose **Kaizin Formats → AAC M4A**. The two songs have different rates.
Look for AAC-LC beside 44.1k or 48k, with no CPU warning. The application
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

[The MP3 adapter](mp3-module.md) loads the 16 KiB input and 9 KiB output
buffers on demand. A paused song keeps both. Stop releases both.

Start YAPMP, browse a FLAC album and play only MP3s. The two 4 KiB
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

Follow [load_software](playback-review.md#load_software) and [module_start](playback-review.md#module_start).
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

1. [scan_folder](005-file-worker.md#scan_folder) publishes the sorted
   names. [read_badges](005-file-worker.md#read_badges) then checks up
   to eight songs per job. An unreadable header leaves the speed blank.
   AAC, Opus, Vorbis and ATRAC also wait for confirmation before showing their format.
   One byte shared by the folder and mono flags, a format byte and a two-byte rate follow the
   256-byte name. Each row still takes 260 bytes on the PSP.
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
   240,000 counting from zero. A stereo 16-bit WAV seek starts 960,000 bytes into the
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
