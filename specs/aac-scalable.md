# AAC Scalable on the PSP

Play Format Battery row 72. Browse identifies the music as **AAC-SCL**.
The letters describe the file. On playback the CPU rearranges fields in
one compressed packet at a time and Sony's Media Engine decodes the sound.
The player shows the hardware route. It never needs a converted song on disk.

## Scope

This first implementation handles **one independent base layer** (MPEG-4
Audio Object Type 6, layer number zero) in a single-track M4A or audio MP4.
The [MPEG-4 Audio syntax](https://csclub.uwaterloo.ca/~pbarfuss/ISO14496-3-2009.pdf)
describes standalone main elements in subpart 4, section 4.5.2.2.1.
Tables 4.13, 4.15 and 4.50 describe their fields. These packets differ
from AAC-SSR, which splits each channel into four frequency ranges.

A base layer can contain an entire song. For a 44.1 kHz stereo example
the three configuration bytes are `32 10 00`. Change the last byte to
`20` and it asks for layer one. The [profile check](aac-playback.md#aac_profile)
rejects that request. The [container reader](aac-playback.md#m4a_header)
also rejects files with multiple tracks. Combining enhancement streams,
prediction, temporal noise shaping and extra payloads remain outside this
increment. A tool found only in a packet causes playback to stop, so the
badge alone cannot establish that an entire recording will play.

## ER Scalable

Play UNDEAD on row 114. **ER-SCL** means error-resilient AAC Scalable.
The four-byte description `a2 11 00 00` specifies type 20, 44.1 kHz,
stereo, 1,024 samples per channel and an independent base layer.
Change the third byte to `20` and the song requests layer one. Browse
marks that file Unsupported before a decoder loads.

This first subset has the extension flag set, the three optional resilience
tools disabled and protection configuration zero. For a stereo packet,
trace where each pair of disabled tool flags sits.

```text
type  6    window  mask  00  00  left audio      right audio
type 20    window  mask  00      left audio  00  right audio
```

In [scalable_packet](#scalable_packet), follow a silent stereo packet
with no bands. Count from bit zero. The long window and mask occupy bits
0 through 11, the left flags occupy 12 and 13, then eight gain bits
end just before bit 22. The next two bits belong to the right ear.
Copying up to its gain at bit 24 would add two zeros to the left ear.
The adapter saves the end of each ear separately. Try setting bit 22
in the [PC test](../tests/check-scalable.py) to exercise the rejection.
The accepted packets use the same Sony decoder and buffers as type 6.

The field order follows the scalable pair with epConfig zero in
[FDK's syntax tables](https://github.com/mstorsjo/fdk-aac/blob/v2.0.3/libFDK/src/FDK_tools_rom.cpp).
Desktop FDK decoded the independent examples. Putting both flag pairs
before the first gain instead produced a stereo decode error. The badge
uses two 28 × 6 drawings at x 432, y 84 and 90 on the menu sheet.

## From file to sound

```mermaid
flowchart TD
    A[Inspect the audio description] --> B{Independent layer zero?}
    B -->|No| C[Reject unsupported configuration]
    B -->|Yes| D[Load scalable.prx and reserve Sony AAC]
    D --> E[Read one compressed packet]
    E --> F{All boundaries and tools supported?}
    F -->|No| G[Stop without submitting stale audio]
    F -->|Yes| H[Move header fields and preserve coded sound]
    H --> I[Media Engine decodes 1024 pairs]
    I --> J{Another packet?}
    J -->|Yes| E
    J -->|No| K[Drain and release decoder]
    G --> K
```

Follow [open_aac](playback-review.md#open_aac), [module_start](aac-playback.md#module_start)
and [aac_decode](aac-playback.md#aac_decode). The Scalable build of the
hardware adapter owns a 1,536-byte compressed source row, plus the normal
aligned firmware input and two speaker banks. Its lookup tables belong
to the same module. No additional decoder thread or heap is reserved.
The standard initialization guard and module integrity checks still apply.
The [song badges](003-now-playing.md#song_badges) use two independent 28 × 6
drawings per theme in the existing menu texture. Column 432, rows 24–29
and 30–35 are the ordinary and selected versions. Song information reads
the profile label from the English or Spanish dictionary.

## Building and checking

Docker builds use `pspdev.sh` to run [the table generator](../scripts/aac-tables.py)
on the PC before entering the SDK container. A native make build runs it
directly. Thanks to Oded Shimon and Maxim Gavrilov for the numeric AAC
code words and band offsets in [FFmpeg aactab.c](../src/third_party/ffmpeg-0.8.2/libavcodec/aactab.c).
See the [shipped notice](../src/modules/codecs/licenses/ffmpeg.txt).
This module does not link the shared FFmpeg decoder.

The [PC check](../tests/check-scalable.py) requires NumPy, a C compiler
and FFmpeg. Run `python3 -B tests/check-scalable.py`. For each channel count
and rate it compares the converted bytes to the independently framed LC
version, then decodes that reference to check pitch, levels and channels.
The same test rejects truncated data, extra bytes and unsupported tools.
The fixture generator uses the [shared quantizer](aac-ssr.md#channel)
with a separate full-band transform. The [album builder](format-battery.md#encode)
uses the chosen song's local WAV. Its [inspection step](format-battery.md#inspect)
checks the packet count and declared layout. No independently encoded
Scalable recording has been verified yet.

## Verification of ER Scalable

- PC tests repacked both layouts to identical LC bytes. Truncation, extra
  bytes and either tool flag on either ear failed as expected. A separate
  FDK decode of the four music files supplied the reference energy.
- PPSSPP submitted 883,712 pairs at 44.1 kHz and 961,536 at 48 kHz.
  Both mono outputs contained identical samples, about 3.01 dB lower
  per ear than desktop mono. Stereo levels matched within 0.001 dB.
  The temporary dependent layer was marked Unsupported and stayed silent.
- PSP-3000 submitted 881,664 and 959,488 pairs respectively. That is
  two fewer 1,024-pair blocks than PPSSPP. Total energy per channel
  matched desktop FDK within 0.001 dB for all four tracks. This comparison
  measures levels. It cannot locate the missing blocks or prove a sample
  match. Neither run had a late submission. Mono samples matched in
  both ears, stereo channels differed and peaks stayed below full scale.
  The separate screen check showed ER AAC Scalable and 00:20 on row 115,
  and the temporary layer stayed Unsupported on ×.
- Both package trees include the English and Spanish strings and both
  badge drawings for all four themes. The installed v0.3 was unchanged.
  Standalone, sleep and wake checks are pending for these files.
- Listener check pending for rows 114–117. The earlier approval of rows
  108–113 belongs to [implicit HE-AAC](implicit-he.md#verification).

## Verification

The PC compared each repacked result with an LC packet built from the
same quantized values. All packets matched byte for byte. After LC decode
the RMS difference from the original random signal was 4.02–4.16% of
its RMS level across the six channel measurements. That includes the
fixture encoder's compression loss.

Both builds passed the theme, language and integrity package checks,
including 21 PRXs. The private muted test counts accepted pairs and
times the work between two calls to the audio driver. A pair is one
left sample and one right sample. A 1,024-pair output block lasts
23.22 ms at 44.1 kHz or 21.33 ms at 48 kHz.

| Row | File | Channels | Hz | PPSSPP pairs | PSP-3000 pairs | Longest PSP gap |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 72 | Taikutsuwo Saienshinaide.m4a | 2 | 44100 | 883712 | 881664 | 7.290 ms |
| 73 | Yoruwahonoka.mp4 | 2 | 48000 | 961536 | 959488 | 5.475 ms |
| 74 | Yuseiboushi.mp4 | 1 | 44100 | 883712 | 881664 | 4.075 ms |
| 75 | Shinkai.m4a | 1 | 48000 | 961536 | 959488 | 3.721 ms |

Each file opened once and advanced through the queue. The emulator
submitted one block per input packet. The console submitted two fewer
blocks per song. The counts alone do not establish exact first or final
samples. None of the measured gaps exceeded one block.

- **PPSSPP** also ran the regular standalone EBOOT. The details panel
  showed Hardware PSP in Spanish. Pause displayed the elapsed time
  and the resume action. A copy declaring layer one stayed unsupported.
- **PSPLink** showed AAC-SCL on both row colors, MONO on 74 and 75 and
  AAC escalable on the Spanish details panel. Confirm on the layer-one
  copy left the player ready. That temporary copy was removed after
  checking its bytes. All four music files matched after transfer.
- **Listener** — The listener approved the sound on the regular English volume build on PSP-3000. PSPLink confirmed YAPMP_Scalable was loaded after the listening check.
- **Remaining** — A standalone launch of this build from the Game menu,
  suspend, resume, resource use over a long album and independent
  reference recordings remain unverified.

The same file also builds the [ER AAC-LC adapter](er-aac-lc.md).
The two builds share the code that scans the bands. Each module includes
only its own packet entry point.

## Function review

### [`take_bits`](../src/modules/codecs/scalable.c#L46)

Reading a bit after the packet ends returns zero and moves the cursor beyond the end. That last step distinguishes a truncated packet from a valid zero, for example when the final band is silent.

```c
static unsigned int take_bits(PacketBits *bits, unsigned int count) {
    /* A failed read stays failed even if the next field needs no bits. */
    if (bits->at + count > bits->end) {
        bits->at = bits->end + 1;
        return 0;
    }
    unsigned int value = 0; /* Accumulate the earliest bit on the left. */
    /* One position per pass. A zero-width field leaves the cursor alone. */
    while (count--) {
        unsigned int pos = bits->at++;
        value = (value << 1) | ((bits->data[pos / 8] >> (7 - pos % 8)) & 1);
    }
    /* The caller now points to the first bit of the next field. */
    return value;
}
```

### [`skip_symbol`](../src/modules/codecs/scalable.c#L73)

Trace book 11 with the pair (16, 2). After the tree gives us the leaf −11, subtract one from 11. The low three bits of 10 tell us to pass two signs. The upper bits tell us one magnitude has extra digits.

```c
static int skip_symbol(PacketBits *bits, unsigned int book) {
    /* ER virtual books all use ordinary book 11 for the actual pairs.
     * Their number adds a maximum value, checked below for each escape. */
    int node = roots[book >= 16 ? 11 : book]; /* Nonnegative entries point to the next choice. */
    /* The build checks both branches. Every path ends at a negative leaf. */
    while (node >= 0) node = branches[node][take_bits(bits, 1)];
    unsigned int extra = -node - 1; /* Low three bits count signs, upper bits count escapes. */
    take_bits(bits, extra & 7);
    /* An escape extends magnitude 16. At most two can occur in a pair. */
    for (unsigned int tails = extra >> 3; tails; --tails) {
        unsigned int width = 4; /* Four more bits distinguish 16 through 31. */
        /* Each leading one doubles the range. Stop on zero or reject
         * a field too wide for an AAC spectral value. */
        while (take_bits(bits, 1)) {
            /* Twelve payload bits already cover magnitudes up to 8,191. */
            if (++width > 12) return 0;
        }
        unsigned int value = (1u << width) + take_bits(bits, width);
        /* ISO/IEC 14496-3 section 4.5.2.3.2 gives the largest legal
         * magnitude per virtual book. Ordinary pairs below 16 always
         * fit. For example, book 16 allows 16 but must reject 17. */
        static const unsigned short limits[16] = {
            16, 31, 47, 63, 95, 127, 159, 191, 223, 255, 319, 383, 511, 767, 1023, 2047
        };
        /* Do not pass a damaged coefficient through as an unbounded one. */
        if (book >= 16 && value > limits[book - 16]) return 0;
    }
    /* A missing sign or tail must never put us inside the next channel. */
    return bits->at <= bits->end;
}
```

### [`scan_channel`](../src/modules/codecs/scalable.c#L133)

One long window can have 49 bands. A section length of 31 requests more digits, so 31 followed by 18 covers all 49. A length of zero would leave the loop at the same band indefinitely. Reject it immediately.

```c
static int scan_channel(PacketBits *bits, unsigned int maximum, unsigned int groups,
                        const unsigned int *windows, const unsigned short *offsets,
                        AudioFormat profile, SectionMap *map) {
    unsigned char *books = map->book; /* Borrow the map until this ear is complete. */
    int virtual = profile == AUDIO_AAC_ER_VCB;
    unsigned int width = offsets == bands ? 5 : 3; /* Section run length in bits. */
    unsigned int more = (1u << width) - 1; /* 31 or 7 announces another part. */
    /* Each group describes exactly maximum band assignments. */
    for (unsigned int g = 0; g < groups; ++g) {
        unsigned int first = 0;
        /* A section must advance by at least one band and fit this group. */
        while (first < maximum) {
            unsigned int book = take_bits(bits, virtual ? 5 : 4);
            unsigned int length = 0, part;
            /* Book 12 is reserved. Noise and intensity books use no spectral words. */
            if (book == 12) return 0;
            /* With section resilience an escape book always covers one
             * band. Reading a length here would consume the next book. */
            if (virtual && (book == 11 || book >= 16)) {
                length = 1;
            } else {
                /* A length of 49 appears as 31 followed by 18. A missing
                 * final part marks the cursor failed and ends this loop. */
                do {
                    part = take_bits(bits, width);
                    length += part;
                    /* Only all ones asks for more, within this window. */
                } while (part == more && length <= maximum);
            }
            /* Guard the destination before assigning any band in the run. */
            if (!length || first + length > maximum || bits->at > bits->end) return 0;
            memset(books + g * maximum + first, book, length);
            first += length;
        }
    }
    map->scales = bits->at;
    int first_noise = 1; /* Only the first noise band has a fixed nine-bit scale. */
    /* Scales follow the sections in group order. Empty bands cost nothing. */
    for (unsigned int i = 0; i < groups * maximum; ++i) {
        /* Book zero represents silence and needs no scale. */
        if (!books[i]) continue;
        /* Subsequent noise scales share the ordinary difference table. */
        if (books[i] == 13 && first_noise) {
            take_bits(bits, 9);
            first_noise = 0;
        } else if (!skip_symbol(bits, 0)) {
            /* A truncated scale gives us no reliable insertion point. */
            return 0;
        }
    }
    map->split = bits->at;
    /* ER already carries pulse, noise shaping and gain flags. Only the
     * all-off form has no extra fields before the spectral words. */
    if (profile != AUDIO_AAC_SCL && take_bits(bits, 3)) return 0;
    /* Count the sound groups for each band, including all grouped windows. */
    for (unsigned int i = 0; i < groups * maximum; ++i) {
        unsigned int book = books[i];
        /* Silence, noise and intensity carry no ordinary spectral pairs. */
        if (!book || (book > 11 && book < 16)) continue;
        unsigned int band = i % maximum;
        unsigned int lines = (offsets[band + 1] - offsets[band]) * windows[i / maximum];
        unsigned int step = book <= 4 ? 4 : 2; /* One code covers four or two lines. */
        /* Each successful word accounts for step more lines in the band. */
        for (unsigned int line = 0; line < lines; line += step) {
            /* Stop before attempting to read a second channel after damage. */
            if (!skip_symbol(bits, book)) return 0;
        }
    }
    /* Catch a missing gain on a silent channel with no coded bands. */
    return bits->at <= bits->end;
}
```

### [`copy_field`](../src/modules/codecs/scalable.c#L219)

Suppose output starts at bit 7 and the field needs three bits. The first pass places one bit in the current byte. The second places the remaining two at the top of the next byte. Passing the cursor by value lets the second channel reuse the same source.

```c
static unsigned int copy_field(unsigned char *out, unsigned int pos, PacketBits bits,
                               unsigned int start, unsigned int end) {
    bits.at = start;
    /* Fill the rest of one output byte per pass, stopping at the field end. */
    while (bits.at < end) {
        unsigned int count = 8 - pos % 8;
        /* A partial field leaves the rest of this byte free for the next one. */
        if (count > end - bits.at) count = end - bits.at;
        out[pos / 8] |= take_bits(&bits, count) << (8 - pos % 8 - count);
        pos += count;
    }
    /* Positions stay in bits until the final end marker is in place. */
    return pos;
}
```

### [`scalable_packet`](../src/modules/codecs/scalable.c#L258)

For a silent long mono window, ten window bits, two disabled tools and eight gain bits fit in three bytes. The LC packet needs 32 bits, including a tag and an end marker. Try the three zero bytes in the host test. Turning on the TNS flag must return zero.

```c
unsigned int scalable_packet(const unsigned char *source, unsigned int bytes,
                             unsigned int channels, int resilient, unsigned char *output) {
    /* Bound the bit count before multiplying by eight or indexing a channel. */
    if (!source || !output || !bytes || bytes > AAC_PACKET_BYTES ||
        (channels != 1 && channels != 2)) return 0;
    PacketBits bits = {source, 0, bytes * 8};
    /* A reserved header bit indicates an unsupported layout. */
    if (take_bits(&bits, 1)) return 0;
    int short_frame = take_bits(&bits, 2) == 2;
    take_bits(&bits, 1); /* Window shape is copied with the original header. */
    unsigned int maximum = take_bits(&bits, short_frame ? 4 : 6);
    /* Reject a band outside the tables shared by our two output rates. */
    if (maximum > (short_frame ? 14u : 49u)) return 0;
    unsigned int windows[8] = {1}, groups = 1;
    /* Each of seven joins either grows the last group or starts a new one. */
    if (short_frame) {
        /* The eighth window completes the final group. */
        for (int i = 1; i < 8; ++i) {
            /* A set bit reuses the preceding window's band assignments. */
            if (take_bits(&bits, 1)) ++windows[groups - 1];
            /* A clear bit gives this window an independent group. */
            else windows[groups++] = 1;
        }
    }
    unsigned int window_end = bits.at;
    /* Only a pair carries a mask for shared left/right information. */
    if (channels == 2) {
        unsigned int mask = take_bits(&bits, 2);
        /* Three is reserved. One carries one explicit bit per band. */
        if (mask == 3) return 0;
        /* Skip the mask now and copy it unchanged after the window. */
        if (mask == 1) bits.at += groups * maximum;
    }
    unsigned int mask_end = bits.at;
    /* Refuse temporal noise shaping and prediction on either channel.
     * Their parameters cannot be passed to LC as ordinary scale data. */
    if (!resilient && take_bits(&bits, 2 * channels)) return 0;
    /* Record the first bit of the gain, sound and following field.
     * In type 20 the left ear ends two bits before the right gain. */
    unsigned int start[2], split[2], stop[2];
    /* The first scan also locates the second channel for a stereo file. */
    for (unsigned int ch = 0; ch < channels; ++ch) {
        /* Check each ear separately in type 20. A nonzero flag adds
         * fields that would shift the sound, even on the final ear. */
        if (resilient && take_bits(&bits, 2)) return 0;
        start[ch] = bits.at;
        take_bits(&bits, 8); /* The copied channel begins with its global gain. */
        SectionMap map; /* Only the end of the scales is needed for this layout. */
        /* No firmware call is safe until every channel boundary is known. */
        if (!scan_channel(&bits, maximum, groups, windows,
                          short_frame ? short_bands : bands, AUDIO_AAC_SCL, &map)) return 0;
        split[ch] = map.split;
        stop[ch] = bits.at;
    }
    unsigned int end = bits.at;
    /* Only alignment padding may remain. Never silently omit an extension. */
    if (bits.end - end >= 8 || take_bits(&bits, bits.end - end)) return 0;
    /* Replace two tool bits per channel with three. Add the element tag,
     * optional common-window bit, long prediction bit and end marker. */
    unsigned int total = end + channels + (channels == 2 ? 8 : 7) + !short_frame + 3;
    unsigned int size = (total + 7) / 8;
    /* A packet fitting on disk can grow beyond the firmware input limit. */
    if (size > AAC_PACKET_BYTES) return 0;
    memset(output, 0, size);
    unsigned int pos;
    /* In a pair, 001 names the pair, 0000 is its tag and 1 shares the window. */
    if (channels == 2) {
        output[0] = 0x21;
        pos = copy_field(output, 8, bits, 0, window_end) + !short_frame;
        pos = copy_field(output, pos, bits, window_end, mask_end);
    } else {
        /* A mono packet carries its gain before the window. */
        pos = copy_field(output, 7, bits, start[0], start[0] + 8);
        pos = copy_field(output, pos, bits, 0, window_end) + !short_frame;
        start[0] += 8;
    }
    /* Leave three zero flags at each split, even for a silent channel. */
    for (unsigned int ch = 0; ch < channels; ++ch) {
        /* Stop before any flags belonging to the next ear. */
        pos = copy_field(output, pos, bits, start[ch], split[ch]) + 3;
        pos = copy_field(output, pos, bits, split[ch], stop[ch]);
    }
    /* Write the three end bits across a byte boundary if necessary. */
    for (; pos < total; ++pos) output[pos / 8] |= 128u >> (pos % 8);
    /* Firmware expects bytes, including the zero padding in the last byte. */
    return size;
}
```

### [`write_sections`](../src/modules/codecs/scalable.c#L361)

In row 76, each of the 49 bands originally needs its own five-bit number. After validation the same sound takes one four-bit book number and two five-bit lengths. A run ending exactly on 31 still needs an extra zero to end it.

```c
static unsigned int write_sections(unsigned char *out, unsigned int pos,
                                   const unsigned char *books, unsigned int count,
                                   unsigned int width) {
    unsigned int more = (1u << width) - 1; /* An all-ones length needs a suffix. */
    /* Consume one run of matching books per pass, stopping at the group end. */
    for (unsigned int start = 0; start < count;) {
        unsigned int book = books[start] >= 16 ? 11 : books[start];
        unsigned int end = start + 1; /* Include at least this band. */
        /* Compare the ordinary book numbers after removing the virtual limits. */
        while (end < count && (books[end] >= 16 ? 11 : books[end]) == book) ++end;
        unsigned int length = end - start;
        unsigned int size = 4 + width * (1 + length / more);
        /* Even a run of exactly seven short bands needs a final zero. */
        if (pos + size > AAC_PACKET_BYTES * 8) return 0;
        unsigned int value = book; /* At most 14 bits for a short or long run. */
        /* Subtract each full part before appending the last partial count. */
        while (length >= more) {
            value = (value << width) | more;
            length -= more;
        }
        value = (value << width) | length;
        /* Write high bits first. A run can straddle two byte boundaries. */
        while (size--) {
            out[pos / 8] |= ((value >> size) & 1u) << (7 - pos % 8);
            ++pos;
        }
        start = end;
    }
    /* A silent group leaves the position unchanged, after the channel header. */
    return pos;
}
```

### [`er_lc_packet`](../src/modules/codecs/scalable.c#L414)

Try a four-byte silent mono ER packet in [the host test](../tests/check-er-lc.py). Twenty-six meaningful bits gain three bits at each end and still fit four bytes. The result ends in 07. Setting bit 24 requests noise shaping, so this limited adapter must return zero instead.

```c
unsigned int er_lc_packet(const unsigned char *source, unsigned int bytes,
                          unsigned int channels, AudioFormat profile, unsigned char *output) {
    /* Reject an invalid request before measuring the bits in a bounded row. */
    if (!source || !output || !bytes || bytes > AAC_PACKET_BYTES ||
        (channels != 1 && channels != 2) ||
        (profile != AUDIO_AAC_ER_LC && profile != AUDIO_AAC_ER_VCB)) return 0;
    PacketBits bits = {source, 4, bytes * 8}; /* Keep the four-bit tag for copying. */
    int shared = channels == 2 && take_bits(&bits, 1);
    unsigned int windows[8] = {1}, groups = 1, maximum = 0;
    int short_frame = 0; /* The right ear can reuse the first window description. */
    memset(output, 0, AAC_PACKET_BYTES);
    output[0] = channels == 2 ? 0x20 : 0; /* Three-bit pair ID 001, or single ID 000. */
    unsigned int pos = 3, start = 0; /* First free destination and first uncopied source bit. */
    /* Each pass consumes the entire ear. Only a shared pair omits the
     * second window description and places both gains after the mask. */
    for (unsigned int ear = 0; ear < channels; ++ear) {
        /* An independent channel begins with eight bits of global gain. */
        if (!shared) take_bits(&bits, 8);
        /* A shared right channel inherits the grouping and stereo mask. */
        if (!shared || !ear) {
            /* Reserved layout bits would change where the bands begin. */
            if (take_bits(&bits, 1)) return 0;
            short_frame = take_bits(&bits, 2) == 2;
            take_bits(&bits, 1); /* Window shape stays in the copied header. */
            maximum = take_bits(&bits, short_frame ? 4 : 6);
            /* The two supported clocks share tables of 14 or 49 bands. */
            if (maximum > (short_frame ? 14u : 49u)) return 0;
            windows[0] = groups = 1;
            /* Each of seven joins grows a short group or starts another. */
            if (short_frame) {
                /* The eighth window completes the last group. */
                for (int i = 1; i < 8; ++i) {
                    /* A set bit gives this window the preceding band map. */
                    if (take_bits(&bits, 1)) ++windows[groups - 1];
                    /* Otherwise a fresh group begins with this one window. */
                    else windows[groups++] = 1;
                }
            } else if (take_bits(&bits, 1)) {
                /* A long LC window cannot request prediction. */
                return 0;
            }
            /* A shared pair may supply a stereo choice for each band. */
            if (shared) {
                unsigned int mask = take_bits(&bits, 2);
                /* Three is reserved. Zero and two need no extra choices. */
                if (mask == 3) return 0;
                /* Skip the choices now. Copy them unchanged with the tag. */
                if (mask == 1) bits.at += groups * maximum;
            }
        }
        /* In a shared pair the gain comes immediately before the sections. */
        if (shared) take_bits(&bits, 8);
        unsigned int header = bits.at;
        SectionMap map; /* Discard the previous ear's assignments on each pass. */
        /* Invalid runs, tools or coefficients stop the frame before submission. */
        if (!scan_channel(&bits, maximum, groups, windows,
                          short_frame ? short_bands : bands, profile, &map)) return 0;
        /* Copy the header only after the scan has established its bounds. */
        if (pos + header - start > AAC_PACKET_BYTES * 8) return 0;
        pos = copy_field(output, pos, bits, start, header);
        /* Only widened books need rewriting. Keep ordinary sections verbatim. */
        if (profile == AUDIO_AAC_ER_VCB) {
            /* Each group owns maximum consecutive entries in the band map. */
            for (unsigned int g = 0; g < groups; ++g) {
                pos = write_sections(output, pos, map.book + g * maximum, maximum, short_frame ? 3 : 5);
                /* Alternating books can grow beyond the firmware row. */
                if (!pos) return 0;
            }
            header = map.scales;
        }
        /* Reserve room for the final three bits even after a large second ear. */
        if (pos + bits.at - header + 3 > AAC_PACKET_BYTES * 8) return 0;
        pos = copy_field(output, pos, bits, header, bits.at);
        start = bits.at;
    }
    /* A full extra byte can signal an extension. Only zero alignment is safe. */
    if (bits.end - start >= 8 || take_bits(&bits, bits.end - start)) return 0;
    /* Set three consecutive bits, including when the marker spans two bytes. */
    for (unsigned int i = pos; i < pos + 3; ++i) output[i / 8] |= 128u >> (i % 8);
    /* Round the final bit count up to a whole number of firmware bytes. */
    return (pos + 3 + 7) / 8;
}
```

### [`aac_numbers`](../scripts/aac-tables.py#L14)

The two supported clocks share the same band limits. Reading the existing tables at build time avoids a second hand-maintained copy and keeps numeric source data traceable.

```python
def aac_numbers(name):
    """Read one numeric array from the pinned source, accepting decimal and hex.

    Reject another layout rather than generating a plausible but incomplete
    table. The short and long windows use the same boundaries at both rates.
    """
    values = source.split(" " + name + "[", 1)[1].split("{", 1)[1].split("}", 1)[0]
    return [int(value, 0) for value in re.findall(r"0x[0-9a-f]+|[0-9]+", values)]
```

### [`aac_leaf`](../scripts/aac-tables.py#L24)

For book 11 each magnitude has 17 possible table entries. Index 274 is a pair with values 16 and 2. Encoding just the two signs and one escape keeps the table independent of sample precision.

```python
def aac_leaf(book, index):
    """Pack the number of trailing signs and escapes into one negative leaf.

    Books 3 and 4 encode four unsigned magnitudes. Books 7–11 encode
    pairs. For book 11, (16, 2) needs two signs and one escape. Its
    index is 16 * 17 + 2 and its leaf is -(1 + 2 + 8), or -11.
    """
    signs = escapes = 0
    if book in (3, 4, 7, 8, 9, 10, 11):
        radix = 3 if book < 5 else 8 if book < 9 else 13 if book < 11 else 17
        while index:
            index, value = divmod(index, radix)
            signs += value != 0
            escapes += value == 16
    return -(1 + signs + 8 * escapes)
```

### [`scalable_frames`](../tests/fixtures/scalable_encoder.py#L15)

Feed different noise into each ear. For each window, write the same sound once in Scalable or ER layout and once in the layout Sony expects. Comparing every byte after conversion catches even an extra zero between the channels.

```python
def scalable_frames(pcm, channels, mode="SCL"):
    """Yield a Scalable or ER packet and the matching raw LC reference for each window.

    The second packet completes the overlap with the first. A final zero
    half-window lets the decoder finish the last notes. Both packet layouts
    receive the same quantized values, before either is packed into bytes.
    """
    shared = runpy.run_path("tests/fixtures/ssr_encoder.py")
    words, _ = shared["tables"]()
    widths = np.array([[len(words[x, y]) for y in range(17)] for x in range(17)])
    samples = np.frombuffer(pcm, dtype="<i2").reshape(-1, channels).astype(float)
    padded = np.pad(samples, ((1024, 1024 + (-len(samples)) % 1024), (0, 0)))
    frames = np.lib.stride_tricks.sliding_window_view(padded, 2048, axis=0)[::1024]
    n = np.arange(2048) + 0.5
    basis = np.cos(np.outer(n + 512, np.arange(1024) + 0.5) * np.pi / 1024)
    spectrum = (frames.reshape(-1, 2048) * np.sin(n * np.pi / 2048)) @ (2 * basis)
    for pair in spectrum.reshape(-1, channels, 1024):
        # Long sine window, 49 bands, no stereo mask, TNS or prediction.
        window = "0000110001"
        base = window + ("00" if channels == 2 else "") + "00" * channels
        # Type 20 with epConfig zero places each ear's two tool
        # flags just before that ear's gain, unlike ordinary type 6.
        if mode == "ER-SCL":
            base = window + ("00" if channels == 2 else "")
        lc = "00100001" + window + "000" if channels == 2 else "0000000"
        # Type 17 uses the channel count in place of an element ID.
        # Keep the four-bit tag and the stereo common-window flag.
        if mode in ("ER", "VCB"):
            base = "0000" + ("1" + window + "000" if channels == 2 else "")
        for values in pair:
            gain, codes, sound = shared["channel"](values, False, words, widths, fields=True, virtual=mode == "VCB")
            if mode in ("SCL", "ER-SCL"):
                flags = "00" if mode == "ER-SCL" else ""
                base += flags + gain + codes + sound
            else:
                # Book 31 describes exactly one band. The LC reference
                # describes all 49 with a single ordinary escape section.
                sections = "11111" * 49 + "0" * 49 if mode == "VCB" else codes
                base += gain + (window + "0" if channels == 1 else "") + sections + "000" + sound
            lc += gain + (window + "0" if channels == 1 else "") + codes + "000" + sound
        yield tuple(int(b + "0" * (-len(b) % 8), 2).to_bytes((len(b) + 7) // 8, "big")
                    for b in (base, lc + "111"))
```

### [`mp4_box`](../tests/fixtures/scalable_encoder.py#L59)

Eight bytes of payload make a 16-byte MP4 box. Counting the header in that length keeps a reader on the next box after a skip.

```python
def mp4_box(kind, body):
    """Wrap a payload in one MP4 box. Its length includes the eight-byte header."""
    return struct.pack(">I4s", len(body) + 8, kind) + body
```

### [`configuration`](../tests/fixtures/scalable_encoder.py#L64)

Row 76 uses 8a 11 80. Type 17 occupies the first five bits. The last byte enables five-bit section numbers. Set it to zero and the reader expects ordinary four-bit numbers. For [ER LTP](er-aac-ltp.md) row 80 starts with 9a and ends in 00. Row 84 starts with 9a and ends in 80.

```python
def configuration(rate, channels, mode):
    """Name the packet layout and channel count in the MP4 decoder settings.

    Types 17, 19 and 20 set extensionFlag. VCB modes set the section resilience flag.
    The remaining flags and epConfig are zero, so no second stream is needed.
    """
    index = {44100: 4, 48000: 3}[rate]
    # Type 20 has a three-bit layer, four extension flags and two
    # protection bits after the initial word. Nine zero bits take two
    # bytes including padding. A three-byte record would lose a bit.
    if mode == "ER-SCL":
        return struct.pack(">HH", 20 << 11 | index << 7 | channels << 3 | 1, 0)
    profile, extra = {"SCL": (6, 0), "ER": (17, 0), "VCB": (17, 128), "ER-LTP": (19, 0),
                      "LTP-VCB": (19, 128)}[mode]
    return struct.pack(">HB", profile << 11 | index << 7 | channels << 3 | (profile in (17, 19)), extra)
```

### [`encode_scalable`](../tests/fixtures/scalable_encoder.py#L81)

A single chunk means the first packet follows the eight-byte mdat header, and the size table gives all later boundaries. Types 6 and 17 use three description bytes. Type 20 needs four bytes because its protection setting straddles the last two bytes. Ordinary ADTS has too few profile bits to carry this value.

```python
def encode_scalable(pcm, rate, channels, target, mode="SCL"):
    """Write a single independent layer, with one chunk and a size per packet.

    ADTS cannot signal object type 6, 17 or 20. Write an MP4 audio description
    directly. Each packet represents 1,024 instants, regardless of stereo.
    Keep the sample sizes after the audio so their offset needs no fixup.
    """
    packets = [base for base, _ in scalable_frames(pcm, channels, mode)]
    write_packet_movie(packets, rate, channels, target, mode)
```

### [`resilient_sections`](../tests/fixtures/scalable_encoder.py#L92)

In a short window, 1011 010 means book 11 for two bands. The result is 11111 11111. Each number already implies one band. Leaving the old length behind would push every later field three bits out of place.

```python
def resilient_sections(bits, width):
    """Rewrite one ear's ordinary section headers for a VCB11 fixture.

    A section names a codebook and how many frequency bands use it.
    Preserve ordinary lengths, including continuations such as 31 + 18.
    Book 11 instead uses one bounded book per band. Our fixtures have
    magnitudes below 2,048, so virtual book 31 can carry the same sound.
    """
    result = []
    pos = bounded = 0
    while pos < len(bits):
        book = int(bits[pos:pos + 4], 2)
        pos += 4
        start = pos
        bands = 0
        while True:
            if pos + width > len(bits):
                raise ValueError("Truncated LTP section")
            part = int(bits[pos:pos + width], 2)
            bands += part
            pos += width
            if part < (1 << width) - 1:
                break
        if not 1 <= bands <= (14 if width == 3 else 49) or book == 12:
            raise ValueError("Unexpected LTP band map")
        if book == 11:
            result.append("11111" * bands)
            bounded += bands
        else:
            result.append(f"{book:05b}" + bits[start:pos])
    return "".join(result), bounded
```

### [`er_ltp_packets`](../tests/fixtures/scalable_encoder.py#L125)

The channel count in row 80 already specifies a pair. Strip the leading three-bit ID and trailing three-bit end marker from FAAC’s independent pair. For row 84, first rewrite the right ear so the left ear’s original offsets still work. Preserve the tag and both channels. Reject a shared window because its prediction instructions would need to move.

```python
def er_ltp_packets(raw, rate, channels, section_map=None):
    """Turn FAAC's independent LTP elements into type 19 frames.

    The mono or stereo configuration already names the element, so
    remove its three-bit identifier and the three end bits. With an
    independent window per ear the prediction instructions stay where
    they are. This conversion is specific to our FAAC 1.28 settings.
    """
    data = Path(raw).read_bytes()
    index = {44100: 4, 48000: 3}[rate]
    packets = []
    # FAAC reports bit positions within the original ADTS frame. The
    # ordinary recipe needs no map and emits the original section bits.
    entries = iter(section_map) if section_map is not None else None
    bounded = 0
    pos = 0
    while pos < len(data):
        header = data[pos:pos + 7]
        length = (int.from_bytes(header[3:6], "big") >> 5) & 8191
        if (len(header) < 7 or header[:2] != b"\xff\xf1" or header[2] != 192 + 4 * index or
                header[3] >> 6 != channels or header[6] & 3 or not 7 < length <= len(data) - pos):
            raise ValueError(f"Unexpected LTP transport header at byte {pos}")
        bits = "".join(f"{b:08b}" for b in data[pos + 7:pos + length])
        pos += length
        if entries is not None:
            # Work backwards so rewriting the right ear cannot move
            # any offset still needed to find the left ear.
            rows = [next(entries, None) for _ in range(channels)]
            limit = len(bits)
            for row in reversed(rows):
                if not row:
                    raise ValueError("Missing FAAC section positions")
                start, width, end = row
                start -= 56  # Remove the seven-byte ADTS header.
                end -= 56
                if width not in (3, 5) or not 0 <= start <= end <= limit:
                    raise ValueError("Invalid FAAC section positions")
                sections, count = resilient_sections(bits[start:end], width)
                bits = bits[:start] + sections + bits[end:]
                bounded += count
                limit = start
        # FAAC inserts its name in a leading fill element. Its four-bit
        # length of 15 means 14 plus the next eight bits, in bytes.
        if bits.startswith("110"):
            count = int(bits[3:7], 2)
            bits = bits[7:]
            if count == 15:
                count = 14 + int(bits[:8], 2)
                bits = bits[8:]
            bits = bits[count * 8:]
        # A shared pair would need its prediction fields moved. Refuse
        # it and any packet missing its end marker or normal padding.
        expected = "000" if channels == 1 else "001"
        end = len(bits.rstrip("0"))
        if (end < 26 or len(bits) - end > 7 or bits[end - 3:end] != "111" or
                bits[:3] != expected or (channels == 2 and bits[7] != "0")):
            raise ValueError("Expected one independent LTP element")
        body = bits[3:end - 3]
        packets.append(int(body + "0" * (-len(body) % 8), 2).to_bytes((len(body) + 7) // 8, "big"))
    if entries is not None and (next(entries, None) is not None or not bounded):
        raise ValueError("Expected one section map per channel and actual virtual books")
    if not packets:
        raise ValueError("No LTP frames to convert")
    return packets
```

### [`write_packet_movie`](../tests/fixtures/scalable_encoder.py#L191)

With 863 packets of 1,024 samples at 44.1 kHz the duration is 20.039 seconds. The byte sizes can all differ while the clock advances in identical steps. One chunk keeps their order and needs one offset. When the description grows by a byte, each enclosing descriptor length must also grow by one.

```python
def write_packet_movie(packets, rate, channels, target, mode):
    """Store complete packets under the selected configuration.

    The table has one entry per packet. Its 1,024-sample duration lets
    the player display the same clock for one or two recorded channels.
    """
    count = len(packets)
    duration = count * 1024
    times = struct.pack(">5I", 0, 0, 0, rate, duration)
    identity = struct.pack(">9I", 65536, 0, 0, 0, 65536, 0, 0, 0, 1 << 30)
    movie = mp4_box(b"mvhd", times + struct.pack(">IH", 65536, 256) + bytes(10) +
                    identity + bytes(24) + struct.pack(">I", 2))
    track = mp4_box(b"tkhd", struct.pack(">6I", 7, 0, 0, 1, 0, duration) +
                    bytes(12) + bytes.fromhex("01000000") + identity + bytes(8))
    clock = mp4_box(b"mdhd", times + bytes.fromhex("55c40000"))
    handler = mp4_box(b"hdlr", bytes(8) + b"soun" + bytes(12) + b"Audio\0")
    data = mp4_box(b"url ", struct.pack(">I", 1))
    refs = mp4_box(b"dinf", mp4_box(b"dref", struct.pack(">II", 0, 1) + data))
    asc = configuration(rate, channels, mode)
    payload = b"".join(packets)
    average = round(len(payload) * 8 * rate / duration)
    params = b"\x40\x15" + (1536).to_bytes(3, "big") + struct.pack(">II", 0, average)
    # Each descriptor counts the bytes inside it. Including the fourth
    # settings byte for ER Scalable increases all three lengths by one.
    decoder = bytes([4, len(params) + 2 + len(asc)]) + params + bytes([5, len(asc)]) + asc
    descriptor = mp4_box(b"esds", bytes(4) + bytes([3, 6 + len(decoder), 0, 1, 0]) + decoder + b"\x06\x01\x02")
    audio = mp4_box(b"mp4a", bytes(6) + b"\0\1" + bytes(8) +
                    struct.pack(">HHII", channels, 16, 0, rate << 16) + descriptor)
    header = mp4_box(b"ftyp", b"isom" + bytes(4) + b"isommp42")
    tables = mp4_box(b"stsd", struct.pack(">II", 0, 1) + audio)
    tables += mp4_box(b"stts", struct.pack(">4I", 0, 1, count, 1024))
    tables += mp4_box(b"stsc", struct.pack(">5I", 0, 1, 1, count, 1))
    tables += mp4_box(b"stsz", struct.pack(f">{count + 3}I", 0, 0, count, *map(len, packets)))
    tables += mp4_box(b"stco", struct.pack(">III", 0, 1, len(header) + 8))
    media = mp4_box(b"minf", mp4_box(b"smhd", bytes(8)) + refs + mp4_box(b"stbl", tables))
    body = movie + mp4_box(b"trak", track + mp4_box(b"mdia", clock + handler + media))
    target.write_bytes(header + mp4_box(b"mdat", payload) + mp4_box(b"moov", body))
```

### [`inspect_scalable`](../tests/fixtures/scalable_encoder.py#L230)

For row 72 the duration follows from 863 packets of 1,024 pairs divided by 44,100. A wrong layer or a total size that reaches into the movie metadata invalidates the fixture even if a desktop tool can open it. For ER LTP we also count predicted bands in the final file so that silence with a type 19 label cannot pass.

```python
def inspect_scalable(target, rate, channels, mode="SCL"):
    """Check our own single-chunk files without asking FFmpeg to decode unusual AAC profiles.

    Match the layer and layout before using the packet count as a clock.
    This structural check cannot substitute for comparing the decoded audio.
    """
    data = Path(target).read_bytes()
    config = configuration(rate, channels, mode)
    media = data.index(b"mdat")
    end = media - 4 + int.from_bytes(data[media - 4:media], "big")
    record = data.index(b"esds", end)
    pos = data.index(b"stsz", record) + 12
    count = int.from_bytes(data[pos:pos + 4], "big")
    seconds = count * 1024 / rate
    if not 19.7 < seconds < 20.3 or bytes([5, len(config)]) + config not in data[record:record + 48]:
        raise ValueError("Expected a 20-second AAC fixture with the requested configuration")
    sizes = struct.unpack_from(f">{count}I", data, pos + 4)
    if min(sizes) < 1 or max(sizes) > 1536 or sum(sizes) != end - media - 4:
        raise ValueError("AAC packet table does not match the audio")
    if mode in ("ER-LTP", "LTP-VCB"):
        # Inspect the final file. Four tag bits, an optional independent
        # pair flag and eight gain bits precede the first window.
        start = 12 + (channels == 2)
        used = 0
        pos = media + 4
        for size in sizes:
            bits = "".join(f"{b:08b}" for b in data[pos:pos + min(12, size)])
            pos += size
            if bits[start + 1:start + 3] == "10" or bits[start + 10:start + 12] != "11":
                continue
            bands = min(40, int(bits[start + 4:start + 10], 2))
            # Skip the 11-bit delay and three-bit gain index. At least
            # one band must ask for sound from a previous frame.
            first = start + 26
            if len(bits) >= first + bands and "1" in bits[first:first + bands]:
                used += 1
        if not used:
            raise ValueError("ER AAC-LTP clip never exercises prediction")
    return [rate, round(seconds, 3), round(len(data) * 8 / seconds / 1000, 1)]
```
