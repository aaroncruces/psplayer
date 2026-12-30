# One shared FFmpeg audio fallback

Play Shinkai.ac3, Yuseiboushi.m4a and Aisai.mp2 in **FFmpeg Shared**.
One module stays in memory. It closes the previous song before opening
the next. Heikousen.mp3 returns to the PSP decoder and releases the
module. Opening the folder alone never loads FFmpeg.

The [AAC experiment](ffmpeg-aac.md) adds readers only to a separate trial
PRX. Both builds keep its allocation fix. If the search for a file format
runs out of memory, the module frees its buffer and reports an error.

## What the player builds

Thanks to **RNB_PSP** for PSP Music Center and its 2011 FFmpeg port,
and to **Fabrice Bellard and the [FFmpeg developers](https://github.com/FFmpeg/FFmpeg)**.
See the [notice](../src/modules/codecs/licenses/ffmpeg.txt) shipped beside the player.

The [adapter](../src/modules/codecs/ffmpeg.c) and [build rules](../src/modules/codecs/ffmpeg.mk)
use [FFmpeg 0.8.2](../src/third_party/ffmpeg-0.8.2/). The SDK builds
three static libraries under `.build/ffmpeg-0.8.2/`. Only `codecs/ffmpeg.prx`
links those libraries. The normal EBOOT and PSPLink packages use identical
PRX bytes. No separate download or trial flag is required.

## FFmpeg fallback compatibility

YAPMP uses FFmpeg 0.8.2 as a temporary fallback for formats without a
hardware or dedicated reader for the particular sample layout. The original
checks were on 2026-12-28. The two WAV checks followed on 2026-12-30. Keep the limitations on record and revisit them when
choosing a dedicated decoder. Other feature work can proceed.

**Avoid APE playback.** The PSP produced loud noise even though the
player reported a normal finish. The decoder is still enabled.

| Format | Decoder | Compatibility with this fallback |
| --- | --- | --- |
| Float WAV | pcm_f32le | 32-bit stereo at 44.1 kHz completed |
| Unsigned WAV | pcm_u8 | 8-bit mono at 48 kHz completed |
| AC-3 (.ac3) | ac3 | Music played and finished |
| E-AC-3 (.eac3, .ec3) | eac3 | Music played and finished with .eac3 |
| DTS (.dts) | dca | Stereo music played and finished |
| Apple Lossless (.m4a) | alac | Music played and finished |
| TTA (.tta) | tta | Music played, then an end error prevented automatic advance |
| WavPack (.wv) | wavpack | Choppy sound and an end error |
| Musepack SV7 (.mpc) | mpc7 | Music played, then an end error prevented automatic advance |
| Musepack SV8 (.mpc) | mpc8 | Music played, then an end error at the last row |
| Monkey's Audio (.ape) | ape | **Unusable.** Severe hiss on music and a separate failure on a tiny silent file |
| WMA v1 (.wma) | wmav1 | Music played and finished. Output differed from the desktop decode by one frame |
| WMA Pro (.wma) | wmapro | Mono silence finished at both rates. Music remains unverified |
| WMA Voice (.wma) | wmavoice | Unavailable. The decoder and player accept different sample rates with no overlap |
| MPEG Layer I (.mp1) | mp1 | Rising tones audible at both rates. Music remains unverified |
| MPEG Layer II (.mp2) | mp2 | Music played and finished |
| MLP (.mlp) | mlp | Music played and finished |
| TrueHD (.thd, .truehd) | truehd | Music played and finished with .thd. The listener reported slow starts |

See the [per-file results](#individual-file-checks) for the tested layouts
and the separate PSP checks. A name in the historical port's list below
does not enable that decoder in YAPMP.

These **18 decoder entries** share 14 readers. The reader named mp3
handles MPEG Layers I and II. Layer III stays on Sony's existing path.
The mov reader handles Apple Lossless, including the single-track music
MP4 layout. The asf reader handles the additional WMA variants. WMA v2
and AAC-LC still use the Media Engine. An error in a dedicated reader
remains a playback error. Retrying broken files as other codecs could
mask damage. The only compiled input protocol is local file access.

When inspecting the linked ELF, the WMA v2 and raw video names also
appear. The [library makefile](../src/third_party/ffmpeg-0.8.2/libavcodec/Makefile)
includes the raw decoder object in its base set and WMA v1 shares its
object file with v2. Both extra decoder flags are zero in config.h.
[Registration](../src/third_party/ffmpeg-0.8.2/libavcodec/allcodecs.c#L36)
requires the flag. Neither name adds a playable fallback.

Use trusted, single-stream recordings at 44.1 or 48 kHz with one or two
channels. The old library predates many security fixes. A suffix can
offer a candidate for playback without establishing that a particular
profile, rate or packet size works. Some types have only a format label.
The module rejects unsupported sample layouts. Very large frames and
packet tables can exceed the fixed buffers or private heap. No surround
downmix, video, encoding, filters or network access are enabled.

```mermaid
flowchart TD
    A[Browse checks names and small headers] --> B[Play checks the selected stream]
    B --> C{Reader for this song}
    C -->|MP3 or AAC or WMA v2| D[PSP firmware]
    C -->|FLAC or Opus or Vorbis| E[Dedicated decoder]
    C -->|AC-3 or ALAC or MP2 and other fallback types| F[Load or reuse ffmpeg.prx]
    F --> G[libavformat reads packets]
    G --> H[libavcodec turns packets into samples]
    H --> I[Fill a bank with up to 1024 stereo pairs]
    I --> J[Shared speaker output]
    D --> J
    E --> J
```

## WAV fallback

Play Format Battery row 05. The chip and zigzag indicate a temporary
software route for this WAV. On row 09 the same WAV picture remains and
the two extra symbols disappear. The ordinary 24-bit reader needs no PRX.

1. [wave_frame_bytes](playback-review.md#wave_frame_bytes) checks the type,
   precision, channel count and spacing. Four bytes could mean stereo 16-bit
   integers or a mono float. A mismatched spacing fails here.
2. [audio_wave](playback-review.md#audio_wave) remembers the original channel
   count across the following sections. It marks only unsigned bytes and
   32-bit floats for [the shared decoder](#audio_uses_ffmpeg).
3. [pcm_open](playback-review.md#pcm_open) checks the file on Play even if
   Browse has no badge yet. It gives up the direct file before asking
   [ffmpeg_open](#ffmpeg_open) to open it. Missing modules, damaged headers
   and unsupported clocks never trigger a series of speculative retries.
4. [ffmpeg_next](#ffmpeg_next) counts samples using their actual byte width.
   [ffmpeg_sample](#ffmpeg_sample) maps the unsigned midpoint 128 to zero.
   A stored 160 becomes (160 − 128) × 256 = 8,192 in both ears for mono.
   The module reuses its conversion buffer and private 2 MiB heap. The PRX
   file grew from 1,663,690 to 1,677,050 bytes. This measures storage only.
5. [Song badges](003-now-playing.md#song_badges) draw the shared symbols
   before choosing the normal or selected WAV picture. [Song information](song-information.md#prepare_info)
   uses [read_properties](song-information.md#read_properties) to show the
   file precision. [track_info_load](003-now-playing.md#track_info_load),
   [find_credits](003-now-playing.md#find_credits) and
   [read_credits](003-now-playing.md#read_credits) keep the RIFF tags.

### Measured on 2026-12-30

| Twenty-second recording | Output pairs, PPSSPP and PSP | PSP submission interval for the clip | Peak magnitude, left and right |
| --- | --- | --- | --- |
| 05 Avant, stereo float | 882,000 | 20.005 s | 31,599 and 31,355 |
| 45 Kotonoha, unsigned mono | 960,000 | 20.004 s | 30,208 and 30,208 |

The muted worker counted every submitted pair. For each ear, the sum of
squared levels and absolute peak agreed with a desktop FFmpeg decode of
the entire clip. All pairs on 45 had identical channels. These checks cover
duration, levels and layout. They do not prove every sample is identical.
Both runs advanced past the blocked rows to 09 and 48 respectively. The
PSP showed 32 bits, 44,100 Hz and two channels on 05. PPSSPP also checked
one full bank per playable synthetic WAV and the existing AC-3, ALAC and
MP2 regression. See [WAV layouts](003-playback-tests.md#wav-layouts).
Both packages use the same module, English and Spanish dictionaries and
existing theme assets. An installed launch of this build, new WAV bookmarks,
8-bit stereo and mono float playback remain unverified.

## Lower-rate MP3 check

Two-second synthetic MP3 files carried 440 Hz on the left and 880 Hz on
the right. At 8, 11.025, 12, 16, 22.05 and 24 kHz the PSP-3000 returned
the full encoded pair counts through both Sony's service and an experimental
FFmpeg build with Layer III enabled. Both reached EOF. Each rate also
passed speaker reservation. A 512-pair excerpt per run showed the expected
tone dominant on each side. This was a silent decoder check. No music was
played through the lower-rate player path. PPSSPP decoded the FFmpeg cases
but its repeated native setup also failed on a 48 kHz control.

The longer 32, 44.1 and 48 kHz native control streams ended early over the
bridge. The 44.1 kHz music transition on the card succeeded. Keep those
observations separate. Row 44 stays blocked until the player handles the
shorter packets, duration, bookmarks and rate labels. Prefer Sony for that
work. The shipped fallback omits the redundant experimental MP3 decoder.

## What the old port offers

[PSP Music Center](https://www.gamebrew.org/wiki/PSP_Music_Center)
shipped an [archived patch](https://storage.googleapis.com/google-code-archive-source/v2/code.google.com/pmc/source-archive.zip)
for [FFmpeg 0.8.2](https://ffmpeg.org/releases/ffmpeg-0.8.2.tar.bz2).
The archive contains the build recipe and headers. We compiled fresh
libraries with the project's PSP SDK. The historical README names tests
for MP3, AAC, WMAv2, FLAC, signed 16-bit PCM and ATRAC3/3plus. It also
uses PSP hardware. Its test list cannot establish software decoding for
every format.

For the inventory, apply `pmc/trunk/ffpsp-082.patch` to a fresh source tree.
Run the resulting `ffmpeg-pmc.sh` in the SDK with the prefix redirected
to the checkout, the SDK path updated to `/usr/local/pspdev/psp/sdk` and
an extra `-std=gnu99` flag before configure's C99 flag. Read the generated
`config.h` directly. The SDK container lacks the `pr` command used to
format the summary. The original configuration was evaluated separately
from the decoder build. The inventory describes enabled entries. The
current build uses the smaller list above.

## Audio decoder inventory

The historical configuration enables **114 audio decoder entries**. Some
are variants of the same format, such as fixed and floating point MP3.
These names come from the audio, PCM, DPCM and ADPCM registration groups
of `libavcodec/allcodecs.c`, keeping only enabled DECODER or ENCDEC entries.
No external decoder was enabled.

| Candidate | What this version offers |
| --- | --- |
| Apple Lossless | ALAC. YAPMP identifies the M4A stream and FFmpeg reads the packet table. |
| Windows Media | WMA v1, v2, Pro and Voice. No WMA Lossless decoder. |
| Lossless audio | APE, FLAC, ALS, MLP, Shorten, TrueHD, TTA and WavPack. |
| Surround formats | AC-3, E-AC-3 and DTS (DCA). Stereo AC-3 has been tested. |
| MPEG and voice | Layers I, II and III, AAC, AAC LATM, AMR-NB and AMR-WB. |
| Sony | ATRAC1 and ATRAC3. The existing native ATRAC3plus path stays in place. |
| Ogg | Vorbis is present. Opus is absent. YAPMP already has a separate Opus module. |

### Compressed audio (56)

```text
aac  aac_latm  ac3  alac  als  amrnb  amrwb  ape  atrac1  atrac3
binkaudio_dct  binkaudio_rdft  cook  dca  dsicinaudio  eac3  flac  gsm  gsm_ms
imc  mace3  mace6  mlp  mp1  mp1float  mp2  mp2float  mp3  mp3float  mp3adu
mp3adufloat  mp3on4  mp3on4float  mpc7  mpc8  nellymoser  qcelp  qdm2  ra_144
ra_288  shorten  sipr  smackaud  sonic  truehd  truespeech  tta  twinvq
vmdaudio  vorbis  wavpack  wmapro  wmav1  wmav2  wmavoice  ws_snd1
```

### PCM (25)

```text
pcm_alaw  pcm_bluray  pcm_dvd  pcm_f32be  pcm_f32le  pcm_f64be  pcm_f64le
pcm_lxf  pcm_mulaw  pcm_s8  pcm_s16be  pcm_s16le  pcm_s16le_planar  pcm_s24be
pcm_s24daud  pcm_s24le  pcm_s32be  pcm_s32le  pcm_u8  pcm_u16be  pcm_u16le
pcm_u24be  pcm_u24le  pcm_u32be  pcm_u32le
```

### DPCM (4)

```text
interplay_dpcm  roq_dpcm  sol_dpcm  xan_dpcm
```

### ADPCM (29)

```text
adpcm_4xm  adpcm_adx  adpcm_ct  adpcm_ea  adpcm_ea_maxis_xa  adpcm_ea_r1
adpcm_ea_r2  adpcm_ea_r3  adpcm_ea_xas  adpcm_g722  adpcm_g726  adpcm_ima_amv
adpcm_ima_dk3  adpcm_ima_dk4  adpcm_ima_ea_eacs  adpcm_ima_ea_sead
adpcm_ima_iss  adpcm_ima_qt  adpcm_ima_smjpeg  adpcm_ima_wav  adpcm_ima_ws
adpcm_ms  adpcm_sbpro_2  adpcm_sbpro_3  adpcm_sbpro_4  adpcm_swf  adpcm_thp
adpcm_xa  adpcm_yamaha
```

### Input readers (146)

These are all enabled DEMUXER names in the historical configuration,
including non-audio readers. A reader separates packets from a file.
An extension can have several codecs, and one reader can cover multiple
extensions. The current module selects only 13 of these readers.

```text
aac  ac3  aea  aiff  amr  anm  apc  ape  applehttp  asf  ass  au  avi  avs
bethsoftvid  bfi  bink  c93  caf  cavsvideo  cdg  daud  dfa  dirac  dnxhd
dsicin  dts  dv  dxa  ea  ea_cdata  eac3  ffm  ffmetadata  filmstrip  flac
flic  flv  fourxm  g722  gsm  gxf  h261  h263  h264  idcin  iff  image2
image2pipe  ingenient  ipmovie  iss  iv8  ivf  jv  lmlm4  lxf  m4v  matroska
microdvd  mjpeg  mlp  mm  mmf  mov  mp3  mpc  mpc8  mpegps  mpegts  mpegtsraw
mpegvideo  msnwc_tcp  mtv  mvi  mxf  mxg  nc  nsv  nut  nuv  ogg  oma
pcm_alaw  pcm_f32be  pcm_f32le  pcm_f64be  pcm_f64le  pcm_mulaw  pcm_s16be
pcm_s16le  pcm_s24be  pcm_s24le  pcm_s32be  pcm_s32le  pcm_s8  pcm_u16be
pcm_u16le  pcm_u24be  pcm_u24le  pcm_u32be  pcm_u32le  pcm_u8  pmp  pva  qcp
r3d  rawvideo  rl2  rm  roq  rpl  rso  segafilm  shorten  siff  smacker  sol
sox  spdif  srt  str  swf  thp  tiertexseq  tmv  truehd  tta  tty  txd  vc1
vc1t  vmd  voc  vqf  w64  wav  wc3  wsaud  wsvqa  wtv  wv  xa  xwma  yop
yuv4mpegpipe
```

## License and scope

The [original project metadata](https://storage.googleapis.com/google-code-archive/v2/code.google.com/pmc/project.json)
says GPLv2. Its build explicitly enables GPL components and the resulting
FFmpeg configuration reports GPL version 2 or later. YAPMP
uses upstream FFmpeg 0.8.2 with only the two libavutil header changes.
RNB_PSP's new MIPS header carries an explicit LGPL 2.1 or later notice.
The module uses no PMC player code or libavformat patch. Its generated
configuration reports **LGPL 2.1 or later** with GPL, version 3 and
nonfree options off. This allows a local test.

For distribution, follow [FFmpeg's license guidance](https://ffmpeg.org/legal.html)
and [LGPL 2.1 sections 4 to 6](https://spdx.org/licenses/LGPL-2.1-or-later.html).
The PRX loads dynamically, but FFmpeg itself is statically linked inside it.
Plan to ship prominent notices, license text, the exact corresponding source
including changes, the build recipe and all files needed to relink a modified
copy, including the adapter source or objects. Permit user modification and
reverse engineering for debugging those modifications. Preserve applicable
third-party notices. The normal build copies the library notice and license.
Distribution still needs a review of the complete bundle and any applicable
patents. The PSP application has no top-level license file in this checkout.

[Upstream security fixes](https://www.ffmpeg.org/security.html) continued
through later 0.8 releases. Limit this older build to trusted test clips.
Use a maintained implementation before accepting untrusted files.

## Source provenance and build

The [original PSP Music Center adapter](../src/third_party/psp-music-center/src/decoders/ffmpeg.c#L11)
is included for study. The [side-by-side walkthrough](../src/third_party/psp-music-center/README.md)
traces a packet through both players. The module links YAPMP's own adapter.

The source archive SHA-256 is
`b7e8d989790a04619d19b1f8df419fdbb8cab29bea66e826b1bf00ab1c2edf12`.
The archived PSP Music Center source SHA-256 is
`9a4f3e2bbff9cf5b2836f1c219793827fa75a6f425b8747e42877597458dfb6f`.
Only [bswap.h](../src/third_party/ffmpeg-0.8.2/libavutil/bswap.h) and
[the MIPS header](../src/third_party/ffmpeg-0.8.2/libavutil/mips/bswap.h)
differ from the upstream archive. Keep the original license blocks intact.
The documentation check covers the adapter and all YAPMP code. Upstream
sources retain their own documentation and do not enter the player's
ordinary source list.

```sh
./pspdev.sh make -j6 all volume-test
bash scripts/ppsspp-test.sh --ffmpeg
./pspdev.sh psp-size tmp/codecs/ffmpeg.elf
```

The SDK lacks the `pr` utility for printing configure's summary. The
build uses the generated config.h and checks its license. Compiler
warnings from the historical library remain, including differences
between old integer types and the current PSP SDK.

## Verification

PPSSPP compared both badge states, stereo output, pause and resume,
and the pitch of a different recording after each change. The AC-3
reader rejected a 767-byte file. The next short MP2 ended naturally
and the player unloaded FFmpeg before native MP3. A separate run with
four 24-second excerpts from the local album also reached MP3.
The ALAC track gave 1,033 full banks plus 608 pairs. That accounts for
1,033 × 1,024 + 608 = 1,058,400 pairs, exactly 24 seconds at 44.1 kHz.

On the PSP-3000 the USB input harness played four silent local files.
After artwork preparation stopped, PSPLink `meminfo` reported the following
for partition 2. Each fallback song used module ID `0x04960951`.
After the run the four silent files and their temporary folder were removed.

| Step | Free bytes | Change from idle |
| --- | ---: | ---: |
| Browse | 52,534,528 | 0 |
| AC-3, ALAC and MP2, each | 47,455,232 | −5,079,296 |
| Native MP3 | 52,485,376 | −49,152 |
| Stop | 52,534,528 | 0 |

The **4.84 MiB** difference includes the playback worker. It measures
memory reserved at those points, without resolving heap occupancy or
the highest transient allocation. The final linked image has 1,468,476
bytes of code and read-only data, 5,824 initialized bytes and 1,474,760
zero-initialized bytes plus a private 2 MiB heap. The disk PRX is
1,663,690 bytes. The measurement preceded the MP2 end-of-file fix,
which added 132 bytes to the linked text section. The artwork worker
leaves a [6 MiB margin](006-artwork.md#what-stays-in-memory).

The listener approved the original AC-3 trial and the 2007 FFmpeg
zigzag. In the separate physical-button session the listener confirmed
all four clips worked on the PSP-3000. Shinkai (AC-3), Yuseiboushi
(ALAC) and Aisai (MP2) used the shared module. Heikousen used the native
MP3 route. The personal bookmark was kept separate from the test album.
Testing the standalone EBOOT from the PSP menu, accurate seeking and
sustained battery use is still pending.

## Individual file checks

Select one song and let it end. If the speaker goes quiet and Browse
says **Cannot play**, the test fails even when the whole song seemed
audible. In an album this error stops the next song from starting.

**Avoid replaying the APE sample on speakers or headphones.** The
listener heard severe hiss. Use a silent buffer comparison for diagnosis.
The 2026-12-28 run used the release EBOOT and Classic in PPSSPP.
Each row below represents two separate runs at 44.1 and 48 kHz unless
specified. The excerpts start 26 seconds into locally supplied stereo
WAVs and last about 12 seconds. Each desktop reference decoded with
FFmpeg's stop-on-error flag. The values count stereo pairs submitted to
the emulated speaker, including both channels once per instant.

| Decoder | File or signal | 44.1 kHz pairs | 48 kHz pairs | End of playback |
| --- | --- | ---: | ---: | --- |
| AC-3 | Yoruwahonoka .ac3 | 529,920 | 576,000 | Finished |
| E-AC-3 | Yuseiboushi .eac3 | 529,920 | 576,000 | Finished |
| DTS | Bouto .dts | 529,408 | 576,000 | Finished |
| ALAC | Heikousen .m4a | 529,200 | 576,000 | Finished |
| TTA | Yoku .tta | 528,384 | 575,488 | Cannot play |
| WavPack | Ao No Waltz .wv | 528,384 | 575,488 | Cannot play |
| Musepack SV7 | Shinkai .mpc | 529,408 | 575,488 | Cannot play |
| Musepack SV8 | Gunjo Sanka .mpc | 529,408 | 576,512 | Cannot play |
| Monkey's Audio | Kotonoha .ape | 529,200 | 576,000 | Finished, corrupt audio on the 48 kHz test |
| WMA v1 | Aisai .wma | 530,432 | 577,536 | Finished, 2,048 pairs longer than desktop |
| MP2 | Taikutsuwo Saienshinaide .mp2 | 529,920 | 576,000 | Finished |
| MLP | Avant .mlp | 529,200 | 576,000 | Finished |
| TrueHD | Kaizin .thd | 529,200 | 576,000 | Finished |
| MP1 | Generated stereo tones .mp1 | 529,152 | 576,000 | Finished |
| WMA Pro | Generated mono silence .wma | 528,384 | 575,488 | Finished, audible content unverified |
| WMA Voice | 16 kHz speech .wma | — | — | Rejected before module load |

The 32 kHz [WMA Pro packet test](https://fate-suite.ffmpeg.org/wmapro/silent_packet.wma)
and 16 kHz [Voice test](https://fate-suite.ffmpeg.org/wmavoice/streaming_CBR-19K.wma)
from FFmpeg's regression suite both produced zero speaker calls. The
[ASF header check](../src/audio/audio_format.c#L565) only accepts 44.1 and
48 kHz. The [Voice decoder](../src/third_party/ffmpeg-0.8.2/libavcodec/wmavoice.c#L401)
rejects both rates. Supporting speech requires a path for lower source
rates and conversion to a supported output rate. Changing the badge or
renaming the file cannot solve that.

The original mixed test also passed. A separate run on the **FFmpeg
Checks** listening folder advanced through ten rows and stopped on row
11, TTA. For example, 12 seconds at 44,100 pairs per second means 529,200
pairs. TTA sent 516 full blocks of 1,024 and lost the last 816 pairs.
[ffmpeg_read](#ffmpeg_read) can return the short block only when
[ffmpeg_next](#ffmpeg_next) reports a clean end. Inspect the individual
readers before changing this rule. [SV7](../src/third_party/ffmpeg-0.8.2/libavformat/mpc.c#L114)
returns minus one at its declared frame count. [SV8](../src/third_party/ffmpeg-0.8.2/libavformat/mpc8.c#L263)
reports an I/O error for its end marker. [TTA](../src/third_party/ffmpeg-0.8.2/libavformat/tta.c#L123)
allows the frame index to equal the count before looking up an entry.
These are leads for follow-up work. A truncated file must still fail.

### Repeat a check

Use a short trusted local file. The [test function](#checkfallbackfile)
waits up to 15 seconds of host time for the module to unload. Keep the
Classic theme for the status check. The shell prints the folder containing
the final screenshot and the PPSSPP log.

```sh
bash scripts/ppsspp-test.sh --ffmpeg-file "path/to/short clip.tta"
bash scripts/ppsspp-test.sh --ffmpeg
```

The first command expects a successful finish, so running a known failing
example returns a nonzero exit code. The second checks transitions, a
damaged file and return to hardware MP3. Neither checks listening quality.
The local fixtures, source recordings and desktop encoders stay outside
the release. Musepack used mppenc 1.16 and mpcenc r475. Monkey's Audio
used the MAC 13.73 encoder in normal mode.

### Separate PSP-3000 checks

The USB test used silent samples with alternating rates, beginning at
48 kHz. The FFmpeg module matched the release byte for byte. The PSP
advanced from E-AC-3 through DTS and reported an error on a 156-byte
silent APE file. PPSSPP reproduced that failure. The longer APE music
samples above passed. A second sequence reached WMA Pro and then stopped
on TTA. WavPack, SV7 and SV8 each displayed **Cannot play** after selection.
The temporary silent folder was removed. This run establishes visible
status only. The physical-button listening run uses a separate bookmark,
the real volume reader and the **FFmpeg Checks** album.

### Listening results and follow-up measurements

The listener reported good sound on the other clips, with these exceptions.
Track numbers refer to the original filenames in **FFmpeg Checks**.

| Track | PSP-3000 listening result | Follow-up |
| --- | --- | --- |
| 03 APE, 48 kHz | Severe hiss | Removed only this test copy from the PSP after matching its bytes against the local file. Keep playback off while investigating. |
| 06 TrueHD, 44.1 kHz | Some tracks took a couple of seconds to start | In one PPSSPP run, first output was observed about 980 ms after Cross for TrueHD and 100 ms for ALAC. These are host observations with different songs. They do not isolate the cause or measure PSP latency. |
| 10 MP1, 44.1 kHz | Original tone inaudible | The sampled peak was 864 out of 32,768. The listener heard both stronger rising-tone files in **MP1 Check**. The separate 44.1 and 48 kHz runs also passed in PPSSPP with 264,576 and 288,000 pairs. MP1 music remains untested. |
| 12 WavPack, 48 kHz | Choppy sound | Seven of eight sampled blocks matched the desktop decode. Check delivery timing on hardware as well as the separate end error. |

PPSSPP let us inspect short stretches of audio in memory without another
listening run. For each sampled 1,024-pair block, the comparison looked
for its 4,096 bytes anywhere in the desktop decode of that song. All
11 ALAC blocks matched. None of 16 APE blocks matched, and the highest
absolute APE sample was 32,766. A live read can catch the player rewriting
a block. The repeated mismatches and the listener's report support
classifying APE as unusable. A normal duration and a **Finished**
label alone cannot establish that the sound is correct.

## Function review

Follow [audio_format](playback-review.md#audio_format) and
[audio_probe](playback-review.md#audio_probe) through
[m4a_header](aac-playback.md#m4a_header) or [audio_wma](playback-review.md#audio_wma).
The file worker and [song_badges](003-now-playing.md#song_badges) use
the same choice as [decoder_open](playback-review.md#decoder_open).
[load_software](playback-review.md#load_software) compares the module names.
[pcm_open](playback-review.md#pcm_open) sends Open and closes any failed attempt.

### [`audio_uses_ffmpeg`](../src/audio/audio_format.c#L61)

Compare AAC and ALAC in files ending with .m4a. Only the verified ALAC identifier belongs to the fallback group. Both the chip and the zigzag follow this answer.

<details>
<summary>Read the full function</summary>

```c
int audio_uses_ffmpeg(AudioFormat format) {
    /* Check both ends so an invalid number cannot request a module. */
    return (format >= AUDIO_AC3 && format <= AUDIO_TRUEHD) || format == AUDIO_WAV_FFMPEG;
}
```

</details>

### [`module_start`](../src/modules/codecs/ffmpeg.c#L282)

The worker passes a slot for a function address. Register the compiled file readers and decoders once, even when the next song uses a different decoder. A wrong interface version leaves the slot untouched.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* Validate the layout before writing through the caller's address. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    char *argv[] = {"ffmpeg.prx", NULL}; /* The C runtime expects a module name. */
    __libcglue_init(1, argv);
    av_log_set_level(AV_LOG_QUIET);
    av_register_all();
    *link->entry = ffmpeg_command;
    return 0;
}
```

</details>

### [`ffmpeg_command`](../src/modules/codecs/ffmpeg.c#L246)

Save the caller’s PSP global pointer before touching the module’s variables. When Open fails partway, Close still returns the packet and file. The player regains its own pointer on every return.

<details>
<summary>Read the full function</summary>

```c
static int ffmpeg_command(CodecCommand command, const char *path, unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Reject commands out of order without leaking the song. */
    /* A live song owns the only decoder. Close must come before another Open. */
    if (command == CODEC_OPEN && !song) {
        result = ffmpeg_open(path, second);
    } else if (command == CODEC_READ && context && context->codec) {
        /* Only a successful Open can fill a speaker bank. */
        result = ffmpeg_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Close is safe even if memory ran out before the decoder opened. */
        if (context && context->codec) avcodec_close(context);
        context = NULL; /* The stream owns this description. */
        av_free_packet(&packet);
        offset = first = end = 0;
        /* A partial open can still own a file. Forget it after closing. */
        if (song) av_close_input_file(song);
        song = NULL;
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}
```

</details>

### [`ffmpeg_open`](../src/modules/codecs/ffmpeg.c#L128)

Open file:ms0:/ as a local path, require one audio stream and check its clock. If a recording needs a decoder left out of this build, fail before opening a speaker channel.

<details>
<summary>Read the full function</summary>

```c
static int ffmpeg_open(const char *path, unsigned int second) {
    char local[1030]; /* Prefix, up to 1,024 path bytes and a final zero. */
    int size = snprintf(local, sizeof(local), "file:%s", path);
    /* Truncation could accidentally open a different file with a shorter name. */
    if (size < 0 || size >= (int)sizeof(local)) return -1;
    /* A failed probe leaves no usable file. Close checks song before releasing it. */
    if (avformat_open_input(&song, local, NULL, NULL) < 0) return -1;
    song->probesize = 65536; /* Limit discovery to 64 KiB of packet data. */
    song->max_analyze_duration = 500000; /* Half a second in microseconds. */
    /* Extra tracks could interleave video or another language with our packets. */
    if (av_find_stream_info(song) < 0 || song->nb_streams != 1) return -1;
    context = song->streams[0]->codec;
    rate = context->sample_rate;
    /* These two clocks match the player's output and header checks. */
    if (context->codec_type != AVMEDIA_TYPE_AUDIO || (rate != 44100 && rate != 48000)) return -1;
    AVCodec *codec = avcodec_find_decoder(context->codec_id);
    /* The file reader can recognize codecs outside this module's compiled list. */
    if (!codec) return -1;
    context->request_sample_fmt = AV_SAMPLE_FMT_S16;
    /* A missing decoder allocation must stop playback before the first packet. */
    if (avcodec_open(context, codec) < 0) return -1;
    /* A fresh start uses the packets cached during inspection. A bookmark
     * asks the reader for a packet near the saved time in microseconds. */
    if (second) {
        /* A failed seek must never silently restart the song at zero. */
        if (av_seek_frame(song, -1, (int64_t)second * AV_TIME_BASE, AVSEEK_FLAG_BACKWARD) < 0) return -1;
        avcodec_flush_buffers(context);
    }
    /* Empty files and undecodable first frames both leave the worker in Error. */
    return ffmpeg_next() == 1 ? rate : -1;
}
```

</details>

### [`ffmpeg_next`](../src/modules/codecs/ffmpeg.c#L63)

A packet and a decoder frame can have different lengths. Save the byte offset after each frame. The MPEG reader can report an I/O error at the last byte. Only advance if the file position and device status confirm a clean end.

<details>
<summary>Read the full function</summary>

```c
static int ffmpeg_next(void) {
    /* Each turn consumes packet bytes or returns to the speaker worker. */
    for (;;) {
        /* Release the old packet only after the decoder has used it all. */
        if (offset == packet.size) {
            av_free_packet(&packet);
            offset = 0;
            int status = av_read_frame(song, &packet);
            /* The old MPEG audio reader reports EIO even for a normal
             * end. For a local file, check both the disk error and the
             * byte position before allowing the player to advance. */
            if (status < 0) {
                AVIOContext *input = song->pb; /* Borrowed until Close. */
                /* A real storage error takes precedence over an end marker. */
                if (!input || input->error) return -1;
                /* Most readers distinguish a clean end directly. */
                if (status == AVERROR_EOF) return 0;
                /* A damaged packet halfway through the file must stop playback. */
                if (status != AVERROR(EIO) || !input->eof_reached) return -1;
                int64_t position = avio_tell(input);
                /* A failed position query cannot establish a clean end. */
                return position > 0 && position == avio_size(input) ? 0 : -1;
            }
            /* Open admitted exactly one audio stream. Empty packets cannot advance. */
            if (packet.stream_index != 0 || packet.size <= 0) return -1;
        }
        AVPacket view = packet; /* Borrow data without changing the owner's pointer. */
        view.data += offset;
        view.size -= offset;
        int bytes = sizeof(decoded); /* Capacity on entry, actual PCM bytes on return. */
        int used = avcodec_decode_audio3(context, decoded.pcm, &bytes, &view);
        /* Refuse a stuck decoder or an impossible count before indexing the buffer. */
        if (used <= 0 || used > view.size || bytes < 0 || bytes > (int)sizeof(decoded)) return -1;
        offset += used;
        /* A header alone leaves no speaker samples. Try the next bytes. */
        if (!bytes) continue;
        /* An open channel cannot follow a new clock or surround layout mid-song. */
        if (context->sample_rate != rate || context->channels < 1 || context->channels > 2) return -1;
        enum AVSampleFormat type = context->sample_fmt;
        /* A packet of 4096 unsigned bytes is 4096 mono instants or 2048
         * stereo instants. Ask the library for the width of each sample
         * only after confirming that ffmpeg_sample knows its layout. */
        if (type != AV_SAMPLE_FMT_U8 && type != AV_SAMPLE_FMT_S16 &&
            type != AV_SAMPLE_FMT_S32 && type != AV_SAMPLE_FMT_FLT) return -1;
        int width = context->channels * av_get_bytes_per_sample(type);
        /* Never supply half of a stereo pair to the output thread. */
        if (bytes % width) return -1;
        first = 0;
        end = bytes / width;
        return 1;
    }
}
```

</details>

### [`ffmpeg_sample`](../src/modules/codecs/ffmpeg.c#L170)

A 32-bit integer needs its high half. Floating point 0.5 gives 16,384. Clamp positive full scale to 32,767 to prevent a loud positive sample wrapping into a negative one.

<details>
<summary>Read the full function</summary>

```c
static int16_t ffmpeg_sample(unsigned int index) {
    /* In unsigned WAV, 128 means silence. Subtract it before scaling.
     * The endpoints become -32768 and 32512 without wrapping or
     * shifting a negative number. Mono duplication happens in Read. */
    if (context->sample_fmt == AV_SAMPLE_FMT_U8) return ((int)decoded.bytes[index] - 128) * 256;
    /* Native 16-bit samples keep their original bits. */
    if (context->sample_fmt == AV_SAMPLE_FMT_S16) return decoded.pcm[index];
    /* The PSP shifts signed integers with sign extension, preserving quiet negatives. */
    if (context->sample_fmt == AV_SAMPLE_FMT_S32) return decoded.wide[index] >> 16;
    float sample = decoded.real[index] * 32768.0f;
    /* A damaged floating-point result has no level. Substitute silence. */
    if (sample != sample) return 0;
    /* Saturate at the positive limit before narrowing to a signed short. */
    if (sample > 32767) return 32767;
    /* The negative end has one extra representable value. */
    return sample < -32768 ? -32768 : (int16_t)sample;
}
```

</details>

### [`ffmpeg_read`](../src/modules/codecs/ffmpeg.c#L198)

Two AC-3 frames supply three speaker banks. The middle bank joins 512 pairs from each frame. A shorter final bank passes its true count back to the output worker.

<details>
<summary>Read the full function</summary>

```c
static int ffmpeg_read(int16_t *out) {
    unsigned int count = 0; /* Pairs already written into this bank. */
    /* Each successful copy adds at least one pair. Stop at a full bank or EOF. */
    while (count < CODEC_PAIRS) {
        /* No sound remains from the last decoded frame. Refill before copying. */
        if (first == end) {
            int status = ffmpeg_next();
            /* Return any final partial bank. The speaker worker pads it. */
            if (!status) break;
            /* A decoder failure cannot be mistaken for the end of an album. */
            if (status < 0) return -1;
        }
        unsigned int take = end - first;
        /* Save everything beyond the free space for the next call. */
        if (take > CODEC_PAIRS - count) take = CODEC_PAIRS - count;
        unsigned int channels = context->channels;
        /* Most recordings already match the speaker's four bytes per pair. */
        if (channels == 2 && context->sample_fmt == AV_SAMPLE_FMT_S16) {
            memcpy(out + 2 * count, decoded.pcm + 2 * first, 4 * take);
        } else {
            /* Step one instant at a time through the portion that fits. */
            for (unsigned int i = 0; i < take; ++i) {
                unsigned int at = (first + i) * channels;
                int16_t left = ffmpeg_sample(at);
                out[2 * (count + i)] = left;
                out[2 * (count + i) + 1] = channels == 1 ? left : ffmpeg_sample(at + 1);
            }
        }
        first += take;
        count += take;
    }
    /* Report actual audio only, including the last short bank. */
    return count;
}
```

</details>

### [`module_stop`](../src/modules/codecs/ffmpeg.c#L304)

A live song still needs its heap. Refuse to stop until Close has returned the file and decoder, then let PSPLink or the normal loader reclaim the module.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A file or decoder still in use prevents the module from stopping. */
    if (song || context) return 1;
    __libcglue_deinit();
    return 0;
}
```

</details>

### [`checkFallbackFile`](../tests/ppsspp-navigation.mjs#L1594)

Press Cross on a 12-second track in Browse. The [test launcher](../scripts/ppsspp-test.sh)
puts that file alone on a private emulator card and decodes it on the host
for comparison. At 44,100 stereo pairs per second, 12 seconds of Apple
Lossless should yield 529,200 pairs. The same track in TTA yielded 528,384
pairs and the screen showed **Cannot play**. A length check alone would
have missed the failure because the missing 816 pairs fit within the
allowance for decoder padding.

Each run saves `ending.png`. Compare the status word in the bottom left
with **Finished** on the Classic theme. A change to the theme can also
fail this check, so inspect that image before blaming the decoder.
If the file never reached FFmpeg, the test reports that earlier failure
instead. The separate [shared-module test](003-playback-tests.md) covers
switching to a different decoder.

<details>
<summary>Read the full function</summary>

```js
async function checkFallbackFile() {
    const dir = process.argv[2]; // Each run gets a private card and reference files.
    const rate = Number(readFileSync(dir + '/rate.txt', 'utf8'));
    const expected = Number(readFileSync(dir + '/bytes.txt', 'utf8')) / 4;
    assert.ok(rate > 0 && expected > 0, 'Desktop decoder produced no reference audio');
    await press('cross');

    // The last short block may release and reopen the channel. Wait for
    // the module itself to unload. Give a stuck reader at most 15 seconds.
    for (let attempt = 0; attempt < 150; ++attempt) {
        const text = log();
        const module = text.match(/sceKernelStartModule\((\w+),.*YAPMPFFmpeg/);
        // The ID keeps unrelated module shutdowns from ending this wait.
        if (module && text.includes('sceKernelUnloadModule(' + module[1] + ')')) break;
        await delay(100);
    }
    // Save evidence even for an unsupported rate or a stuck worker.
    await delay(200);
    await capture('ending');
    const text = log();
    const module = text.match(/sceKernelStartModule\((\w+),.*YAPMPFFmpeg/);
    assert.ok(module, 'The file never reached the shared FFmpeg module');
    assert.ok(text.includes('sceKernelUnloadModule(' + module[1] + ')'), 'Module still loaded');
    assert.doesNotMatch(text, /Bad memory access/);
    const channels = [...text.matchAll(/00000000=sceAudioSRCChReserve\(\d+, (\d+), 2\)/g)];
    assert.ok(channels.length && releases() === channels.length, 'Unbalanced speaker reservations');
    // A shorter final request must still use the same clock as the song.
    for (const channel of channels) assert.equal(Number(channel[1]), rate);

    let pairs = 0;
    // The return value is hexadecimal. 00000400 counts 1,024 pairs.
    // Include the last partial block and require full volume on each call.
    for (const call of text.matchAll(/([0-9a-f]{8})=sceAudioSRCOutputBlocking\(([0-9a-f]+),/gi)) {
        const count = parseInt(call[1], 16);
        assert.ok(count > 0 && count <= 1024, 'Unexpected speaker result');
        assert.equal(parseInt(call[2], 16), 0x8000);
        pairs += count;
    }
    console.log('Speaker pairs', pairs, 'desktop pairs', expected, 'rate', rate);
    // Classic draws the word Ready in this fixed rectangle on Browse.
    // Ignore the track name, badges and changing clock outside it.
    const status = execFileSync('magick', [dir + '/ending.png', '-crop', '68x14+4+222',
        '+repage', '-depth', '8', 'rgb:-']);
    assert.equal(createHash('sha256').update(status).digest('hex'),
        '37cb93db46d3916029a1d06b46c3363029b2302443c08f40d7c85bee765094a3',
        'Browse did not return to Ready. See ending.png');
    // The two WMA v1 decoders disagree by one 2,048-pair frame. Allow
    // that much padding here. This checks length, not sample accuracy.
    assert.ok(pairs > 0 && Math.abs(pairs - expected) <= 2048, 'Unexpected playback length');
    console.log('PASS shared decoder, output clock, length, cleared queue and unload');
}
```

</details>
