# ER AAC-LTP in M4A and audio MP4

Play Bouto on row 80 of [Format Battery](format-battery.md). The ER-LTP
badge identifies the file and the chip shows that the main CPU is working.
Long-term prediction lets the encoder refer back to part of a note that
has already played. The decoder keeps a short history to reconstruct it.
ER stands for error resilient. It also changes how a packet identifies
its channels, even when the extra protection tools are off.

## Scope

The player accepts MPEG-4 Audio Object Type 19 with 1,024 samples per
channel per packet, in a single audio track. The three configuration bytes
must specify a matching clock, one or two channels, no core dependency,
extensionFlag set and epConfig zero. The first resilience flag can be
set for VCB11. The other two flags must be clear.
The parser accepts zero padding only. An unsupported resilience flag
shows Unsupported before the player reserves the decoder's memory.

**What changes on row 84?** Each group of frequencies has a number
telling the decoder which table to use for the sound. A table is called
a codebook. A virtual codebook reuses book 11 and adds a limit on how
large a decoded value may be. In row 84, book 31 limits a magnitude to
2,047. The section number now needs five bits. Ignoring the extra bit
would cause the decoder to misread the rest of the packet.

The recordings used independent windows for the two ears. This means
each ear carries its own timing and prediction instructions. Shared
windows are unverified. The fixture generator refuses them because their
instructions would need moving during conversion. This restriction on
the generator does not screen packets in the player. See the
[MPEG-4 Audio specification](https://csclub.uwaterloo.ca/~pbarfuss/ISO14496-3-2009.pdf),
subpart 4, table 4.19 and the channel element syntax.

## Function review

Try comparing rows 76 and 80. Both are 44.1 kHz stereo M4A files.
The first five bits of the description select different decoders.

```mermaid
flowchart TD
  A[Read the track description] --> B{Audio object type}
  B -->|17| C[ER LC adapter and PSP hardware]
  B -->|19| D{Ordinary or VCB11 only?}
  D -->|No| E[Show Unsupported]
  D -->|Yes| F[Load aac_main.prx on demand]
  F --> G[Initialize FAAD2 with three bytes]
  G --> H[Read packet and use earlier sound for predicted bands]
  H --> I[Submit a stereo block]
  I -->|More music| H
  I -->|End or stop| J[Join worker and release prediction history]
```

1. [aac_profile](aac-playback.md#aac_profile) reads `9a 11 00` for row 80.
   The first five bits are `10011`, or 19. Row 84 ends in `80`.
   Try the mask in the reader. `80 & 7f` in hexadecimal gives zero,
   so playback can proceed. `c0 & 7f` leaves `40`, which requests
   reversible scale coding. This build rejects that combination.
   [m4a_header](aac-playback.md#m4a_header) passes the failure to Browse.
2. [open_aac](playback-review.md#open_aac) selects the existing
   `codecs/aac_main.prx`. The PSP-3000 previously rejected the first
   predicted packet of [ordinary LTP](aac-ltp.md#follow-one-packet) at
   both rates. Restoring ordinary AAC framing would still leave those
   prediction instructions. This increment used that result to choose
   FAAD2. It did not repeat the firmware probe with type 19.
3. [module_start](aac-main.md#module_start) reconstructs the three
   configuration bytes from the profile, rate and channel count and passes them to FAAD2. Ordinary LTP still gets two bytes.
   [main_packet](aac-main.md#main_packet) supplies the next speaker bank.
   For mono it copies the last sample first so duplicating sample zero
   cannot overwrite sample one. [module_stop](aac-main.md#module_stop)
   joins the private worker before freeing the history. The existing
   512 KiB heap, 64 KiB stack and initialization guard are unchanged.
   The [FAAD2 distribution review](aac-main.md#distribution-review-required)
   still applies.
4. [song_uses_cpu](003-now-playing.md#song_uses_cpu) chooses the chip.
   [song_badges](003-now-playing.md#song_badges) uses separate normal and
   selected 28 × 6 pictures on the existing menu sheet. At x = 432 they
   occupy rows 48–53 and 54–59. [prepare_info](song-information.md#prepare_info)
   reads the full name from either dictionary.

### Why this fits the current player

The existing [FAAD2 source](../src/third_party/faad2-2.11.2.tar.gz)
already reads the section flag in `libfaad/syntax.c` and checks the
magnitude in `libfaad/huffman.c`. The new internal profile preserves that
flag until the module opens. Both variants use the same localized
description and theme artwork. No new thread, buffer or module is needed.
The PSP module also contains code for reversible scale factors and
reordered spectral data. Its presence alone tells us nothing about
how it handles damaged packets. In addition, `libfaad/mp4.c` explicitly
rejects nonzero epConfig. See the [deferred work](../TODO.md#deferred-aac-work).

## Making the test recordings

Use the [FAAC 1.28 LTP encoder](aac-ltp.md#recreate-the-encoder) and
NumPy. Thanks to the FAAC contributors for the encoder and the FAAD2
contributors for the decoder. [encode](format-battery.md#encode) takes
the same 20 seconds of each local WAV as the rest of the album.
[er_ltp_packets](aac-scalable.md#er_ltp_packets) drops FAAC's fill text,
the ordinary element identifier and the end marker. For independent
windows the delay, gain and predicted bands stay in place.
[configuration](aac-scalable.md#configuration) and
[write_packet_movie](aac-scalable.md#write_packet_movie) write type 19
and the packet boundaries. [inspect](format-battery.md#inspect) calls
[inspect_scalable](aac-scalable.md#inspect_scalable) to confirm actual
prediction in the first channel of the completed file.

| Row | Track | Container | Channels | Hz | Target kb/s | Predicted packets / total |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 80 | Bouto | M4A | 2 | 44100 | 128 | 228 / 863 |
| 81 | Shinkai | MP4 | 2 | 48000 | 160 | 258 / 939 |
| 82 | Yuseiboushi | MP4 | 1 | 44100 | 72 | 98 / 863 |
| 83 | Kotonoha | M4A | 1 | 48000 | 80 | 314 / 939 |
| 84 | Taikutsuwo Saienshinaide | M4A | 2 | 44100 | 192 | 70 / 863 |
| 85 | Yoruwahonoka | MP4 | 2 | 48000 | 192 | 125 / 939 |
| 86 | Heikousen | MP4 | 1 | 44100 | 96 | 259 / 863 |
| 87 | Ao No Waltz | M4A | 1 | 48000 | 96 | 335 / 939 |

### Recording the band boundaries

Rows 84–87 use a second copy of the same PC encoder. Run this in a
shell at the root of the FAAC 1.28 source tree. It prints each section's
start bit, length field width and first bit after the section. The new
executable lives outside the source tree. Keep the shell variable set
when returning to the project to run the [album builder](format-battery.md#encode).

```sh
out=$(mktemp -d)
sed -e 's/unsigned int objectType = LOW;/unsigned int objectType = LTP;/' \
    -e 's/unsigned int mpegVersion = MPEG2;/unsigned int mpegVersion = MPEG4;/' \
    frontend/main.c > "$out"/ltp-encoder.c
sed -e '1i#include <stdio.h>' \
    -e '/bits += SortBookNumbers(coderInfo, bitStream, writeFlag);/i\    if (writeFlag) printf("BOOK %d %d ", (int)bitStream->numBit, coderInfo->block_type == ONLY_SHORT_WINDOW ? 3 : 5);' \
    -e '/bits += SortBookNumbers(coderInfo, bitStream, writeFlag);/a\    if (writeFlag) printf("%d\\n", (int)bitStream->numBit);' libfaac/bitstream.c > "$out"/trace-bits.c
cc -O2 -std=gnu99 -fcommon -Iinclude -iquote frontend -iquote libfaac -DHAVE_STDINT_H -DHAVE_INTTYPES_H -DHAVE_GETOPT_H -DHAVE_STRCASECMP -DHAVE_UNISTD_H -DPACKAGE_VERSION='"1.28"' $(find libfaac -name '*.c' ! -name 'bitstream.c'|sort) "$out"/trace-bits.c "$out"/ltp-encoder.c frontend/input.c -lm -o "$out"/faac-map
export FAAC_LTP_MAP="$out/faac-map"
```

[resilient_sections](aac-scalable.md#resilient_sections) converts
`1011 010` in a short window into `11111 11111`. The input says that
two bands share book 11. Each output book represents one band so no
length is needed. The right ear is rewritten first to avoid moving
the start of the second ear before using its position. The fixture
writer assumes book 31 can carry the original values. Repeat the
decoded sample comparison for new material to catch values over the
limit. The generator refuses a recording that uses no virtual books.

## Verification

The first checks cover ordinary sections on rows 80–83.

- **PC.** Run `python3 -B tests/check-er-ltp.py` for framing and rejection
  checks. In a separate comparison FAAD2 2.11.2 with SBR disabled, matching
  the PSP build, decoded both the original type 4 packets and the type 19
  packets extracted from each finished file. The output matched byte for
  byte for all four recordings. An initial desktop library with different
  build options rejected the first mono packet. The matching library
  passed both mono files. The Scalable and ER LC host checks also passed.
- **Packages.** The development and standalone package checks passed.
  All eight ER-LTP drawings matched the theme pixels after RGB565 packing.
  The installed v0.3 was left unchanged.
- **PPSSPP.** All four clips played through the muted check. The Spanish
  player showed CPU in the details, blocked an unsupported configuration
  and could play and pause a valid song afterward. The ordinary LTP
  regression checked pitch, channels and unloading at both rates.
- **PSPLink.** The four test recordings matched the local files byte for
  byte after transfer. Each opened once and advanced automatically during
  a muted run. A separate run with playback stopped showed both badge
  states, MONO for 82 and 83, CPU in the details and Unsupported on a
  temporary copy with the reversible scale flag set. Pressing Cross on
  that copy left playback idle. It was removed after verification.

The following checks cover VCB11 on rows 84–87.

- **PC.** Compared the original LTP packets with all 3,604 converted
  packets using the same FAAD2 build. Both decodes produced identical
  PCM samples. The host tests cover short and long length fields,
  truncated sections, missing encoder positions and an empty band map.
- **Packages.** Built and checked development and standalone packages.
  The installed player remains v0.3. The new variant uses the existing
  ER-LTP labels and icons in both builds.
- **PPSSPP.** All four tracks finished with no late blocks. Spanish
  Browse rejected a temporary `9a 11 c0` file and playback could still
  pause on a valid track. Rows 76, 77, 80 and 83 also played through.
- **PSPLink.** All four copies matched the PC files. During muted playback
  each opened once and advanced without late blocks. A separate English
  check showed the correct badges and channel counts, with CPU listed
  in Song information. Cross on the unsupported copy left the player
  Ready. The copy was removed after comparing its bytes. A shorter run
  also produced audio frames on each of rows 76 through 80.

The counters measure accepted stereo pairs, including duplicated mono.
The first packet primes FAAD2. For row 80 the remaining 862 packets
give 862 × 1,024 = 882,688 pairs. The gap measures the time after one
driver call returned until the next submission. Every measured gap
was shorter than one 21.33 or 23.22 ms block.

| Row | PPSSPP pairs | PSP-3000 pairs | Longest PSP gap |
| --- | ---: | ---: | ---: |
| 80 | 882688 | 882688 | 6.746 ms |
| 81 | 960512 | 960512 | 6.348 ms |
| 82 | 882688 | 882688 | 3.846 ms |
| 83 | 960512 | 960512 | 4.563 ms |
| 84 | 882688 | 882688 | 7.885 ms |
| 85 | 960512 | 960512 | 6.336 ms |
| 86 | 882688 | 882688 | 4.544 ms |
| 87 | 960512 | 960512 | 3.804 ms |

These timings do not measure CPU load or battery drain.
An independently encoded ER recording, other resilience tools, resume
after sleep and installed standalone playback remain unverified.

## Listener feedback

The listener reported that rows 80–83 sounded good in the regular
player on their PSP-3000 with the system volume meter.

In the separate listening run for rows 84–87 the listener reported that
all four sounded good on the PSP-3000. The regular player used physical
controls and the system volume reader.
