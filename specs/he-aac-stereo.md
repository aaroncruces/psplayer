# Hear HE-AAC v2 in stereo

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
The two accepted layouts describe stereo up front or in an explicit
extension after the core. An ambiguous half-rate file stays unsupported.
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

### [`decode_packet`](../src/modules/codecs/he2.c#L54)

At 48 kHz the decoder must return 2,048 pairs, just over 42 ms. A 24 kHz core alone fails the rate check. The player never queues stale samples.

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
        /* One frame contains 2,048 pairs. A mono or half-rate result
         * would sound wrong on the stereo channel the worker reserved. */
        if (info && info->numChannels == 2 && info->frameSize == AAC_HE_PAIRS &&
            info->sampleRate == (int)rate) pairs = AAC_HE_PAIRS;
    }
    /* A rejected packet never reaches the speaker driver. */
    return pairs;
}
```

### [`module_start`](../src/modules/codecs/he2.c#L85)

For a 48 kHz file the configuration tells FDK to expand a 24 kHz core. Follow a failed worker allocation. The decoder closes before the caller can use either output bank.

```c
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Only a checked v2 song belongs here. Reject stale messages before
     * reserving any decoder memory or writing to the caller's slot. */
    if (args != sizeof(*link) || !link || link->version != AAC_LINK_VERSION ||
        !link->decoder || link->profile != AUDIO_HE2 || link->channels != 1 ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    char *argv[] = {"he2.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    rate = link->rate;
    /* Bits from the left, end excluded, in the same order as aac_profile.
     * [0,5)   [5,9)   [9,13)   [13,17)  [17,22)   [22,32)
     * v2=29   7 or 6  mono=1   4 or 3   LC=2      flags and padding
     * Index 7 is 22,050 Hz. Index 4 doubles it to 44,100 Hz. */
    UCHAR config[] = {0xeb, 0x8a, 0x08, 0};
    /* The 48 kHz version has a 24 kHz core and changes both indices. */
    if (rate == 48000) {
        config[1] = 0x09;
        config[2] = 0x88;
    }
    UCHAR *settings = config; /* The library consumes these bytes during setup. */
    UINT size = sizeof(config);
    decoder = aacDecoder_Open(TT_MP4_RAW, 1);
    /* A failed start gets no stop call. Unwind only the resources
     * we own, starting with the most recent successful allocation. */
    if (!decoder || aacDecoder_ConfigRaw(decoder, &settings, &size) != AAC_DEC_OK)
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

### [`module_stop`](../src/modules/codecs/he2.c#L139)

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
