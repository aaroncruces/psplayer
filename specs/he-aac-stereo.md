# Hear HE-AAC v2 in stereo

The same on-demand module now plays [AAC-LD](aac-ld.md), [AAC-ELD](aac-eld.md) and [xHE-AAC](xhe-aac.md). The timings
and stereo reconstruction below describe its HE-AAC v2 mode.

Play row 52 of [Format Battery](format-battery.md) and let it reach 53.
The last v1 clip has one recorded channel. Row 53 also stores one main
channel, but the song includes instructions for recreating left and right.
The MONO label gives way to the CPU chip. The existing theme supplies
both versions of that icon. Song information uses the existing English
and Spanish labels for stereo and software decoding.

[HE-AAC v1](aac-playback.md#mono-he-aac-v1) and AAC-LC stay on the
Media Engine. [The firmware test](he-aac.md) found identical samples in
both channels on v2. For explicit v2 at 44.1 or 48 kHz in M4A or music-only
MP4, [open_aac](playback-review.md#open_aac) loads only `codecs/he2.prx`.
Two layouts describe stereo up front or in an explicit extension
after the core. A third [implicit layout](implicit-he.md) announces it
in the first music packet. An ambiguous half-rate file stays unsupported.
A damaged module or failed allocation stops the open.

## Memory follows the song

The PSP compiler reports 35,552 bytes for one FDK decoder call alone.
The normal audio thread has 32,768 bytes for all its calls combined.
The v2 module starts a private thread only after it has a working decoder.
This costs an extra 64 KiB while the v2 song is open, including pauses.
All other formats keep the original player stack and skip the handoff.

```mermaid
sequenceDiagram
    participant A as Audio worker · 32 KiB
    participant H as he2.prx · 64 KiB private thread
    participant D as Speaker driver
    A->>H: Start v2, open 1 MiB heap
    loop One packet at a time
        A->>H: REQUEST with free bank
        H->>A: COMPLETE with 2048 pairs or error
        A->>D: Submit a verified bank
    end
    A->>D: Drain the last bank
    A->>H: REQUEST with no destination
    H-->>A: Join, delete thread and release heap
    A->>A: Unload the module
```

Each bank stores 2,048 pairs × two channels × two bytes = 8 KiB.
The two banks live in the PRX. The 1,076,226-byte PRX file size alone
does not measure runtime memory. The on-demand module also needs its
uninitialized data, heap, thread and kernel bookkeeping. No CPU clock
setting changed. The existing guarded decoder startup covers the new
module. Immediate POWER and physical suspend remain unverified here.

The [build recipe](../src/modules/codecs/fdk.mk) compiles the decoder
dependencies from the unmodified [FDK AAC 2.0.3 source](../src/third_party/fdk-aac-2.0.3.tar.gz).
Thanks to Fraunhofer IIS, the Android Open Source Project and the
[standalone port maintainers](https://github.com/mstorsjo/fdk-aac/tree/v2.0.3).
Distribute the source archive and [notice](../src/modules/codecs/licenses/fdk-aac.txt)
with the binary. The player never needs to unpack the source on the PSP.

## Verification

Run `bash scripts/ppsspp-test.sh --he-aac`. PPSSPP passed six rows,
rejected an ambiguous file and recovered on MP3. The test follows
each private thread ID from creation to deletion. It verifies the shared
stack size on every row. The four v2 music samples also reached the end.

For a separate muted measurement, the test player copied one block of
each synthetic tone before submission. Each 2,048-pair block contains
20 low cycles and 44 high cycles. Both PPSSPP and the PSP-3000 measured
the following amplitudes in signed 16-bit sample units.

| Rate | Low left | Low right | High left | High right |
| --- | ---: | ---: | ---: | ---: |
| 44.1 kHz | 5,904 | 18 | 19 | 5,895 |
| 48 kHz | 5,911 | 18 | 19 | 5,895 |

At 44.1 kHz the low tone is over 300 times stronger on the left.
The automated check requires at least four times the strength in the
intended ear. This tests separation. Listening quality needs a human check.

On the PSP a single press started row 52 on the Media Engine. The
player automatically switched to the v2 module for 53 through 56.
The muted run measured time from the driver's return to the next
submission within a song, including card reads. A gap shorter than the
time represented by one bank leaves room for playback to continue.

| Row | Rate | Pairs accepted on PSP | Longest gap | One bank |
| --- | ---: | ---: | ---: | ---: |
| 52 | 48 kHz | 962,560 | 5.43 ms | 42.67 ms |
| 53 | 44.1 kHz | 890,880 | 19.63 ms | 46.44 ms |
| 54 | 48 kHz | 968,704 | 21.65 ms | 42.67 ms |
| 55 | 44.1 kHz | 890,880 | 19.72 ms | 46.44 ms |
| 56 | 48 kHz | 968,704 | 23.01 ms | 42.67 ms |

PPSSPP accepted the same counts for rows 53–56. PSPLink listed
`he2_decode` and `YAPMP_HE2` while paused on 53. After Stop and a
switch to 52 the PSP listed `PSPlayerAAC` and neither v2 resource.
The PSP showed the chip in Browse on selected and ordinary v2 rows,
and on Now Playing. Song information reported two channels and CPU.
A physical launch from Game, forced allocation failures, power tests
and battery measurements are still pending.

**Listening check** — The listener reported “loud and clear” on the
regular PSPLink build with the volume meter. The tone measurements
above establish left and right separation independently.

**Packaging** — The disposable build verified all 32 fixed files and
detected damaged packages. Its title assertion still expected an
unversioned name. After updating that expectation, the full rerun was
interrupted. Direct checks passed on both output trees, including the
v0.3 title, translations, all four themes, 17 PRXs, source and notices.

## Functions

### [`decode_packet`](../src/modules/codecs/he2.c#L74)

At 48 kHz a v2 packet must return 2,048 pairs, just over 42 ms. An LD or ELD packet returns 512 pairs in the original tests, about 10.67 ms of audio. The [short versions](aac-eld.md#short-packets) return 480 pairs for 10 ms at this rate. On row 90, the worker expands 512 mono values into the first 1,024 slots and submits only that prefix. A 24 kHz core alone fails the rate check. The player never queues stale samples.

```c
static int decode_packet(int16_t *output, unsigned int bytes) {
    UCHAR *input = packet; /* FDK takes an array of one input pointer. */
    UINT left = bytes; /* Fill subtracts consumed bytes from this value. */
    int pairs = -1;
    /* Each packet has its own length. Never combine a leftover fragment
     * with the next packet or ask FDK to read beyond our input row. */
    if (bytes && bytes <= sizeof(packet) &&
        aacDecoder_Fill(decoder, &input, &bytes, &left) == AAC_DEC_OK && !left &&
        aacDecoder_DecodeFrame(decoder, output, AAC_HE_PAIRS * 2, 0) == AAC_DEC_OK) {
        CStreamInfo *info = aacDecoder_GetStreamInfo(decoder); /* Borrowed until the next call. */
        /* Never submit the unused tail of the bank. For example, sending
         * 2,048 pairs for LD would play stale sound after the decoded pairs. */
        if (info && info->numChannels == (int)expected_channels &&
            info->frameSize == (int)expected_pairs && info->sampleRate == (int)rate) {
            pairs = info->frameSize;
            /* Mono LD, ELD and xHE must reach both ears at the original level. */
            if (expected_channels == 1) {
                /* Expand backwards from the last sample through zero. Going
                 * forwards would overwrite sample 1 with a copy of 0
                 * before the loop had a chance to read it. */
                for (int i = pairs - 1; i >= 0; --i) {
                    int16_t value = output[i]; /* Save before replacing the source. */
                    output[2 * i] = value;
                    output[2 * i + 1] = value;
                }
            }
        }
    }
    /* A rejected packet never reaches the speaker driver. */
    return pairs;
}
```

### [`module_start`](../src/modules/codecs/he2.c#L121)

On xHE tracks, try comparing [the two runs of New me](xhe-aac.md#why-the-initial-tracks-sounded-quiet). The negative reference level turns off FDK's loudness adjustment for the current handle. A failed parameter change follows the same cleanup path as a failed configuration.

For a 48 kHz v2 file the configuration tells FDK to expand a 24 kHz core. Row 89 uses the full 48 kHz rate directly. Its three bytes are b9 91 00. Row 93 has the same clock and channels but ELD uses four bytes, f8 e6 40 00. Follow a failed worker allocation. The decoder closes before the caller can use either output bank.

```c
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject stale messages before reading the profile or reserving memory. */
    if (args < sizeof(*link) || !link || link->version != AAC_LINK_VERSION ||
        !link->decoder || (link->rate != 44100 && link->rate != 48000)) return 1;
    int sbr = link->profile == AUDIO_AAC_ELD_SBR || link->profile == AUDIO_AAC_ELD_SBR_480;
    int xhe = link->profile == AUDIO_XHE; /* A whole 1,024-pair USAC frame. */
    /* A short message ends after the common fields. Verify its length
     * before borrowing any file settings that follow those fields. */
    if (args != (sbr || xhe ? sizeof(AacFileLink) : sizeof(*link))) return 1;
    AacFileConfig *file_config = sbr || xhe ? &((AacFileLink *)argp)->file_config : NULL;
    /* Reject a stale count before FDK can read past the startup copy.
     * ELD's treble settings and xHE's layout have different lengths. */
    if (xhe && file_config->size != 17) return 1;
    /* The two accepted ELD descriptions differ by one byte. */
    if (sbr && file_config->size != 6 && file_config->size != 7) return 1;
    /* The header layout and packet duration are independent. Row 98
     * needs the four-byte ELD description and the short frame bit. */
    int short_frame = link->profile == AUDIO_AAC_LD_480 || link->profile == AUDIO_AAC_ELD_480 ||
                      link->profile == AUDIO_AAC_ELD_SBR_480;
    int eld = sbr || link->profile == AUDIO_AAC_ELD || link->profile == AUDIO_AAC_ELD_480;
    int ld = eld || short_frame || link->profile == AUDIO_AAC_LD; /* Both LD families. */
    /* Low delay and xHE carry one or two actual channels. Only a mono core can carry the
     * v2 instructions we tested. Reject any other profile or arrangement. */
    if ((ld || xhe) ? (link->channels != 1 && link->channels != 2) :
             (link->profile != AUDIO_HE2 || link->channels != 1)) return 1;
    /* decode_packet checks this length before copying mono samples.
     * A short packet leaves 32 old pairs at the end of a 512-pair row. */
    expected_pairs = ld ? AAC_LD_PAIRS : AAC_HE_PAIRS;
    /* Exclude that unused tail from the length we accept from FDK. */
    if (short_frame) expected_pairs = AAC_LD_SHORT_PAIRS;
    /* xHE fills half of a v2 bank. A different frame size would
     * give the wrong song clock, so decode_packet rejects it. */
    if (xhe) expected_pairs = CODEC_PAIRS;
    expected_channels = ld || xhe ? link->channels : 2;
    char *argv[] = {"he2.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    rate = link->rate;
    /* Bits from the left, end excluded, in the same order as aac_profile.
     * [0,5)   [5,9)   [9,13)   [13,17)  [17,22)   [22,32)
     * v2=29   7 or 6  mono=1   4 or 3   LC=2      flags and padding
     * Index 7 is 22,050 Hz. Index 4 doubles it to 44,100 Hz. */
    UCHAR config[] = {0xeb, 0x8a, 0x08, 0};
    UINT size = sizeof(config); /* The stereo extension uses all four bytes. */
    UCHAR *settings = config; /* Ordinary profiles use the local description below. */
    /* Rows 100, 103 and 118 each supply their own settings. Rebuilding
     * the usual four bytes would lose those instructions. Pass the
     * checked copy intact and keep the full output clock for both. */
    if (file_config) {
        settings = file_config->bytes;
        size = file_config->size;
    /* Build the same description the file reader accepted. ELD uses
     * five ones followed by six bits for 39 minus 32. This leaves
     * byte 1 starting with 111. The four clock bits follow, then a
     * zero for the high bit of the channel count. For example, row 92
     * gives f8 e8 40 00. Byte 3 stays zero from the initializer. */
    } else if (eld) {
        unsigned int index = rate == 44100 ? 4 : 3;
        config[0] = 0xf8;
        config[1] = 0xe0 | (index << 1);
        /* Bit 4 follows the channel count. Mono with 480 pairs is
         * 0x20 | 0x10, giving the original 0x30 of row 98. */
        config[2] = (link->channels << 5) | (short_frame ? 0x10 : 0);
    /* Ordinary LD uses the full clock and no stereo extension.
     * [0,5) type 23 | [5,9) clock | [9,13) channels | [13,16) 001 or 101
     * [16,24) zero flags and padding. At 44.1 kHz with two channels
     * the three bytes are ba 11 00, just as they were in the file. */
    } else if (ld) {
        unsigned int index = rate == 44100 ? 4 : 3;
        unsigned int bits = (23u << 11) | (index << 7) | (link->channels << 3) | 1u;
        /* In LD the length bit sits two places above the extension
         * bit. Setting it turns ba 11 00 into ba 15 00 on row 96. */
        if (short_frame) bits |= 4u;
        config[0] = bits >> 8; /* FDK reads the high byte first. */
        config[1] = bits & 255;
        config[2] = 0;
        size = 3;
    /* A 48 kHz v2 song has a 24 kHz core and changes both indices. */
    } else if (rate == 48000) {
        config[1] = 0x09;
        config[2] = 0x88;
    }
    decoder = aacDecoder_Open(TT_MP4_RAW, 1);
    /* A failed start gets no stop call. Unwind only the resources
     * we own, starting with the most recent successful allocation. */
    if (!decoder || aacDecoder_ConfigRaw(decoder, &settings, &size) != AAC_DEC_OK)
        goto close_decoder;
    /* FDK normally aims for a reference level of -24 dBFS, measured
     * against the loudest digital signal. On New me that made playback
     * 12.25 dB quieter. A negative reference disables normalization.
     * This keeps the encoded level without multiplying speaker samples.
     * If FDK refuses the setting, close this unpublished decoder. */
    if (xhe && aacDecoder_SetParam(decoder, AAC_DRC_REFERENCE_LEVEL, -1) != AAC_DEC_OK)
        goto close_decoder;
    /* Publish the decoder only after its private stack is available. */
    AacDecode submit = aac_worker_start(decode_packet, "he2_decode", "he2_packets");
    /* The library still belongs to this module if worker setup fails. */
    if (!submit) goto close_decoder;
    *link->decoder = (AacDecoder){packet, submit, banks};
    /* The player can now lend the worker alternate output rows. */
    return 0;

close_decoder:
    /* A refused allocation never produced a handle to close. */
    if (decoder) aacDecoder_Close(decoder);
    __libcglue_deinit();
    /* Nothing was published, so the player can unload the failed PRX. */
    return 1;
}
```

### [`module_stop`](../src/modules/codecs/he2.c#L242)

After the last speaker read, wake and join the sleeping thread. Only then is it safe to return the library memory and unload the banks.

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Return the private stack before closing its decoder. */
    aac_worker_stop();
    aacDecoder_Close(decoder);
    __libcglue_deinit();
    /* The caller can now unload the module and reuse the memory. */
    return 0;
}
```
