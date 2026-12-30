# AAC-SSR on the PSP-3000

A song can open normally and fail as soon as the first change in volume
inside the compressed sound reaches the decoder. We can reproduce this
with four synthetic packets. No copyrighted test song or download is
required. This is a diagnostic test, not a certified conformance stream.

Scalable Sampling Rate (SSR) splits the sound into four frequency ranges.
The file can tell the decoder to change the gain of a range independently.
The test keeps two spectral values active, one below and one above the
first boundary. On the fourth packet it adds a gain instruction in the
second range. The listener's volume buttons have nothing to do with it.

## Native test

Run `python3 -B tests/psplink/aac_ssr.py` at the project root.
The script makes `tmp/ssr/cases.bin` and six unpadded ADTS signals.
The first signal at each clock is LC, the second carries the SSR profile
without any gain data, and the third adds gain data from packet four.
The first two trials have identical raw payloads after the probe strips
the seven-byte headers. They check that the setup works.

Use the [silent probe](he-aac.md#observe) on this case file. It takes
`ms0:/cases.bin` in PPSSPP or `host0:/he/cases.bin` with the usb argument
in PSPLink. Preserve any existing cases and reports before testing.
Inspect the resulting file with
`python3 -B tests/psplink/aac_ssr.py path/to/report.bin`.
The test never opens the speakers. It inspects the firmware's output
count and whether the original fill pattern survived.

| Full-rate input | PPSSPP | PSP-3000 |
| --- | --- | --- |
| LC control | Wrote samples | Wrote samples |
| Same raw packets without gain | Wrote samples | Wrote samples |
| Raw SSR with gain | No output on the last packet | Rejected packet 4 with `0x807f00fd` |
| SSR with ADTS headers intact | No output on the last packet | Rejected packet 1 |

Both 44.1 and 48 kHz gave these results. Stage 4 is packet one,
so stage 7 is packet four. A status of zero with no samples on the
emulator is insufficient evidence of playback.

## Software checks on the computer

- FAAD2 2.11.2 accepted the two LC configurations and rejected both
  SSR configurations in NeAACDecInit2. Enabling SSR_DEC in a separate
  compile exposed mismatched function signatures and an undefined
  channel variable. Its gain function fills the envelope with ones.
- FDK-AAC 2.0.3 rejected the SSR configuration. Its LC control decoded.
- A separate host build from [our FFmpeg 0.8.2 source](../src/third_party/ffmpeg-0.8.2/libavcodec/aacdec.c)
  decoded the LC file and rejected MPEG-4 audio object type 3 in M4A.
  The modern desktop decoder produced byte-identical samples for LC
  and SSR with gain at each rate. [FFmpeg describes skipping the gain data](https://ffmpeg.org/pipermail/ffmpeg-cvslog/2018-February/112771.html).
  These samples cannot serve as a trusted listening reference.

## Playing the test songs

In Browse, open Format Battery and play 65 Bouto. Each excerpt uses
the same 20 seconds as its other versions in the album. Listen for a
repeating pulse when the second band changes level. The player should
remove the temporary boost before sending samples to the speakers.

| Row | File | Channels | Clock | PC signal to error | PSP longest gap between blocks excluding driver time |
| --- | --- | --- | --- | --- | --- |
| 65 | Bouto, M4A | stereo | 44.1 kHz | 45.0 dB | 12.042 ms |
| 66 | Yoku, MP4 | stereo | 48 kHz | 50.5 dB | 12.096 ms |
| 67 | Ao No Waltz, MP4 | mono | 44.1 kHz | 48.6 dB | 7.031 ms |
| 68 | Kotonoha, M4A | mono | 48 kHz | 50.6 dB | 7.211 ms |
| 69 | Ao No Waltz, M4A | stereo | 44.1 kHz | 49.0 dB | 11.986 ms |

These are experimental results for long windows. A window is the
section of sound processed together. The decoder understands a sequence
of 1024-sample blocks with four long transforms each. It rejects short
and transition windows at packet read time. The header alone cannot
tell Browse about a later window change, so an AAC-SSR badge can still
lead to a playback error on another encoder's file. Standalone ADTS
playback remains LC only. No independent SSR reference recording has
been verified. The original WAVs, generated music and measured manifest
stay local. The [recipe](../tests/fixtures/mixed.tsv) is tracked.

### What lives in the module

The [profile check](aac-playback.md#aac_profile) recognizes type 3
in the M4A or audio MP4 configuration. For example, 1A 10 encodes
44.1 kHz stereo. The [reader](playback-review.md#open_aac) chooses
`codecs/ssr.prx`. It loads under the same initialization guard as the
other AAC workers. [Module startup](aac-main.md#module_start) validates
the message before publishing any pointers. The private 512 KiB heap,
64 KiB worker stack and channel histories live only while this decoder
is loaded. [Close](aac-main.md#module_stop) joins the worker and closes
FAAD2 before unload. A failed start leaves no published decoder.

Code from FAAD2 is copyright (c) Nero AG, www.nero.com.
Thanks to M. Bakker, Nero AG and the [FAAD2 contributors](https://github.com/knik0/faad2/tree/2.11.2).
Use the [bundled archive](../src/third_party/faad2-2.11.2.tar.gz),
[notice](../src/modules/codecs/licenses/faad2.txt) and
[distribution review](aac-main.md#distribution-review-required).
Both package trees contain the module. Before distributing builds,
include the corresponding changes and resolve the existing license review.

The [build patch](../src/modules/codecs/ssr.patch) applies to a separate
extraction only. It supplies the correct stereo channel indices, starts
the filter history in silence, starts the inverse gains at one and
rejects other window lengths. FAAD2 reads codewords, reconstructs
frequencies and performs the inverse transform. The new
[synthesis routine](#ssr_decode) handles band order, gain, overlap and
recombination following sections 15 and 16 of
[ISO/IEC 13818-7](https://ossrs.net/lts/zh-cn/assets/files/ISO_IEC_13818-7-AAC-2004-67b015c6ddfc9a4af83665738477124a.pdf).
It replaces the unfinished upstream ssr.c. Main and LTP still use the
unpatched build. The SDK warns about four discarded const qualifiers
in the unused upstream ssr_ifilter_bank routine. Our code calls the
underlying transform directly.

```text
one channel, 1024 frequency values
   0..255      256..511      512..767      768..1023
   forward     reverse       forward       reverse
      |            |             |             |
      +------- 512 samples per band -----------+
              left 256       right 256
              + old tail     save for next time
                    |
          4 bands × 256 new values
                    |
     24 delays × 4 phases = 96 filter weights per band
                    |
          1024 speaker samples
```

The [CPU indicator](003-now-playing.md#song_uses_cpu) and
[badge](003-now-playing.md#song_badges) distinguish this path from
hardware AAC. Both states use separate 28 × 6 drawings in all four
themes at column 432, rows 12 and 18 of the resident menu page.
The English and Spanish dictionaries supply the fallback and detail labels.

## Verification

1. Run `./pspdev.sh make -j5 all usb-input volume-test`. The build
   prepares the patched source under `.build/faad2-ssr` and includes
   ssr.prx in the installation check. The targeted package checks passed
   for the development and standalone trees, both languages and four themes.
2. With NumPy and a host C compiler run `python3 -B tests/check-ssr.py`.
   The [test](../tests/check-ssr.py) generates independent noise for each
   speaker, checks each channel's RMS error against five percent of its
   source level and then forces a short window. Both rates and channel
   counts passed with about 28 dB signal to error and zero samples
   accepted from the invalid packet. The initial trial at a strict
   28 dB cutoff measured 27.96 dB on 48 kHz mono. The per-speaker check
   uses the same five percent limit for every case.
3. The [fixture builder](format-battery.md#encode) now calls the
   [PC encoder](#encode_ssr) and remuxes the resulting packets. For the
   music comparison, decode the raw payloads with the patched library,
   discard the first 48 samples per speaker and compare against the
   same faded WAV excerpt at source level. All correlations exceeded
   0.99998. Testing our own encoder and decoder together can hide a
   shared interpretation error.
4. PPSSPP first and PSPLink second each opened every track exactly once
   and accepted 882688 stereo pairs at 44.1 kHz or 960512 at 48 kHz,
   with zero gaps over one block period in the muted runs. A separate
   PSP run showed the CPU chip, normal and selected badges, MONO on
   67 and 68 only, and AAC-SSR in Song information. The installed
   standalone player, sleep and resume have not been tested for SSR.

**First listening test** — the listener reported that 67 sounded softer
and perhaps less bright than the stereo original. The test encoder had
halved the input. Removing that step restored 6.02 dB without clipping
in these excerpts. The mono mix itself is 1.41 dB below the stereo
excerpt in RMS level. The decoder and system volume are unchanged.

### Level comparison

Play rows 69 and 70 back to back. These use the same stereo passage
of Ao No Waltz in AAC-SSR and 16-bit WAV. To isolate the effect of
mono, compare row 67 with row 71. The latter is the exact mono input
to the test encoder. The decoder's 48-sample filter delay is accounted
for in the comparison. On the PC the measured levels of corresponding
channels differ by less than 0.001 dB. Across 5–10 and 10–15 kHz,
the differences in band energy are below 0.01 dB. At 15–20 kHz the
largest difference is 0.061 dB. These are file measurements. They
cannot tell us how the PSP's speakers sound to the listener.

The corrected seven-row run passed in PPSSPP and on the PSP. Each SSR
file produced the same sample count as before at its respective rate.
The two WAVs each delivered 882000 pairs. All seven opened once and
no measured gaps exceeded one output block.

**Second listening test** — the listener reported that the corrected
Ao No Waltz comparison sounded good on the regular PSP volume build.

## Function review

### [`ssr_packet`](../tests/psplink/aac_ssr.py#L14)

Compare packet indices 2 and 3 with the gain switch on. Index 2 uses
a single zero. Index 3 carries fifteen bits describing the change, so
the stored packet length grows. The last three bits before padding
still close the packet. Asking for gain on an LC control raises an
error before the script can publish a misleading comparison.

```python
def ssr_packet(rate, number, profile=3, gain=True):
    """Build one mono packet with the same spectral values in each trial.

    Packet numbers start at zero. Type 2 gives the ordinary LC control.
    Type 3 selects Scalable Sample Rate. By keeping the first three raw
    packets identical we can tell a refusal at setup from one that begins
    exactly where the gain instructions appear.
    """
    if rate not in (44100, 48000) or profile not in (2, 3) or (profile == 2 and gain):
        raise ValueError("Use 44.1 or 48 kHz and enable gain only on SSR")
    # One mono element, instance zero, global scale 192. A long sine
    # window describes 28 scale-factor bands with prediction turned off.
    start = "0000000" + "11000000" + "0000" + "011100" + "0"
    # Each section gives a four-bit codebook and five-bit band count.
    # Books 1, 0 and 1 put energy at both ends of these 28 bands.
    # The middle 26 need no values. The two active bands keep the
    # same scale (two zero codes). Disable pulses and temporal shaping.
    sections = "000100001" + "000011010" + "000100001" + "00" + "00"
    # Present, highest affected band 1, one change, level 5 at slot 16.
    # The other trials use one zero bit to leave the whole tool off.
    adjust = "1" + "01" + "001" + "0101" + "10000" if gain and number >= 3 else "0"
    # Book 1 describes four values per code. One group fills band 0
    # and seven fill band 27 (lines 264 through 291 at either rate).
    # Alternate the sign of the upper component. End with element 7.
    spectrum = "10000" + ("10001" if number % 2 else "10000") + "000000"
    bits = start + sections + adjust + spectrum + "111"
    size = (len(bits) + 7) // 8  # Pad the last partial byte on the right.
    payload = int(bits.ljust(size * 8, "0"), 2).to_bytes(size, "big")
    # The seven-byte ADTS header stores the profile minus one, a rate
    # index, mono and a length including the header. All rows are short
    # enough that the top two length bits are zero. One block, no CRC.
    config = ((profile - 1) << 6) | ((4 if rate == 44100 else 3) << 2)
    total = size + 7
    return bytes([255, 241, config, 64, total >> 3, ((total & 7) << 5) | 31, 252]) + payload
```

### [`inverse_gain`](../src/modules/codecs/ssr_synthesis.c#L46)

Try band 1 on packet four. Level 5 gives a starting multiplier of 0.5.
Slot 16 starts at sample 128. Sample 132 gets about 0.707 and sample
136 gets 1.0. For an unadjusted band the first loop runs zero times
and the last loop fills all 256 entries with 1.0.

```c
static real_t inverse_gain(const ssr_info *gain, unsigned band, real_t *curve) {
    /* Long packets use window zero. The parser clears unused band counts. */
    unsigned count = gain->adjust_num[band][0];
    int level = count ? 4 - gain->alevcode[band][0][0] : 0;
    real_t initial = ldexpf(1.0f, level);
    unsigned pos = 0; /* First sample that still needs its multiplier. */

    /* Each instruction gives a starting level and a location in slots
     * of eight samples. The five-bit location ends at 31, or sample 248. */
    for (unsigned i = 0; i < count; ++i) {
        unsigned start = 8 * gain->aloccode[band][0][i];
        int next = i + 1 < count ? 4 - gain->alevcode[band][0][i + 1] : 0;
        real_t value = ldexpf(1.0f, level);
        /* Fill the flat part up to the first sample of the transition. */
        while (pos < start) curve[pos++] = value;
        /* Equal steps in log volume give a constant ratio. Multiplying
         * eight times reaches the next level without eight exp2f calls. */
        real_t ratio = exp2f((next - level) * 0.125f);
        /* The last possible transition fills samples 248 through 255. */
        while (pos < start + 8) {
            curve[pos++] = value;
            value *= ratio;
        }
        level = next;
    }
    /* All remaining samples have the recording's normal level. */
    while (pos < BAND_SIZE) curve[pos++] = 1.0f;
    /* The prior window has its own curve, scaled by this starting level. */
    return initial;
}
```

### [`combine_bands`](../src/modules/codecs/ssr_synthesis.c#L88)

Set only the newest bass sample to one and start with empty history.
The first four output samples equal the first four bass weights. After
24 steps this impulse has left the history. A separate history per
speaker prevents a left-channel sound leaking into the right.

```c
static void combine_bands(const real_t *bands, real_t history[SSR_BANDS][DELAYS],
                          real_t *output) {
    static real_t weights[SSR_BANDS][PQFTAPS]; /* 1536 bytes in ssr.prx. */
    static int ready; /* Initially zero for a newly loaded module. */
    /* The filters depend only on band number. Build them once per load. */
    if (!ready) {
        real_t prototype[PQFTAPS]; /* FAAD2 stores one eighth of Table 66. */
        gc_set_protopqf(prototype);
        /* Shift the prototype to the center of each successive band. */
        for (int band = 0; band < SSR_BANDS; ++band) {
            /* Use signed arithmetic because the first two angles are negative. */
            for (int tap = 0; tap < PQFTAPS; ++tap) {
                double angle = (2 * band + 1) * (2 * tap - 3) * (M_PI / 16.0);
                weights[band][tap] = (real_t)(8 * prototype[tap] * cos(angle));
            }
        }
        ready = 1;
    }
    /* Each step emits four adjacent samples, filling the entire packet. */
    for (unsigned i = 0; i < BAND_SIZE; ++i) {
        real_t a = 0, b = 0, c = 0, d = 0; /* Start each sum in silence. */
        /* All four bands contribute to the same four output positions. */
        for (unsigned band = 0; band < SSR_BANDS; ++band) {
            real_t *line = history[band]; /* Position zero is the newest. */
            const real_t *tap = weights[band];
            /* The ranges overlap, so move the 23 survivors with memmove. */
            memmove(line + 1, line, (DELAYS - 1) * sizeof(*line));
            line[0] = bands[band * BAND_SIZE + i];
            /* Consume four weights per delay until all 96 are accounted for. */
            for (unsigned j = 0; j < DELAYS; ++j, tap += 4) {
                a += line[j] * tap[0];
                b += line[j] * tap[1];
                c += line[j] * tap[2];
                d += line[j] * tap[3];
            }
        }
        *output++ = a;
        *output++ = b;
        *output++ = c;
        *output++ = d;
    }
}
```

### [`ssr_decode`](../src/modules/codecs/ssr_synthesis.c#L150)

For band 1 the first input comes from line 511 and the last from
256. The transform produces 512 values. The first half combines
with the saved tail, and the second half becomes the next tail.
A short window fails in the parser before this function can touch it.

```c
void ssr_decode(ssr_info *gain, fb_info *fb, uint8_t sequence, uint8_t shape,
                uint8_t previous_shape, real_t *frequency, real_t *output,
                real_t *overlap, real_t history[SSR_BANDS][DELAYS],
                real_t *previous, uint16_t length) {
    /* Keep the upstream callback signature. All scratch space lives on
     * the private decoder stack and expires when this channel is done. */
    (void)sequence;
    (void)length;
    real_t bands[SSR_BANDS * BAND_SIZE];
    real_t ordered[BAND_SIZE], window[2 * BAND_SIZE], curve[BAND_SIZE];
    /* Each row starts at 0, 256, 512 or 768 in all four channel arrays. */
    for (unsigned band = 0; band < SSR_BANDS; ++band) {
        unsigned base = band * BAND_SIZE;
        real_t first = inverse_gain(gain, band, curve);
        /* Read bands 1 and 3 backwards. Leave FAAD2's source untouched. */
        for (unsigned i = 0; i < BAND_SIZE; ++i) {
            ordered[i] = frequency[base + ((band & 1) ? BAND_SIZE - 1 - i : i)];
        }
        /* FAAD2 calls its long transform mdct2048 even when this profile
         * configures it for just 512 samples. It supplies the 1/256 scale. */
        faad_imdct(fb->mdct2048, ordered, window);
        /* Consume each saved value before replacing it. The right edge
         * fades out using the same window table read in reverse. */
        for (unsigned i = 0; i < BAND_SIZE; ++i) {
            real_t left = window[i] * fb->long_window[previous_shape][i];
            real_t right = window[BAND_SIZE + i] * fb->long_window[shape][BAND_SIZE - 1 - i];
            bands[base + i] = overlap[base + i] + left * first * previous[base + i];
            overlap[base + i] = right * curve[i];
            previous[base + i] = curve[i];
        }
    }
    combine_bands(bands, history, output);
}
```

### [`tables`](../tests/fixtures/ssr_encoder.py#L16)

A five-bit prefix may resolve to a four-bit word. Trimming that
extra bit leaves the next sign in its proper place. Refuse a changed
archive layout before writing a misleading recording.

```python
def tables():
    """Invert FAAD2's two lookup steps into a bit string for each pair.

    The first five bits choose a starting row. Extra bits pick a row
    nearby. Several lookups may name the same short code, so retain only
    its actual length. The final row and column represent escape values.
    """
    with tarfile.open("src/third_party/faad2-2.11.2.tar.gz") as archive:
        base = "faad2-2.11.2/libfaad/"
        text = archive.extractfile(base + "codebook/hcb_11.h").read().decode()
        taps = archive.extractfile(base + "ssr_ipqf.c").read().decode()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    first = text.split("hcb11_1[32]")[1].split("};")[0]
    second = text.split("hcb11_2[374]")[1].split("};")[0]
    offsets = re.findall(r"{\s*(\d+),\s*(\d+)\s*}", first)
    entries = re.findall(r"{\s*(\d+),\s*(\d+),\s*(\d+)\s*}", second)
    words = {}
    for prefix, (start, width) in enumerate(offsets):
        for tail in range(1 << int(width)):
            length, x, y = map(int, entries[int(start) + tail])
            bits = f"{prefix:05b}" + (format(tail, f"0{width}b") if int(width) else "")
            words[x, y] = bits[:length]
    half = np.fromstring(taps.split("a_half[48]")[1].split("{")[1].split("}")[0], sep=",")
    if len(words) != 289 or len(half) != 48:
        raise ValueError("Unexpected FAAD2 table layout")
    # Table 66 uses eight times FAAD2's stored values. Mirror the second half.
    angle = np.outer(np.arange(1, 8, 2), np.arange(-3, 189, 2)) * np.pi / 16
    return words, 8 * np.r_[half, half[::-1]] * np.cos(angle)
```

### [`spectrum`](../tests/fixtures/ssr_encoder.py#L46)

Follow a frame at index 3. Band 1 is boosted before the transform.
The same ramp reaches the next window so the decoder can overlap
two halves without a jump. Bands 1 and 3 are stored in reverse order.

```python
def spectrum(samples, filters):
    """Separate one speaker's samples into four bands and transform each.

    A shift by four input samples gives the next value in every band.
    The filter rows have squared length four. Dividing by four keeps
    the same level after synthesis. Each 512-value window overlaps its
    neighbor by 256. The first frame primes the decoder with silence.
    """
    windows = np.lib.stride_tricks.sliding_window_view
    padded = np.pad(samples, (48, 48 + (-len(samples)) % 1024))
    bands = (windows(padded, 96)[::4][:-1] @ filters.T) / 4
    chunks = windows(np.pad(bands, ((256, 256), (0, 0))), 512, axis=0)[::256].copy()
    # Raise band 1 for one packet every 16. A gain change starting at
    # slot 16 lasts eight samples and also affects the next left half.
    ramp = 2.0 ** np.clip((136 - np.arange(256)) / 8, 0, 1)
    chunks[3::16, 1, :256] *= 2
    chunks[3::16, 1, 256:] *= ramp
    chunks[4::16, 1, :256] *= ramp
    n = np.arange(512) + 0.5
    basis = np.cos(np.outer(n + 128, np.arange(256) + 0.5) * np.pi / 256)
    values = (chunks * np.sin(n * np.pi / 512)) @ (2 * basis)
    # In SSR the second and fourth spectra run from high to low.
    values[:, 1::2] = values[:, 1::2, ::-1].copy()
    return values.reshape(-1, 1024)
```

### [`channel`](../tests/fixtures/ssr_encoder.py#L72)

A magnitude of 17 uses symbol 16 and an escape with four additional
value bits. Trying larger scale values reduces the number of escapes.
Failure to fit ends the test instead of truncating a channel. The Scalable encoder requests the gain, section and spectral fields separately to use its own window and tool flags.

```python
def channel(values, adjust, words, widths, fields=False, virtual=False):
    """Fit 1024 spectral lines into the AAC budget for one channel.

    Codebook 11 sends two magnitudes, then signs and finally any values
    too large for the table. A larger scale makes the integers smaller.
    Leave space for the gain bits, channel tags and end marker. The
    Scalable fixture asks for the three common fields before framing.
    """
    # ER virtual book 31 allows magnitudes up to 2,047. Reserve space
    # for 49 five-bit book numbers, scales, gain and the packet header.
    limit, budget = (2047, 5760) if virtual else (8191, 5980)
    scaled = np.abs(values) ** 0.75
    for gain in range(108, 212, 2):
        q = np.rint(scaled * 2 ** ((100 - gain) * 0.1875)).astype(int)
        if q.max() > limit:
            continue
        tiny = np.minimum(q, 16)
        size = widths[tiny[::2], tiny[1::2]].sum() + np.count_nonzero(q)
        size += (2 * np.floor(np.log2(q[q >= 16])) - 3).sum()
        if size <= budget:
            break
    else:
        raise ValueError("SSR channel exceeds one packet")
    # Sine window, 49 scale bands, no prediction. A single section
    # covers 31 + 18 bands, with no scale differences, pulse or TNS.
    bits = [f"{gain:08b}", "00001100010", "10111111110010", "0" * 51,
            "101001010110000" if adjust else "0"]
    signs = (values < 0).tolist()
    q = q.tolist()
    for i in range(0, 1024, 2):
        x, y = q[i], q[i + 1]
        bits.append(words[min(16, x), min(16, y)])
        if x:
            bits.append("1" if signs[i] else "0")
        if y:
            bits.append("1" if signs[i + 1] else "0")
        for value in (x, y):
            if value >= 16:
                power = value.bit_length() - 1
                bits.append("1" * (power - 4) + "0" + format(value - (1 << power), f"0{power}b"))
    if fields:
        return bits[0], bits[2] + bits[3][:49], "".join(bits[5:])
    return "".join(bits)
```

### [`encode_ssr`](../tests/fixtures/ssr_encoder.py#L117)

For Bouto the first three header bytes are FF F1 90. The two high
profile bits of 90 encode 3 minus 1. The remaining rate bits select
44.1 kHz. The muxer later removes the seven header bytes unchanged
from the point of view of the compressed payload.

```python
def encode_ssr(pcm, rate, count, output):
    """Write an ADTS intermediate for lossless remuxing into M4A or MP4.

    The caller supplies interleaved little-endian signed 16-bit PCM.
    Keep the source level. Each frame carries either a single
    channel or an independent pair, followed by the AAC end marker.
    """
    samples = np.frombuffer(pcm, dtype="<i2").reshape(-1, count).astype(float)
    words, filters = tables()
    widths = np.array([[len(words[x, y]) for y in range(17)] for x in range(17)])
    channels = [spectrum(track, filters) for track in samples.T]
    index = {44100: 4, 48000: 3}[rate]
    with output.open("wb") as stream:
        for number, frame in enumerate(zip(*channels)):
            bits = {1: "0000000", 2: "00100000"}[count]
            bits += "".join(channel(v, number % 16 == 3, words, widths) for v in frame)
            bits += "111"
            bits += "0" * (-len(bits) % 8)
            size = len(bits) // 8 + 7
            stream.write(bytes([255, 241, 128 | index << 2, count << 6 | size >> 11,
                                (size >> 3) & 255, (size & 7) << 5 | 31, 252]))
            stream.write(int(bits, 2).to_bytes(size - 7, "big"))
```
