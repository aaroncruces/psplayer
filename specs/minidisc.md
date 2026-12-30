# Original MiniDisc ATRAC1

Play **05 - Kaizin.aea** and look for AT1 and the small chip. The PSP
does the math for this recording on its main CPU. Change to row two
and Sony's ATRAC3plus service takes over. The chip tells you which
decoder will run. It cannot measure actual battery drain.

## Follow one packet

```mermaid
flowchart TD
    Open[Cross on an AEA file] --> Check[Check the header and length]
    Check -->|Incomplete| Error[Keep the failed song selected]
    Check -->|Valid| Load[Load codecs/at1.prx]
    Load --> Input[Read 212 or 424 bytes]
    Input --> Unpack[Recover frequency values for one ear]
    Unpack -->|Invalid group| Error
    Unpack --> Transform[Make three waves and blend the boundaries]
    Transform --> Merge[Combine low and middle then add delayed high]
    Merge --> Stereo{Another ear in the packet?}
    Stereo -->|Yes| Unpack
    Stereo -->|No| Submit[Submit 512 stereo pairs]
    Submit -->|More| Input
    Submit -->|Done| Close[Drain and unload]
```

A stereo AEA begins with a 2,048-byte header. At byte 264 the channel
count tells [audio_atrac](playback-review.md#audio_atrac) to read one
or two 212-byte units per packet. A one-second bookmark skips 86 packets,
about 998 milliseconds. This is a packet boundary. The first packet after a
seek starts with empty filter history. Sample-exact seeking is unverified.

[open_atrac](playback-review.md#open_atrac) chooses the module. AEA skips
both firmware reservations used for later ATRAC generations. Each
[pcm_read](playback-review.md#pcm_read) needs one 512-pair block every
11.61 ms. The two 2 KiB speaker rows alternate so one can play while
the worker fills the other. The workspace belongs to this module and
uses no heap. Closing returns it after the channel drains.

The format layout and filter weights can be checked against
[atracdenc's MiniDisc tables](https://github.com/dcherednik/atracdenc/blob/cb170709f836cb43dc0312455188c791159d81dc/src/atrac/at1/atrac1.h),
[the ATRAC1 format tables](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/atrac1data.h)
and [the shared synthesis filter](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/atrac.c).
The PSP implementation uses its own fixed buffers and a small Fourier
transform in C. FFmpeg is used for the independent desktop comparison.

## Check a recording on the computer

Start with a local stereo WAV at 44,100 Hz. Use an empty work directory
under tmp for the generated audio. The paths below assume the project root.

```sh
work=$(mktemp -d tmp/at1.XXXXXXXX)
atracdenc -e atrac1 -i input.wav -o "$work/input.aea"
ffmpeg -v error -i "$work/input.aea" -f s16le "$work/reference.pcm"
cc -O2 -Wall -Isrc tests/check-atrac1.c -lm -o "$work/check"
tail -c +2049 "$work/input.aea" | "$work/check" "$work/reference.pcm"
bash scripts/ppsspp-test.sh --atrac
```

**Desktop check** — 5,193,728 signed samples from Kaizin and 532,480
from a 440 Hz tone matched the reference within one 16-bit unit. A
deliberately overfull packet failed without publishing sound.

**Emulator check** — A stereo tone and its mono equivalent both gave
five cycles per 512-pair row. Both ears were identical on mono. The
other four rows played through the native interfaces. A broken file
stayed stopped and manual MP3 selection worked.

**PSP-3000 listening test** — The listener reported that the stereo
Kaizin AEA sounded good. Mono was checked in PPSSPP only. We have
not measured battery drain or CPU load. The [PSP music guide](https://manuals.playstation.net/document/en/psp/current/music/filetypes.html)
and [SDK codec list](https://pspdev.github.io/pspsdk/pspaudiocodec_8h_source.html)
identify ATRAC3 and ATRAC3plus. Neither lists original ATRAC1.

## Functions in at1.c

### [`prepare`](../src/modules/codecs/at1.c#L73)

At scale index 15 the input is unchanged. Move up three entries and it doubles. Preparing 64 gains once saves an exponent calculation for every group.

<details>
<summary>Read the full function</summary>

```c
static void prepare(void) {
    const float pi = 3.14159265358979323846f;
    /* These are the 24 distinct weights of the ATRAC 48-tap filter.
     * Doubling compensates for inserting a second output per input. */
    static const float half[24] = {
        -1.461907e-5f, -9.205479e-5f, -5.6157569e-5f, 3.0117269e-4f,
        2.422519e-4f, -8.5293897e-4f, -5.205574e-4f, 2.0340169e-3f,
        7.8333891e-4f, -4.2153862e-3f, -7.5614988e-4f, 7.8402944e-3f,
        -6.1169922e-5f, -1.344162e-2f, 2.4626821e-3f, 2.1736089e-2f,
        -7.801671e-3f, -3.4090221e-2f, 1.880949e-2f, 5.4326009e-2f,
        -4.3596379e-2f, -9.9384367e-2f, 1.3207909e-1f, 4.6424159e-1f
    };
    /* Each step fills the same distance in from either end of the filter. */
    for (int i = 0; i < 24; ++i) taps[i] = taps[47 - i] = 2 * half[i];
    /* Sample at the center of each fade step to avoid an abrupt edge. */
    for (int i = 0; i < 32; ++i) window[i] = sinf(pi * (i + 0.5f) / 64);
    /* Fill all six-bit choices. Gain index 15 gives one and 18 gives two.
     * The largest Fourier step also needs exactly 64 distinct rotations. */
    for (int i = 0; i < 64; ++i) {
        gains[i] = exp2f((i - 15) / 3.0f);
        roots[i] = (Point){cosf(pi * i / 64), -sinf(pi * i / 64)};
    }
    /* Each pass sets up one of the three legal block sizes. */
    for (int mode = 0; mode < 3; ++mode) {
        const int sizes[] = {32, 128, 256};
        int size = sizes[mode];
        /* Two real inputs share each point. One eighth of a step before
         * and after the Fourier sum gives the cosine transform its offset. */
        for (int i = 0; i < size / 2; ++i) {
            float angle = pi * (i + 0.125f) / size;
            phase[mode][i] = (Point){cosf(angle), -sinf(angle)};
        }
    }
    memset(ear, 0, sizeof(ear)); /* Begin with silence in both ears. */
    bank = 0;
}
```

</details>

### [`rotate`](../src/modules/codecs/at1.c#L120)

Set the second point to (1,0). The output now equals the first point. The Fourier loop uses this identity at the beginning of every group.

<details>
<summary>Read the full function</summary>

```c
static inline Point rotate(Point a, Point b) {
    return (Point){a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x};
}
```

</details>

### [`synthesize`](../src/modules/codecs/at1.c#L138)

Watch a drum attack. Four blocks of 32 fill the same space as one long block of 128. The last sixteen values in each block are saved for the next overlap, including across packet boundaries.

<details>
<summary>Read the full function</summary>

```c
static void synthesize(float *data, int size, int reverse, float *tail) {
    int count = size / 2; /* Two real values fit in each complex point. */
    const Point *angles = phase[size == 32 ? 0 : size == 128 ? 1 : 2];
    /* Insert each successive point at its bit-reversed index. For eight
     * points the first four destinations are 0, 4, 2, 6. This lets the
     * first round combine the most distant inputs side by side. */
    for (int i = 0, target = 0; i < count; ++i) {
        int a = 2 * i, b = size - 1 - a;
        Point pair = reverse ? (Point){data[b], data[a]} : (Point){data[a], data[b]};
        bins[target] = rotate(pair, angles[i]);
        int bit = count / 2; /* Add one starting at the most significant bit. */
        /* Clear consecutive ones from the left until the first zero.
         * At the final point bit becomes zero and no more writes follow. */
        while (target & bit) {
            target ^= bit;
            bit >>= 1;
        }
        target |= bit;
    }
    /* Double the length of each partial sum until it covers every point. */
    for (int half = 1; half < count; half *= 2) {
        /* Move one complete group at a time, joining its two halves. */
        for (int base = 0; base < count; base += 2 * half) {
            /* Each pair gets one angle. A smaller group takes larger
             * steps through the same half-circle of 64 rotations. */
            for (int j = 0; j < half; ++j) {
                int i = base + j;
                Point a = bins[i], b = rotate(bins[i + half], roots[j * (64 / half)]);
                bins[i] = (Point){a.x + b.x, a.y + b.y};
                bins[i + half] = (Point){a.x - b.x, a.y - b.y};
            }
        }
    }
    /* The last rotation unpacks the two real answers in mirrored order.
     * All the input is now in bins, so data can hold the result. */
    for (int i = 0; i < count; ++i) {
        Point p = rotate(bins[i], angles[i]);
        data[2 * i] = p.y;
        data[size - 1 - 2 * i] = -p.x;
    }
    /* Save the end before shifting the body 16 places to the right.
     * A 32-value attack has no middle. It is all overlap and history. */
    float next[16];
    memcpy(next, data + size - 16, sizeof(next));
    memmove(data + 32, data + 16, (size - 32) * sizeof(float));
    /* Read the first 16 values in reverse into a copy. Otherwise writing
     * sample zero would overwrite the value needed for sample fifteen. */
    float head[16];
    memcpy(head, data, sizeof(head));
    /* Each iteration fills both ends of the 32-sample crossfade. */
    for (int i = 0; i < 16; ++i) {
        data[i] = tail[i] * window[31-i] - head[15-i] * window[i];
        data[31-i] = tail[i] * window[i] + head[15-i] * window[31-i];
    }
    memcpy(tail, next, sizeof(next));
}
```

</details>

### [`join_bands`](../src/modules/codecs/at1.c#L208)

Two 128-sample inputs become 256 samples. A second pass gives 512. Each pass has a separate history so its start sounds continuous with the previous packet.

<details>
<summary>Read the full function</summary>

```c
static void join_bands(const float *low, const float *high, int count, float *delay, float *out) {
    memcpy(work, delay, 46 * sizeof(float));
    /* Append one sum and one difference per input time. This splits the
     * work into the alternating phases of the two-times output clock. */
    for (int i = 0; i < count; ++i) {
        work[46 + 2*i] = low[i] + high[i];
        work[47 + 2*i] = low[i] - high[i];
    }
    /* Advance two positions at a time to produce exactly count pairs. */
    for (int i = 0; i < 2 * count; i += 2) {
        float even = 0, odd = 0;
        /* Each pass adds two neighbors. Stop after all 48 filter weights.
         * The two results are consecutive times in the same ear. */
        for (int k = 0; k < 48; k += 2) {
            even += work[i+k+1] * taps[k+1];
            odd += work[i+k] * taps[k];
        }
        out[i] = even;
        out[i+1] = odd;
    }
    memcpy(delay, work + 2 * count, 46 * sizeof(float));
}
```

</details>

### [`bits`](../src/modules/codecs/at1.c#L243)

Start at bit seven of 01 A0 in hexadecimal and read four bits. One comes from the first byte and 101 from the next. The answer is binary 1101, or 13.

<details>
<summary>Read the full function</summary>

```c
static inline unsigned bits(const unsigned char *unit, int *bit, int width) {
    const unsigned char *p = unit + *bit / 8;
    unsigned value = p[0] << 16 | p[1] << 8 | p[2];
    int shift = 24 - (*bit % 8) - width;
    *bit += width;
    /* Discard bits after the field, then mask away the earlier ones. */
    return (value >> shift) & ((1u << width) - 1);
}
```

</details>

### [`unpack`](../src/modules/codecs/at1.c#L264)

Follow the second low-frequency group. With long blocks it starts at position eight. With short blocks it starts 32 places from the beginning. A group that crosses the packet boundary fails before reading any of its values.

<details>
<summary>Read the full function</summary>

```c
static int unpack(const unsigned char *unit, History *history) {
    static const unsigned char groups[8] = {20,28,32,36,40,44,48,52};
    /* Number of frequencies in a group. The first nine widths repeat
     * four times each, and the final two repeat eight times each. */
    static const unsigned char widths[] = {8,4,8,6,6,6,7,9,10,12,20};
    int mode[3] = {unit[0] >> 6, unit[0] >> 4 & 3, unit[0] >> 2 & 3};
    /* Zero means short blocks. The only long codes are 2, 2 and 3. */
    if ((mode[0] & 1) || (mode[1] & 1) || (mode[2] && mode[2] != 3)) return 0;
    int count = groups[unit[1] >> 5]; /* First three bits of byte one. */
    int bit = 16, length[52], gain[52]; /* Skip both header bytes. */
    /* Even 52 groups use just 520 header bits, safely inside one unit. */
    for (int i = 0; i < count; ++i) length[i] = bits(unit, &bit, 4);
    /* The second pass pairs each six-bit volume with its existing width. */
    for (int i = 0; i < count; ++i) gain[i] = bits(unit, &bit, 6);
    memset(band, 0, sizeof(band)); /* Omitted high frequencies stay silent. */
    int position = 0; /* Next position in the long layout. */
    /* Every group covers the next run of frequencies. Stop after the
     * declared groups, even when some widths cost zero bits. */
    for (int i = 0; i < count; ++i) {
        int region = i < 20 ? 0 : i < 36 ? 1 : 2;
        int n = widths[i < 36 ? i / 4 : 9 + (i - 36) / 8];
        int start = position;
        /* Short blocks interleave four or eight sets. For example group
         * one in the low band starts at 32 instead of directly after 8. */
        if (!mode[region]) {
            int sets = region == 2 ? 8 : 4;
            int origin = region == 2 ? 256 : region * 128;
            int block = (i - (region == 2 ? 36 : 0)) % sets;
            start = origin + block * 32 + (position - origin - block * n) / sets;
        }
        position += n;
        /* A zero width means the pre-cleared values are already right. */
        if (!length[i]) continue;
        int width = length[i] + 1; /* Code one uses two signed bits. */
        /* Reject an impossible group before a read can reach the next ear. */
        if (bit + n * width > BITS) return 0;
        int sign = 1 << (width - 1);
        float scale = gains[gain[i]] / (sign - 1);
        /* Flip the sign bit and subtract its weight to read signed values.
         * In three bits 111 becomes 011 minus four, or minus one. */
        for (int j = 0; j < n; ++j) {
            int raw = bits(unit, &bit, width);
            band[start + j] = ((raw ^ sign) - sign) * scale;
        }
    }
    /* Rebuild each band in turn. A long block takes the entire band. */
    for (int i = 0; i < 3; ++i) {
        int total = i == 2 ? 256 : 128;
        int size = mode[i] ? total : 32;
        /* Move by the exact transform length until every sample is ready. */
        for (int j = 0; j < total; j += size)
            synthesize(band + i * 128 + j, size, i != 0, history->tail[i]);
    }
    /* The caller can now combine the three time-domain waves. */
    return 1;
}
```

</details>

### [`render`](../src/modules/codecs/at1.c#L331)

A full row contains 512 pairs, 1,024 shorts or 2,048 bytes. For mono compare positions zero and one. Both contain the first sample.

<details>
<summary>Read the full function</summary>

```c
static int render(int16_t **samples) {
    /* Stereo has two independent 212-byte units. Mono only needs one
     * pass and we copy its values into both speaker positions below. */
    for (unsigned ch = 0; ch < channels; ++ch) {
        History *h = &ear[ch];
        /* Failure in either ear discards the entire stereo row. */
        if (!unpack(packet + ch * UNIT, h)) return -1;
        join_bands(band, band + 128, 128, h->delay[0], merged);
        float high[39 + 256]; /* Last 39 followed by all current high samples. */
        memcpy(high, h->high, sizeof(h->high));
        memcpy(high + 39, band + 256, 256 * sizeof(float));
        memcpy(h->high, high + 256, sizeof(h->high));
        join_bands(merged, high, 256, h->delay[1], wave);
        /* Clamp before rounding. Casting an over-loud value straight to
         * a short would turn a loud positive peak into a negative click. */
        for (int i = 0; i < PAIRS; ++i) {
            float v = wave[i];
            int value = v > 32767 ? 32767 : v < -32768 ? -32768 : (int)(v + (v < 0 ? -0.5f : 0.5f));
            output[bank][2*i + ch] = value;
            /* With only one input no right unit will follow this one. */
            if (channels == 1) output[bank][2*i + 1] = value;
        }
    }
    *samples = output[bank];
    bank ^= 1; /* Keep this row intact until its successor reaches the PSP. */
    return PAIRS;
}
```

</details>

### [`at1_decode`](../src/modules/codecs/at1.c#L370)

The worker owns the file. Calling this function borrows the module’s working memory until one packet is complete. Its return restores the player’s register even on an error.

<details>
<summary>Read the full function</summary>

```c
static int at1_decode(int16_t **samples) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = render(samples);
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* Only a positive result gives the caller a speaker address. */
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/at1.c#L390)

Two sound units in a packet give 424 bytes. The player supplies that number and a place to write two addresses. A mismatch returns without writing either.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    AtracLink *link = argp;
    /* A stale player or an ATRAC3 request cannot safely use these rows. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION ||
        !link->decoder || link->pairs != PAIRS ||
        (link->bytes != UNIT && link->bytes != 2 * UNIT)) return 1;
    channels = link->bytes / UNIT;
    prepare();
    *link->decoder = (AtracDecoder){packet, at1_decode};
    /* Both borrowed addresses remain valid until the worker stops us. */
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/at1.c#L413)

The player has already given up the last speaker row. No separate allocation survives the unload.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No audio worker can still be writing into the module. */
    return 0;
}
```

</details>

## Functions in check-atrac1.c

### [`main`](../tests/check-atrac1.c#L28)

Check the end of both files as well as their contents. A test that compared only their common prefix would miss a decoder that silently dropped the last packet.

<details>
<summary>Read the full function</summary>

```c
int main(int argc, char **argv) {
    /* Require the reference before reading anything from the pipe. */
    if (argc != 2) return 1;
    FILE *reference = fopen(argv[1], "rb");
    /* No open reference means there can be no useful comparison. */
    if (!reference) return 1;
    channels = 2;
    prepare();
    int16_t *actual = NULL; /* Borrowed until the next packet. */
    int16_t expected[PAIRS * 2]; /* [0,1024) shorts, left and right alternating. */
    unsigned long compared = 0;
    int result = 1; /* Cleanup reports failure unless every check passed. */
    size_t n;
    /* Read 424 bytes at a time. An incomplete final packet fails below.
     * At clean end check the reference has no leftover samples either. */
    while ((n = fread(packet, 1, sizeof(packet), stdin)) != 0) {
        /* Bad data or an early end in either file invalidates the comparison. */
        if (n != sizeof(packet) || render(&actual) != PAIRS ||
            fread(expected, 1, sizeof(expected), reference) != sizeof(expected)) goto done;
        /* Walk the interleaved row, stopping on the first difference large
         * enough to survive rounding. Subtract in int to avoid short overflow. */
        for (int i = 0; i < PAIRS * 2; ++i) {
            int delta = actual[i] - expected[i];
            /* Never count a different sample as a success. */
            if (delta < -1 || delta > 1) goto done;
            ++compared;
        }
    }
    /* Empty input, a read error or extra reference data all fail the test. */
    if (!compared || ferror(stdin) || fgetc(reference) != EOF || ferror(reference)) goto done;
    /* Force an impossible width table. Even the largest legal group count
     * cannot fit 16 bits per frequency in a 212-byte unit. */
    memset(packet, 255, sizeof(packet));
    packet[0] = 0xac; /* Legal long blocks in all bands. */
    actual = NULL;
    /* Reject the packet without handing stale samples to the caller. */
    if (render(&actual) != -1 || actual) goto done;
    printf("PASS %lu samples within one unit and invalid width rejection\n", compared);
    result = 0;
done:
    fclose(reference);
    /* Every path after opening the file returns it before reporting. */
    return result;
}
```

</details>
