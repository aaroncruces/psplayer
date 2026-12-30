# Low-delay AAC in M4A and audio MP4

Play Gunjo Sanka on row 88 of [Format Battery](format-battery.md).
The badge says AAC-LD and the small chip tells you the CPU is decoding.
LD stands for low delay. The song sends the decoder a shorter piece
of sound each time. At 48 kHz a packet lasts about 10.67 ms, so the
worker has to supply the speakers twice as often as for AAC-LC.

## Which recordings play

One audio track, type 23, 44.1 or 48 kHz, mono or stereo, 480 or 512
samples per channel and no extra protection. See the [short packet
review](aac-eld.md#short-packets) for rows 96 and 97. The rate shown on screen comes from the file.

The [firmware check](he-aac.md) used separate generated tones and an
AAC-LC control at each rate. Raw trials used the original LD payload.
The framed trials added a test header because the firmware's ADTS
path has no profile field large enough to describe type 23. PPSSPP
produced no LD output. The PSP returned 4,096 bytes for the LC control
and rejected the first LD packet with `0x807f00fd` for both channel
counts at both rates. This describes the modes tested on this PSP.

The existing `codecs/he2.prx` contains FDK AAC 2.0.3. It already knows
how to decode LD. We kept its filename, 1 MiB private heap, 64 KiB worker
stack and two 8 KiB speaker banks. Only the selected song owns them.
Switching to MP3 releases them. No additional decoder library is required.

## Function review

```mermaid
flowchart TD
    A[Read the M4A or MP4 track] --> B{Type 23 and supported layout?}
    B -->|Type 23 with other flags| C[Show Unsupported]
    B -->|480 or 512 samples per channel| D[Position packet and size cursors]
    D --> E[Load he2.prx and configure FDK]
    E --> F[Decode a packet into the free bank]
    F --> G{Output matches the header?}
    G -->|No| H[Stop without submitting this block]
    G -->|Mono| I[Copy each value to both speakers]
    G -->|Stereo| J[Submit the decoded pairs]
    I --> J
    J -->|More sound| F
    J -->|End| K[Drain output and unload]
```

1. [aac_profile](aac-playback.md#aac_profile) reads `ba 11 00` on row 88.
   Its first five bits are 10111, or 23. Changing 11 to 15 in hexadecimal
   sets the shorter frame flag. The reader reports Unsupported before
   loading the module. [m4a_header](aac-playback.md#m4a_header) carries
   that result back to the list.
2. [open_aac](playback-review.md#open_aac) calculates the first packet.
   For ten seconds at 44,100 Hz the worker skips 441,000 ÷ 512, rounded
   down to 861 packets. The next packet begins at sample 440,832.
   The ordinary LC divisor would skip only 430 packets and play from
   approximately five seconds. This calculation applies when a caller
   supplies an elapsed time in RAM. An ordinary launch ignores old
   seconds fields in the session file.
3. [module_start](he-aac-stereo.md#module_start) rebuilds the three
   bytes and starts the existing FDK worker. A failed configuration
   closes the decoder and allocator before returning to the loader.
4. [decode_packet](he-aac-stereo.md#decode_packet) checks the number of
   channels, samples and rate. For row 90, imagine three values A, B, C.
   Copying C to slots 4 and 5 first leaves B intact. B then fills slots
   2 and 3, and A fills 0 and 1. The driver gets A A B B C C.
   Only bytes 0 through 2,047 of each LD output bank reach the driver.
   [module_stop](he-aac-stereo.md#module_stop) joins the worker before
   closing the library.
5. [song_uses_cpu](003-now-playing.md#song_uses_cpu) selects the chip.
   [song_badges](003-now-playing.md#song_badges) uses two 28 × 6 drawings
   at x = 432 on the menu texture, rows 60–65 and 66–71. Both dictionaries
   supply the short fallback and the name in
   [prepare_info](song-information.md#prepare_info).
6. [encode](format-battery.md#encode) asks the local FDK encoder for LD.
   [inspect](format-battery.md#inspect) checks the profile, clock,
   channel count, packet count and decoded duration before publishing.

## Verification

These results describe the original 512-sample build. The later [480-sample check](aac-eld.md#short-packets) supersedes the shorter frame rejection below.

| Row | Song | Container | Channels | Hz | Target kb/s | Configuration | Pairs on both systems | Longest PSP gap |
| --- | --- | --- | ---: | ---: | ---: | --- | ---: | ---: |
| 88 | Gunjo Sanka | M4A | 2 | 44100 | 128 | ba 11 00 | 882688 | 4.717 ms |
| 89 | Yuseiboushi | MP4 | 2 | 48000 | 160 | b9 91 00 | 960512 | 4.065 ms |
| 90 | Shinkai | MP4 | 1 | 44100 | 72 | ba 09 00 | 882688 | 2.895 ms |
| 91 | Avant | M4A | 1 | 48000 | 80 | b9 89 00 | 960512 | 2.391 ms |

- **Packages.** The development and standalone package checks passed.
  Both states of the LD badge matched the packed RGB565 pixels in all
  four themes. English and Spanish include both new labels.
- **PPSSPP.** All four LD clips and the HE-AAC v2 regression on rows
  53–56 played through. The Spanish UI rejected a temporary file with
  the 480-sample flag. Play and pause still worked on row 88.
  A private ten-second start on row 88 yielded 441,856 remaining pairs.
- **PSPLink.** All four uploaded tracks matched the private originals
  byte for byte. The muted run opened each once and reported zero gaps
  longer than one packet. Gaps measure elapsed time from the previous
  driver return to the next submission. These measurements cannot
  establish CPU use, battery drain or subjective quality.
  The English UI showed AAC-LD and CPU, plus MONO on rows 90 and 91.
  Cross on the invalid copy left the queue idle. The copy was removed.
  The isolated ten-second start on row 88 produced the same 441,856
  remaining pairs as PPSSPP and advanced to row 89. A separate check
  produced audio on each of the earlier HE-AAC v2 rows 53–56 with
  no late submissions while switching songs.

The installed v0.3 is unchanged. Standalone playback, actual sleep and
wake and independent 480-sample recordings remain unverified.

## Listener feedback

The listener reported that the AAC-LD clips sounded good in the regular
PSPLink player with physical controls and the system volume meter.
