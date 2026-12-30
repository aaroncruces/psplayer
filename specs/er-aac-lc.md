# ER AAC-LC on the PSP

Play Kaikai Kitan in Format Battery row 76. Browse shows **ER-AAC**.
Open Song information to see **ER AAC-LC** and **PSP hardware**.
The file uses an error-resilient form of AAC Low Complexity. Its extra
information lets the player catch some damaged values before the PSP
turns the compressed sound into samples for the speakers.

## What the player accepts

These are single-track M4A and audio MP4 files with MPEG-4 Audio Object
Type 17. Each packet covers 1,024 instants at 44.1 or 48 kHz, in mono or
stereo. For this subset the three-byte description has extensionFlag set,
epConfig zero and either ordinary sections or virtual codebooks (VCB11).
See [ISO/IEC 14496-3, subpart 4](https://csclub.uwaterloo.ca/~pbarfuss/ISO14496-3-2009.pdf),
especially table 4.19 and sections 4.5.2.3.2 and 4.6.16.1.

The player rejects unsupported protection modes, reversible scale codes
(RVLC) and rearranged sound data (HCR) in the file description. Tools
signalled only inside a packet can still stop playback. Examples include
pulses, temporal noise shaping and gain control. The adapter stops on
invalid data. It makes no attempt to repair missing sound.

## Follow row 76

The [profile reader](aac-playback.md#aac_profile) reads `8a 11 80`.
The high bit of the last byte asks for five-bit book numbers. Change
that byte to `20` and Browse shows Unsupported because it would need HCR.
[Opening the file](playback-review.md#open_aac) loads just `er_lc.prx`
for both supported layouts. The existing initialization guard, integrity
check and close path apply. The PRX owns a 1,536-byte input row and its
lookup tables for the lifetime of this decoder. There is no new worker
thread, dedicated heap or full-file buffer.

```mermaid
flowchart TD
    A[Read MP4 configuration] --> B{Known ER layout?}
    B -->|No| C[Show Unsupported]
    B -->|Yes| D[Load er_lc.prx and reserve Sony AAC]
    D --> E[Scan one packet]
    E --> F{Boundaries and values valid?}
    F -->|No| G[Stop and release decoder]
    F -->|Yes| H[Write LC sections and copy compressed sound]
    H --> I[Media Engine decodes the packet]
    I -->|More packets| E
    I -->|End| G
```

A section groups nearby frequencies using one rule for reading their
values. Row 76 has 49 sections per ear. Each contains just one band
using book 31, which limits magnitudes to 2,047. After validation the
adapter can describe all 49 bands with ordinary book 11. The new header
uses **14 bits** instead of 245. Four bits identify the book. Five bits
hold 31, meaning another length follows, and five more hold 18. The
compressed sound itself stays unchanged.

## Function review

Read these complete functions in order. The Scalable and ER versions of
the adapter share the bit reader and compile separate packet entry points.

1. [module_start](aac-playback.md#module_start) keeps the layout with the decoder.
2. [aac_decode](aac-playback.md#aac_decode) calls [er_lc_packet](aac-scalable.md#er_lc_packet) before submitting any sound to firmware.
3. [scan_channel](aac-scalable.md#scan_channel) finds the bands. [skip_symbol](aac-scalable.md#skip_symbol) checks each extended magnitude.
4. [write_sections](aac-scalable.md#write_sections) combines matching books within one group. [copy_field](aac-scalable.md#copy_field) preserves scales and sound.
5. [song_badges](003-now-playing.md#song_badges) selects normal or highlighted artwork for the file. All four themes reserve 28 × 6 pixels at x = 432, y = 36 and 42 on the menu page. Both languages have fallback and information labels. [prepare_info](song-information.md#prepare_info) uses the original profile for both section layouts.

The [album builder](format-battery.md#encode) uses the same [quantizer](aac-ssr.md#channel)
and [packet generator](aac-scalable.md#scalable_frames) as the layer-zero
test. The [configuration](aac-scalable.md#configuration) and
[MP4 writer](aac-scalable.md#encode_scalable) match each recipe.
[Inspection](format-battery.md#inspect) checks the resulting layout and duration.

## Verification

Run `python3 -B tests/check-er-lc.py` with NumPy. One test uses virtual
book 16. A magnitude of 16 succeeds. A magnitude of 17 must fail before
the Media Engine sees the packet. Both channel counts and both sample
rates passed a byte-for-byte comparison against separately framed LC
packets. The Scalable and SSR checks passed as well. A separate PC run passed
50,000 pseudo-random packets through the adapter with AddressSanitizer
and UndefinedBehaviorSanitizer enabled. Neither reported a problem.

A separate PC comparison used FDK AAC 2.0.3 to decode both versions of
each local music clip. All 3,604 packets produced identical PCM across
the two paths. This compares the two compressed layouts after encoding.
The source WAVs have already undergone lossy compression.

| Row | Song | Layout | Channels | Hz | PPSSPP pairs | PSP-3000 pairs | Longest PSP gap |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 76 | Kaikai Kitan | VCB11 | 2 | 44100 | 883712 | 881664 | 6.456 ms |
| 77 | Gunjo Sanka | Ordinary | 2 | 48000 | 961536 | 959488 | 5.359 ms |
| 78 | Aisai | Ordinary | 1 | 44100 | 883712 | 881664 | 3.677 ms |
| 79 | Avant | VCB11 | 1 | 48000 | 961536 | 959488 | 3.542 ms |

Both muted runs advanced through all four clips. The PSP returned two
fewer blocks of 1,024 sample pairs per clip, consistent with the existing
firmware warm-up behavior. No measured gap between submissions exceeded
one block. PPSSPP also showed the Spanish hardware label and rejected
the HCR test file. PSPLink confirmed the profile, both badge states and
the blocked file. Both package trees passed the checks for 22 modules,
themes and dictionaries. The installed v0.3 was left unchanged.

Independent encoders, short windows on hardware, seeking after sleep and
standalone playback remain unverified.

## Listener feedback

The listener reported that the music sounded good in the regular player
with the system volume meter. After exit PSPLink confirmed that the
player had unloaded. The temporary unsupported file was removed and
rows 76–79 remain in Format Battery.
