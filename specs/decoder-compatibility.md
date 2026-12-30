# Audio formats and decoders

To check a song, find its codec **and profile** below. For an exact recording,
jump to the [124 Format Battery tracks](#format-battery-by-track). For example,
rows 10, 28 and 53 all end in `.m4a`. The first plays through PSP hardware,
the second through FFmpeg and the third through a dedicated software decoder.

This describes the development build after v0.3. The tables describe the
layouts YAPMP accepts and the examples we tested. A tested bitrate is an
example, never a promise that every bitrate between two examples works.
The player chooses a route from the [file header](../src/audio/audio_format.c)
and [AAC profile](../src/audio/m4a.c). A broken file or failed module load
can still stop playback. YAPMP does not try every decoder in turn.

## Hardware and dedicated readers

**Channels** counts the music channels. 1 is mono, 2 is stereo. **Bits**
means the file's sample precision for PCM and lossless codecs. A dash means
the lossy encoding has no single PCM bit depth. The final speaker buffers
use signed 16-bit samples for left and right, including when the source is mono.
The PSP loads the listed decoder modules from `codecs/` as needed.

| Codec and profile | File or container | Channels | kHz | Bits | Example kb/s or setting | Route and decoder | Coverage and limits |
| --- | --- | --- | --- | --- | --- | --- | --- |
| MP3, MPEG-1 Layer III | .mp3 | 1, 2 | 44.1, 48 | — | 64, 128, 320 CBR and V2, V4 VBR | Hardware · [sceMp3](../src/modules/codecs/mp3.c) in mp3.prx | 32 kHz recognized, playback unconfirmed |
| AAC-LC | .m4a, audio .mp4, ADTS .aac | 1, 2 | 44.1, 48 | — | 64, 96, 128, 192 | Hardware · [sceAudiocodec](../src/modules/codecs/aac.c) in aac.prx | [Mono and stereo](aac-playback.md) |
| HE-AAC v1 | .m4a, audio .mp4, ADTS .aac | 1, 2 | 44.1, 48 | — | 40, 48, 64, 80 | Hardware · sceAudiocodec in aac.prx | Explicit signaling, including [mono extensions](aac-playback.md#mono-he-aac-v1). [Implicit subset](implicit-he.md), 108–109 and 112–113 |
| WMA Standard v2 | ASF .wma, .asf | 2 | 44.1, 48 | — | 128, 192 | Hardware · [sceAudiocodec](../src/modules/codecs/wma.c) in wma.prx | 16-bit format field required. Both rates produced output on PSP |
| ATRAC3 | OMA .oma, .aa3 or RIFF .at3 | 2 | 44.1 | — | 66.15, 104.7375, 132.3 | Hardware · [sceAtracLowLevelDecode](../src/modules/codecs/at3.c) in at3.prx | Unprotected files. [LP4 and LP2](atrac-playback.md#profile-badges) tested with music. 304-byte packets tested with an OMA tone |
| ATRAC3plus | OMA .oma, .aa3 or RIFF .at3 | 2 | 44.1 | — | 352.8 | Hardware · sceAtracLowLevelDecode in at3.prx | Both wrappers tested. Other packet sizes need checks |
| Integer PCM | .wav, including extensible PCM | 1, 2 | 44.1, 48 | 16, 24 | 705.6–2304 uncompressed | Direct PCM · [YAPMP WAV reader](../src/audio/pcm_reader.c) | No compressed decoder. CPU duplicates mono and converts packed 24-bit samples |
| FLAC | .flac | 1, 2 | 44.1, 48 | 16, 24 | Lossless, variable | Software · [libFLAC](../src/modules/codecs/flac.c) in flac.prx | At most 4,608 samples per channel per block |
| ATRAC1 | MiniDisc .aea | 1, 2 | 44.1 | — | 292.2 stereo | Software · [YAPMP ATRAC1](minidisc.md) in at1.prx | Stereo tested. Reader accepts mono |
| Vorbis | Ogg, Matroska, WebM | 2 | 44.1, 48 | — | q3, q4, q5, q7 | Software · [libvorbis / libvorbisfile](vorbis-playback.md) in ogg.prx | Stereo only |
| Opus | Ogg, Matroska, WebM | 1, 2 | 44.1, 48 source examples | — | 48, 128, 192 | Software · [libopus / libopusfile](opus-playback.md) in opus.prx | Badge follows OpusHead. Output is always 48 kHz |
| HE-AAC v2 | .m4a, audio .mp4, ADTS .aac | 2 | 44.1, 48 | — | 32, 40, 48 | Software · [FDK AAC 2.0.3](he-aac-stereo.md) in he2.prx | Reconstructs stereo from a mono core. PSP hardware lost the stereo separation. [Implicit subset](implicit-he.md), 110–111 |
| AAC Main | .m4a, audio .mp4, ADTS .aac | 1, 2 | 44.1, 48 | — | 72, 80, 128, 160 | Software · [FAAD2 2.11.2](aac-main.md) in aac_main.prx | Prediction tested. [ADTS 104 and 106](ffmpeg-aac.md) |
| AAC-LTP | .m4a, audio .mp4, ADTS .aac | 1, 2 | 44.1, 48 | — | 72, 80, 128, 160 | Software · [FAAD2 2.11.2](aac-ltp.md) in aac_main.prx | Long-term prediction tested. [MPEG-4 ADTS 105 and 107](ffmpeg-aac.md) |
| [xHE-AAC (USAC)](xhe-aac.md) | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | exhale preset 5 | Software · FDK AAC in he2.prx | Tested 17-byte configuration, 1,024 samples per packet, no SBR. [Encoded level preserved](xhe-aac.md#why-the-initial-tracks-sounded-quiet) |
| ER AAC Scalable, layer 0 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | See rows 114–117 | Hardware · [YAPMP and sceAudiocodec](aac-scalable.md#er-scalable) in scalable.prx | Four-byte description, optional tools off and protection configuration zero |
| AAC Scalable, layer 0 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | See rows 72–75 | Hardware · [YAPMP packet conversion and sceAudiocodec](aac-scalable.md) in scalable.prx | Experimental. No enhancement layers, TNS, prediction or extra payloads |
| ER AAC-LC, type 17 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | See rows 76–79 | Hardware · [YAPMP packet conversion and sceAudiocodec](er-aac-lc.md) in er_lc.prx | Experimental. Ordinary or VCB11 sections, epConfig 0. No RVLC, HCR, pulse, TNS or gain control |
| AAC-LD, type 23 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | 72, 80, 128, 160 | Software · [FDK AAC 2.0.3](aac-ld.md) in he2.prx | 480 or 512 samples per channel, no optional protection |
| AAC-ELD, type 39 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | 72, 80, 128, 160 | Software · [FDK AAC 2.0.3](aac-eld.md) in he2.prx | 480 or 512 samples per channel, no SBR or extra protection |
| AAC-ELD + SBR | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | 32, 64 | Software · [FDK AAC 2.0.3](aac-eld.md#eld-with-sbr) in he2.prx | 480 or 512 samples per channel, single-rate SBR only. Mono measured about 36 kb/s |
| ER AAC-LTP, type 19 | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | See rows 80–87 | Software · [FAAD2](er-aac-ltp.md) in aac_main.prx | Ordinary or VCB11 sections, epConfig 0, 1,024 samples. Independent windows tested |
| AAC-SSR | .m4a, audio .mp4 | 1, 2 | 44.1, 48 | — | See rows 65–69 | Software · [FAAD2 2.11.2 and YAPMP synthesis](aac-ssr.md) in ssr.prx | Experimental. Long windows only, tested with our own encoder |

The Ogg and Matroska readers inspect the audio track in .ogg, .oga,
.ogv, .ogx, .opus, .mka, .mkv and .webm candidates. A recognized extension
alone does not establish which track is present. Video playback is outside
this table.

## Shared FFmpeg port

The [isolated AAC trial](ffmpeg-aac.md) decoded 13 of 21 inputs with the
expanded FFmpeg module. This table records the regular player. Its ADTS
songs use hardware for LC and HE v1, FDK for HE v2, and FAAD2 for Main and MPEG-4 LTP.

The [FFmpeg 0.8.2 PSP port](ffmpeg-08.md) by RNB_PSP supplies these
[compiled decoders](../src/modules/codecs/ffmpeg.mk) in **ffmpeg.prx**.
The table lists the tested layouts, including separate earlier tests outside
the current album. The adapter accepts one or two channels at 44.1 or 48 kHz.
A question mark means a measurement was not recorded. **Avoid APE playback**
because the PSP produced loud noise. Use trusted local files with this old port.

| Codec and profile | File | Channels tested | kHz tested | Bits | Example kb/s | FFmpeg decoder | Result |
| --- | --- | --- | --- | --- | --- | --- | --- |
| PCM, floating point | .wav | 2 | 44.1 | 32 | 2822.4 | pcm_f32le | [Full clip and automatic advance](ffmpeg-08.md#wav-fallback) |
| PCM, unsigned | .wav | 1 | 48 | 8 | 384 | pcm_u8 | Both output channels matched through the last sample |
| AC-3 | .ac3 | 2 | 44.1, 48 | — | 384 | ac3 | Music played and finished |
| E-AC-3 | .eac3, .ec3 | 2 | 44.1, 48 | — | 256 | eac3 | Music played and finished with .eac3 |
| DTS | .dts | 2 | 44.1, 48 | — | 768 | dca | Stereo music played and finished |
| ALAC | .m4a, audio .mp4 | 2 | 44.1, 48 | 16 | Variable | alac | Music played and finished with .m4a |
| MPEG Layer I | .mp1 | 2 | 44.1, 48 | — | ? | mp1 | Tones only, music unverified |
| MPEG Layer II | .mp2 | 2 | 44.1, 48 | — | 256 | mp2 | Music played and finished |
| WMA Standard v1 | .wma, .asf | 2 | 44.1, 48 | — | 96 | wmav1 | Music finished, one frame difference from desktop |
| WMA Pro | .wma, .asf | 1 | 44.1, 48 | — | ? | wmapro | Silence only, music unverified |
| WMA Voice | .wma, .asf | ? | 16 | — | ? | wmavoice | **Unsupported**. No overlap between reader and decoder rates |
| MLP | .mlp | 2 | 44.1, 48 | ? | Variable | mlp | Music played and finished |
| Dolby TrueHD | .thd, .truehd | 2 | 44.1, 48 | ? | Variable | truehd | Music finished with .thd, sometimes slow to start |
| TTA | .tta | 2 | 44.1, 48 | ? | Variable | tta | Partial. End error stops automatic advance |
| WavPack | .wv | 2 | 44.1, 48 | ? | ? | wavpack | Partial. Choppy playback and end error |
| Musepack SV7 | .mpc | 2 | 44.1, 48 | — | ? | mpc7 | Partial. End error |
| Musepack SV8 | .mpc | 2 | 44.1, 48 | — | ? | mpc8 | Partial. End error |
| Monkey’s Audio | .ape | 2 | 44.1, 48 | ? | Variable | ape | **Unusable. Severe hiss despite a normal finish status** |

## Unsupported files

The [header checks](../src/audio/audio_format.c) can mark a known mismatch
**Unsupported** and skip it in the queue. Some other limitations only appear
when opening or decoding the song. An untested combination remains unverified.

| Codec or file | Unsupported case | Format Battery |
| --- | --- | --- |
| MP3 | MPEG-2 or 2.5 Layer III | 44 remains blocked in the player. [Isolated lower-rate tests](ffmpeg-08.md#lower-rate-mp3-check) passed |
| WAV | Other rates, surround, 32-bit integer, 64-bit float or compressed data | 46 tests 96 kHz |
| FLAC | Outside the rates, depths, channels or block limit above | 06, 47 |
| PCM in other files | .aif, .aiff, .aifc, .caf, .au, .pcm, .wave | 07, 08 |
| AAC and related wrappers | .m4b, .adif, .adts, .latm, .loas, .3gp | ADTS with LC, verified implicit HE, Main or MPEG-4 LTP uses the .aac suffix |
| Other known suffixes | .amr, .dsf, .dff | No decoder selected |
| WMA Lossless | ASF format tag 0x0163 | No decoder in this build |
| WMA Voice | Speech rates outside the shared reader's range | See the [separate checks](ffmpeg-08.md#individual-file-checks) |

## Format Battery by track

This snapshot covers **124 tracks**. The [recipe](../tests/fixtures/mixed.tsv)
expects 118 to play and six to be skipped. The [test record](format-battery.md#verification)
explains retries. The table combines the **current route** with **recorded
results** from several builds. An output check counts audio submitted to the
driver. It cannot confirm sound quality or that a whole song finished.

- **Ch** is the channel count after reconstructing stereo where applicable.
  HE-AAC v1 rows 49–52 and 112–113 carry one channel even when a desktop decoder
  duplicates it. The kHz column shows the file's rate. Row 17 stores 44.1
  in OpusHead and decodes at 48.
- **Setting** gives the encoder target in kb/s, a quality preset or a storage
  mode. Rows 96–99 use [480 pairs per packet](aac-eld.md#short-packets) and rows 88–95 use 512. For ELD with SBR, 100 and 103 use 512 and 101 and 102 use 480. MP3 V2 and V4 are variable bitrate settings. Vorbis uses quality
  levels. HE rows marked “sync” signal the extension after the AAC core.
  For 108–113, payload kb/s excludes seven ADTS header bytes per packet
  and uses 2,048 output pairs per encoded packet. File kb/s uses total
  file bytes and desktop decoded duration, including any timing edits.
- **Stream** is the bitrate reported by ffprobe for the audio stream in kb/s.
  It may be nominal. For rows 72–87 and 114–117, the stream rate comes directly from
  the compressed payload size divided by packet duration. A missing
  measurement appears as ?. **File** is average
  kb/s including tags and container overhead, calculated from file size and
  duration in the private manifest. For example, row 71 has 44,100 samples/s
  × 1 channel × 16 bits = 705.6 kb/s of audio. The whole WAV averages 705.7.
- **Decoder** names the current route. HW means PSP hardware, SW means a
  dedicated software decoder. FFmpeg uses the shared port. **Emu / PSP**
  records PPSSPP first and the PSP-3000 second. “Out” means output observed,
  “None” means no output observed and “Skip” means no decoder opened.
  Row 35 originally produced mono on hardware. The later [stereo tests](he-aac-stereo.md)
  used rows 53–56. Row 35 still needs an independent stereo retest.

| # | Codec / profile | File | Ch | kHz | Bits | Setting | Stream | File kb/s | Decoder | Emu / PSP |
| ---: | --- | --- | ---: | ---: | ---: | --- | ---: | ---: | --- | --- |
| 01 | MP3 MPEG-1 | .mp3 | 2 | 44.1 | — | 128 CBR | 128 | 128.4 | HW sceMp3 | Out / Out |
| 02 | FLAC | .flac | 2 | 44.1 | 24 | lossless | ? | 1038.4 | SW libFLAC | Out / Out |
| 03 | Opus | .opus | 2 | 48 | — | 128 | ? | 136.3 | SW libopus | Out / Out |
| 04 | FLAC | .flac | 1 | 48 | 16 | lossless | ? | 491.3 | SW libFLAC | Out / Out |
| 05 | PCM float | .wav | 2 | 44.1 | 32 | float | 2822.4 | 2822.5 | FFmpeg pcm_f32le | Out / Out |
| 06 | FLAC | .flac | 2 | 96 | 24 | lossless | ? | 2621.0 | Unsupported | Skip / Skip |
| 07 | PCM | .aiff | 2 | 44.1 | 16 | integer | 1411.2 | 1411.2 | Unsupported | Skip / Skip |
| 08 | PCM | .caf | 1 | 48 | 16 | integer | 768 | 768.1 | Unsupported | Skip / Skip |
| 09 | PCM | .wav | 1 | 44.1 | 24 | integer | 1058.4 | 1058.5 | Direct PCM | Out / Out |
| 10 | AAC-LC | .m4a | 2 | 44.1 | — | 192 | 196.4 | 198.2 | HW sceAudiocodec | Out / Out |
| 11 | ATRAC3 LP2 | .oma | 2 | 44.1 | — | fixed | 132.3 | 132.3 | HW sceAtrac | Out / Out |
| 12 | Vorbis | .ogg | 2 | 48 | — | q5 | 160 | 155.2 | SW libvorbis | Out / Out |
| 13 | WMA v2 | .wma | 2 | 44.1 | — | 128 | 128 | 138.8 | HW sceAudiocodec | None / Out |
| 14 | MP3 MPEG-1 | .mp3 | 2 | 48 | — | 320 CBR | 320 | 321.1 | HW sceMp3 | None / Out |
| 15 | MP3 MPEG-1 | .mp3 | 1 | 44.1 | — | 64 CBR | 64 | 64.2 | HW sceMp3 | Out / Out |
| 16 | FLAC | .flac | 2 | 44.1 | 16 | lossless | ? | 1008.3 | SW libFLAC | Out / Out |
| 17 | Opus | .ogg | 1 | 44.1 | — | 48 | ? | 50.6 | SW libopus | Out / Out |
| 18 | FLAC | .flac | 2 | 48 | 24 | lossless | ? | 1702.0 | SW libFLAC | Out / Out |
| 19 | PCM | .wav | 2 | 44.1 | 16 | integer | 1411.2 | 1411.3 | Direct PCM | Out / Out |
| 20 | AAC-LC | .aac | 1 | 48 | — | 64 | 67.5 | 67.2 | HW sceAudiocodec | Out / Out |
| 21 | ATRAC3plus | .at3 | 2 | 44.1 | — | fixed | 352.8 | 352.8 | HW sceAtrac | Out / Out |
| 22 | Vorbis | .mka | 2 | 44.1 | — | q3 | ? | 111.6 | SW libvorbis | Out / Out |
| 23 | WMA v2 | .wma | 2 | 48 | — | 192 | 192 | 201.6 | HW sceAudiocodec | None / Out |
| 24 | MP3 MPEG-1 | .mp3 | 2 | 44.1 | — | V2 | 200.5 | 200.9 | HW sceMp3 | Out / Out |
| 25 | HE-AAC v1 | .m4a | 2 | 44.1 | — | 64 | 64.1 | 65.4 | HW sceAudiocodec | Out / Out |
| 26 | PCM | .wav | 1 | 48 | 16 | integer | 768 | 768.1 | Direct PCM | Out / Out |
| 27 | Opus | .webm | 2 | 48 | — | 192 | ? | 203.2 | SW libopus | Out / Out |
| 28 | ALAC | .m4a | 2 | 44.1 | 16 | lossless | 913.4 | 914.1 | FFmpeg alac | Out / Out |
| 29 | PCM | .wav | 2 | 48 | 24 | integer | 2304 | 2304.1 | Direct PCM | Out / Out |
| 30 | AAC-LC | .mp4 | 1 | 44.1 | — | 96 | 98.5 | 100.3 | HW sceAudiocodec | Out / Out |
| 31 | ATRAC1 | .aea | 2 | 44.1 | — | fixed | 292 | 293.0 | SW YAPMP | Out / Out |
| 32 | Vorbis | .oga | 2 | 44.1 | — | q7 | 224 | 217.5 | SW libvorbis | Out / Out |
| 33 | WMA v1 | .wma | 2 | 44.1 | — | 96 | 96 | 111.8 | FFmpeg wmav1 | Out / Out |
| 34 | MP3 MPEG-1 | .mp3 | 2 | 48 | — | V4 | 167.1 | 167.5 | HW sceMp3 | None / Out |
| 35 | HE-AAC v2 | .mp4 | 2 | 48 | — | 40 | 40.1 | 41.4 | SW FDK AAC | Out / Out (old) |
| 36 | FLAC | .flac | 1 | 44.1 | 24 | lossless | ? | 554.3 | SW libFLAC | Out / Out |
| 37 | AC-3 | .ac3 | 2 | 48 | — | 384 | 384 | 384.0 | FFmpeg ac3 | Out / Out |
| 38 | MP2 | .mp2 | 2 | 44.1 | — | 256 | 256 | 256.0 | FFmpeg mp2 | Out / Out |
| 39 | DTS | .dts | 2 | 48 | — | 768 | 768 | 768.0 | FFmpeg dca | Out / Out |
| 40 | AAC-LC | .aac | 2 | 44.1 | — | 128 | 127.6 | 134.0 | HW sceAudiocodec | Out / Out |
| 41 | ATRAC3plus | .oma | 2 | 44.1 | — | fixed | 352.8 | 352.8 | HW sceAtrac | Out / Out |
| 42 | Vorbis | .webm | 2 | 48 | — | q4 | ? | 128.2 | SW libvorbis | Out / Out |
| 43 | E-AC-3 | .eac3 | 2 | 48 | — | 256 | 256 | 256.0 | FFmpeg eac3 | Out / Out |
| 44 | MP3 MPEG-2 | .mp3 | 1 | 22.05 | — | 48 CBR | 48 | 48.3 | Unsupported | Skip / Skip |
| 45 | PCM | .wav | 1 | 48 | 8 | integer | 384 | 384.1 | FFmpeg pcm_u8 | Out / Out |
| 46 | PCM | .wav | 2 | 96 | 24 | integer | 4608 | 4608.1 | Unsupported | Skip / Skip |
| 47 | FLAC | .flac | 2 | 32 | 16 | lossless | ? | 766.7 | Unsupported | Skip / Skip |
| 48 | MP3 MPEG-1 | .mp3 | 2 | 44.1 | — | 320 CBR | 320 | 321.0 | HW sceMp3 | Out / Out |
| 49 | HE-AAC v1 | .m4a | 1 | 44.1 | — | 40 | 40.1 | 41.3 | HW sceAudiocodec | Out / Out |
| 50 | HE-AAC v1 | .mp4 | 1 | 48 | — | 48 sync | 48.1 | 49.4 | HW sceAudiocodec | Out / Out |
| 51 | HE-AAC v1 | .mp4 | 1 | 44.1 | — | 40 sync | 40.1 | 41.3 | HW sceAudiocodec | Out / Out |
| 52 | HE-AAC v1 | .m4a | 1 | 48 | — | 48 | 48.1 | 49.4 | HW sceAudiocodec | Out / Out |
| 53 | HE-AAC v2 | .m4a | 2 | 44.1 | — | 32 | 32.1 | 33.3 | SW FDK AAC | Out / Out |
| 54 | HE-AAC v2 | .mp4 | 2 | 48 | — | 48 sync | 48.1 | 49.5 | SW FDK AAC | Out / Out |
| 55 | HE-AAC v2 | .mp4 | 2 | 44.1 | — | 32 sync | 32.1 | 33.4 | SW FDK AAC | Out / Out |
| 56 | HE-AAC v2 | .m4a | 2 | 48 | — | 48 | 48.1 | 49.5 | SW FDK AAC | Out / Out |
| 57 | AAC Main | .m4a | 2 | 44.1 | — | 128 | 132.1 | 133.9 | SW FAAD2 | Out / Out |
| 58 | AAC Main | .mp4 | 2 | 48 | — | 160 | 164.1 | 166.1 | SW FAAD2 | Out / Out |
| 59 | AAC Main | .mp4 | 1 | 44.1 | — | 72 | 73.5 | 75.2 | SW FAAD2 | Out / Out |
| 60 | AAC Main | .m4a | 1 | 48 | — | 80 | 80.4 | 82.3 | SW FAAD2 | Out / Out |
| 61 | AAC-LTP | .m4a | 2 | 44.1 | — | 128 | 125.5 | 127.3 | SW FAAD2 | Out / Out |
| 62 | AAC-LTP | .mp4 | 2 | 48 | — | 160 | 157.3 | 159.3 | SW FAAD2 | Out / Out |
| 63 | AAC-LTP | .mp4 | 1 | 44.1 | — | 72 | 69.6 | 71.5 | SW FAAD2 | Out / Out |
| 64 | AAC-LTP | .m4a | 1 | 48 | — | 80 | 77.3 | 79.2 | SW FAAD2 | Out / Out |
| 65 | AAC-SSR | .m4a | 2 | 44.1 | — | long | 504.1 | 505.8 | SW FAAD2 + YAPMP | Out / Out |
| 66 | AAC-SSR | .mp4 | 2 | 48 | — | long | 548.4 | 550.2 | SW FAAD2 + YAPMP | Out / Out |
| 67 | AAC-SSR | .mp4 | 1 | 44.1 | — | long | 252.6 | 254.3 | SW FAAD2 + YAPMP | Out / Out |
| 68 | AAC-SSR | .m4a | 1 | 48 | — | long | 274.2 | 276.1 | SW FAAD2 + YAPMP | Out / Out |
| 69 | AAC-SSR | .m4a | 2 | 44.1 | — | long | 504.3 | 506.0 | SW FAAD2 + YAPMP | Out / Out |
| 70 | PCM | .wav | 2 | 44.1 | 16 | integer | 1411.2 | 1411.3 | Direct PCM | Out / Out |
| 71 | PCM | .wav | 1 | 44.1 | 16 | integer | 705.6 | 705.7 | Direct PCM | Out / Out |
| 72 | AAC Scalable | .m4a | 2 | 44.1 | — | layer 0 | 504.3 | 505.3 | HW sceAudiocodec | Out / Out |
| 73 | AAC Scalable | .mp4 | 2 | 48 | — | layer 0 | 547 | 548.2 | HW sceAudiocodec | Out / Out |
| 74 | AAC Scalable | .mp4 | 1 | 44.1 | — | layer 0 | 251.6 | 252.9 | HW sceAudiocodec | Out / Out |
| 75 | AAC Scalable | .m4a | 1 | 48 | — | layer 0 | 274.6 | 276.1 | HW sceAudiocodec | Out / Out |
| 76 | ER AAC-LC | .m4a | 2 | 44.1 | — | VCB11 | 504.7 | 506.3 | HW sceAudiocodec | Out / Out |
| 77 | ER AAC-LC | .mp4 | 2 | 48 | — | ordinary | 548.2 | 550.0 | HW sceAudiocodec | Out / Out |
| 78 | ER AAC-LC | .mp4 | 1 | 44.1 | — | ordinary | 251.6 | 253.2 | HW sceAudiocodec | Out / Out |
| 79 | ER AAC-LC | .m4a | 1 | 48 | — | VCB11 | 274.8 | 276.5 | HW sceAudiocodec | Out / Out |
| 80 | ER AAC-LTP | .m4a | 2 | 44.1 | — | 128 | 125.0 | 126.7 | SW FAAD2 | Out / Out |
| 81 | ER AAC-LTP | .mp4 | 2 | 48 | — | 160 | 157.3 | 159.0 | SW FAAD2 | Out / Out |
| 82 | ER AAC-LTP | .mp4 | 1 | 44.1 | — | 72 | 69.0 | 70.6 | SW FAAD2 | Out / Out |
| 83 | ER AAC-LTP | .m4a | 1 | 48 | — | 80 | 77.0 | 78.7 | SW FAAD2 | Out / Out |
| 84 | ER AAC-LTP | .m4a | 2 | 44.1 | — | 192 VCB11 | 150.0 | 151.6 | SW FAAD2 | Out / Out |
| 85 | ER AAC-LTP | .mp4 | 2 | 48 | — | 192 VCB11 | 163.8 | 165.5 | SW FAAD2 | Out / Out |
| 86 | ER AAC-LTP | .mp4 | 1 | 44.1 | — | 96 VCB11 | 74.2 | 75.8 | SW FAAD2 | Out / Out |
| 87 | ER AAC-LTP | .m4a | 1 | 48 | — | 96 VCB11 | 80.4 | 82.1 | SW FAAD2 | Out / Out |
| 88 | AAC-LD | .m4a | 2 | 44.1 | — | 128 | 128.2 | 131.3 | SW FDK | Out / Out |
| 89 | AAC-LD | .mp4 | 2 | 48 | — | 160 | 160.1 | 163.6 | SW FDK | Out / Out |
| 90 | AAC-LD | .mp4 | 1 | 44.1 | — | 72 | 72.1 | 75.3 | SW FDK | Out / Out |
| 91 | AAC-LD | .m4a | 1 | 48 | — | 80 | 80.1 | 83.5 | SW FDK | Out / Out |
| 92 | AAC-ELD | .m4a | 2 | 44.1 | — | 128 | 128.2 | 131.3 | SW FDK | Out / Out |
| 93 | AAC-ELD | .mp4 | 2 | 48 | — | 160 | 160.2 | 163.5 | SW FDK | Out / Out |
| 94 | AAC-ELD | .mp4 | 1 | 44.1 | — | 72 | 72.2 | 75.3 | SW FDK | Out / Out |
| 95 | AAC-ELD | .m4a | 1 | 48 | — | 80 | 80.2 | 83.5 | SW FDK | Out / Out |
| 96 | AAC-LD | .m4a | 2 | 44.1 | — | 128 | 128.2 | 131.5 | SW FDK | Out / Out |
| 97 | AAC-LD | .mp4 | 1 | 48 | — | 80 | 80.1 | 83.7 | SW FDK | Out / Out |
| 98 | AAC-ELD | .mp4 | 1 | 44.1 | — | 72 | 72.1 | 75.4 | SW FDK | Out / Out |
| 99 | AAC-ELD | .m4a | 2 | 48 | — | 160 | 160.2 | 163.7 | SW FDK | Out / Out |
| 100 | AAC-ELD + SBR | .m4a | 2 | 44.1 | — | 64 | 64.1 | 67.2 | SW FDK | Out / Out |
| 101 | AAC-ELD + SBR | .mp4 | 2 | 48 | — | 64 | 64.1 | 67.7 | SW FDK | Out / Out |
| 102 | AAC-ELD + SBR | .mp4 | 1 | 44.1 | — | 32 | 36.1 | 39.4 | SW FDK | Out / Out |
| 103 | AAC-ELD + SBR | .m4a | 1 | 48 | — | 32 | 36.0 | 39.4 | SW FDK | Out / Out |
| 104 | AAC Main | .aac | 2 | 44.1 | — | 128 | 128.7 | 131.1 | SW FAAD2 | Out / Out |
| 105 | AAC-LTP | .aac | 2 | 48 | — | 160 | 157.0 | 159.8 | SW FAAD2 | Out / Out |
| 106 | AAC Main | .aac | 1 | 48 | — | 80 | 80.6 | 83.2 | SW FAAD2 | Out / Out |
| 107 | AAC-LTP | .aac | 1 | 44.1 | — | 72 | 69.5 | 72.0 | SW FAAD2 | Out / Out |
| 108 | HE-AAC v1 implicit | .aac | 2 | 44.1 | — | 64 | 62.8 | 64.0 | HW sceAudiocodec | Out / Out |
| 109 | HE-AAC v1 implicit | .m4a | 2 | 48 | — | 80 | 80.1 | 81.6 | HW sceAudiocodec | Out / Out |
| 110 | HE-AAC v2 implicit | .m4a | 2 | 44.1 | — | 40 | 40.0 | 41.4 | SW FDK | Out / Out |
| 111 | HE-AAC v2 implicit | .aac | 2 | 48 | — | 48 | 46.7 | 48.0 | SW FDK | Out / Out |
| 112 | HE-AAC v1 implicit | .aac | 1 | 44.1 | — | 40 | 38.8 | 40.0 | HW sceAudiocodec | Out / Out |
| 113 | HE-AAC v1 implicit | .m4a | 1 | 48 | — | 48 | 48.0 | 49.4 | HW sceAudiocodec | Out / Out |
| 114 | ER AAC Scalable | .m4a | 2 | 44.1 | — | layer 0 | 501.3 | 502.9 | HW sceAudiocodec | Out / Out |
| 115 | ER AAC Scalable | .mp4 | 2 | 48 | — | layer 0 | 547.2 | 549.0 | HW sceAudiocodec | Out / Out |
| 116 | ER AAC Scalable | .mp4 | 1 | 44.1 | — | layer 0 | 249.9 | 251.5 | HW sceAudiocodec | Out / Out |
| 117 | ER AAC Scalable | .m4a | 1 | 48 | — | layer 0 | 274.3 | 276.0 | HW sceAudiocodec | Out / Out |
| 118 | xHE-AAC | .m4a | 2 | 44.1 | — | exhale 5 | 135.2 | 136.9 | SW FDK | Out / Out |
| 119 | xHE-AAC | .mp4 | 2 | 48 | — | exhale 5 | 139.3 | 141.2 | SW FDK | Out / Out |
| 120 | xHE-AAC | .mp4 | 1 | 44.1 | — | exhale 5 | 68.1 | 69.9 | SW FDK | Out / Out |
| 121 | xHE-AAC | .m4a | 1 | 48 | — | exhale 5 | 68.6 | 70.5 | SW FDK | Out / Out |
| 122 | ATRAC3 LP4 | .oma | 2 | 44.1 | — | LP4 | 66.15 | 66.2 | HW sceAtrac | Out / Out |
| 123 | ATRAC3 LP4 | .at3 | 2 | 44.1 | — | LP4 | 66.144 | 66.2 | HW sceAtrac | Out / Out |
| 124 | ATRAC3 LP2 | .at3 | 2 | 44.1 | — | 132k | 132.296 | 132.3 | HW sceAtrac | Out / Out |
