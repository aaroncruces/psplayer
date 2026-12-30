# AAC Main in M4A and audio MP4

Play rows 57–60 of [Format Battery](format-battery.md). The first two
recordings have separate left and right channels. The next two put the
same sound in both ears. Browse and Now Playing show AAC-MAIN and the theme's
CPU icon. Song information spells out AAC Main. The English and Spanish
dictionaries supply both labels. The two 32 × 6 theme pictures fill the final six rows of the two existing
icon pages. A four-letter MAIN remains available if the atlas cannot load.

[AAC-LTP](aac-ltp.md) and [ER AAC-LTP](er-aac-ltp.md) share this module. Main and LTP use different
prediction instructions, so each open selects the profile from the file.

## Why a separate decoder

Main can estimate part of the sound from earlier packets. In a 16-packet
probe the PSP-3000 played the LC controls. It rejected raw Main at packet
four, where the first predicted band appeared, with 0x807f00fd at both
44.1 and 48 kHz. Giving it framed ADTS failed on the first packet.
PPSSPP accepting a header cannot establish what the hardware plays.
The FDK build used for HE v2 lacks Main prediction. Thanks to M. Bakker,
Nero AG and the FAAD2 contributors for a dedicated implementation.

The file reader accepts object type 1 with ordinary 1,024-sample frames,
one or two channels and one of those two rates. Standalone Main in ADTS
passed a [separate comparison](ffmpeg-aac.md) on rows 104 and 106. Opening a row loads only
`codecs/aac_main.prx`. The same initialization guard as the other AAC
modules covers module and speaker setup. The player keeps its 32 KiB
audio stack. The PRX reserves a 512 KiB heap and a 64 KiB thread stack
only for this song. Fixed-point FAAD2 would disable prediction, so the
[build recipe](../src/modules/codecs/faad.mk) uses floating point and
leaves SBR to the existing decoders.

At 48 kHz a row covers 1,024 / 48,000 seconds, about 21.3 ms.
Two banks alternate. The player submits one while the decoder fills the
other. On Stop the player drains the speaker, joins the private worker,
closes the decoder and unloads this module. HE v2 builds the same worker
source into its own PRX. The two copies never share a packet or a stack.

## Distribution review required

Code from FAAD2 is copyright (c) Nero AG, www.nero.com

[FAAD2's notice](https://github.com/knik0/faad2/blob/2.11.2/libfaad/decoder.c)
offers GPL version 2 or later. Both build trees carry the notice, the
[GPL text](https://github.com/knik0/faad2/blob/2.11.2/COPYING) and the
unmodified 2.11.2 source archive. Those files alone do not establish
compliance for a release. Before distributing binaries, review the adapter,
build scripts and corresponding source, whether the shared buffers and
function pointers make this [one combined program](https://www.gnu.org/licenses/gpl-faq.html#GPLPlugins),
and compatibility with [FDK's terms](https://github.com/mstorsjo/fdk-aac/blob/v2.0.3/NOTICE).
The PRX boundary controls memory use. It does not settle licensing.
No license change to YAPMP is implied.

## Checks

PPSSPP checked the four layouts, output clock, channel separation or mono
duplication, and worker teardown. The six previous HE checks passed.
Separate full-song traces cover the four 20-second excerpts. The physical
PSP reproduced the same left and right tone strengths at both rates.

The muted PSP run started on HE v2 row 56 and advanced through all four
Main files. The driver accepted 882,688 pairs per 44.1 kHz file and
960,512 per 48 kHz file, matching PPSSPP. The longest interval spent
between driver calls for a Main file was 7.403 ms. This measures work
outside the blocking output call. It cannot tell us how the music sounded.
A separate pause showed `main_decode` and `YAPMP_Main` in PSPLink.
Both disappeared on Stop. Screenshots confirmed MAIN, the chip and the
two mono badges as well as AAC Main and CPU in Song information.

The development and standalone package checks compared modules, notices,
source archives, dictionaries and theme assets. The installed v0.3 was
left untouched. A standalone launch and physical POWER tests for this
change are pending. The firmware owns POWER before application startup.

The listener heard all four clips loud and clear. They asked what MAIN
meant, so the revised icon names both the AAC family and its profile.

The second PPSSPP run passed all four cases with the new PNGs.
PSPLink confirmed the complete label on paused row 57 and both states
in Browse on rows 57–60. The package checks compared all eight PNGs
and the packed Classic pixels. No extra VRAM page is needed.

The listener accepted the revised badge and noted the tight right edge in Browse. Review the margin when revisiting the badge layout.

## Functions

### [`main_packet`](../src/modules/codecs/aac_main.c#L66)

Try expanding three mono samples A B C on paper. Write C to positions 4 and 5, B to 2 and 3, then A to 0 and 1. Forward copying would replace B with A before reading it. A packet with the wrong channel count stops before any copying.

```c
static int main_packet(int16_t *output, unsigned int bytes) {
    /* Never let the library read past the packet supplied by the player. */
    if (!bytes || bytes > sizeof(packet)) return -1;
    NeAACDecFrameInfo info = {0}; /* FAAD reports individual samples here. */
    void *row = output; /* Decode2 writes into the caller's fixed-size row. */
    /* Give it at most 4 KiB and refuse an error or partial consumption.
     * The file reader advances by a whole packet even on failure. */
    if (!NeAACDecDecode2(decoder, &info, packet, bytes, &row,
                         CODEC_PAIRS * 2 * sizeof(*output)) ||
        info.error || info.bytesconsumed != bytes) return -1;
    /* Ask for another packet without submitting a silent bank. */
    if (!info.samples) return 0;
    /* At 48 kHz, 2,048 individual stereo samples cover 21.33 ms.
     * A changed count or clock cannot use the existing speaker setup. */
    if (info.samplerate != rate || info.channels != channels ||
        info.samples != CODEC_PAIRS * channels) return -1;
    /* FAAD2 returns one sample per instant for a mono file. */
    if (channels == 1) {
        /* Work from sample 1,023 down to zero. Going forward would
         * overwrite sample 1 before it could be copied to both ears. */
        for (int i = CODEC_PAIRS - 1; i >= 0; --i) {
            int16_t value = output[i];
            output[2 * i] = output[2 * i + 1] = value;
        }
    }
    /* The driver counts pairs even when both channels are identical. */
    return CODEC_PAIRS;
}
```

### [`module_start`](../src/modules/codecs/aac_main.c#L109)

Try row 61 next. Type 4 shifted eleven places becomes 0x2000. The same clock and stereo bits give 0x2210. FAAD2 can now interpret the delay in a predicted band. Passing type 1 here could play the introduction correctly and fail a few packets later.

The [SSR build](aac-ssr.md) compiles this adapter again with YAPMP_SSR.
It accepts type 3 only. The Main and LTP build still rejects that profile.
For row 65 the type contributes 0x1800, yielding 1A 10 for stereo at 44.1 kHz.

Trace row 57. The type contributes 0x0800, the rate index adds 0x0200 and stereo adds 0x0010. FAAD2 receives 0A 10. A stack allocation failure closes the library without ever handing a function to the player.

```c
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject incompatible callers before starting the private allocator. */
    if (!link || args != sizeof(*link) || link->version != AAC_LINK_VERSION ||
        !link->decoder ||
        (link->channels != 1 && link->channels != 2) ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    /* The profile numbers below are AAC file codes, independent of
     * our enum. A mismatched module must refuse the request before
     * reserving its heap or handing a packet buffer to the player. */
#ifdef YAPMP_SSR
    /* Only this build has the four-band transform and delay lines. */
    if (link->profile != AUDIO_AAC_SSR) return 1;
    unsigned int type = 3;
    char *argv[] = {"ssr.prx", NULL};
#else
    /* These are the only profiles routed to this private prediction
     * worker. A stale profile must fail before allocating the heap. */
    int predicted_er = link->profile == AUDIO_AAC_ER_LTP ||
                       link->profile == AUDIO_AAC_ER_LTP_VCB;
    /* No other layout has a compatible packet reader in this module. */
    if (!predicted_er && link->profile != AUDIO_AAC_MAIN && link->profile != AUDIO_AAC_LTP)
        return 1;
    unsigned int type = link->profile == AUDIO_AAC_MAIN ? 1u : 4u;
    /* Both ER layouts take the channel arrangement from the file. */
    if (predicted_er) type = 19;
    char *argv[] = {"aac_main.prx", NULL};
#endif
    __libcglue_init(1, argv);
    /* FAAD2 reads the high byte first. For stereo at 44.1 kHz, plain
     * LTP needs 22 10. ER LTP adds a byte. Row 80 sends 9a 11 00
     * and row 84 sends 9a 11 80. Bit 7 selects five-bit book numbers
     * and makes some sections exactly one frequency band long.
     *
     * bytes [0,2) type | rate | channels | flags
     *       [2,3) ER only, 0x80 for virtual books or zero for ordinary
     */
    unsigned int speed = link->rate == 44100 ? 4 : 3;
    unsigned int bits = (type << 11) | (speed << 7) | (link->channels << 3);
    unsigned int er = type == 19; /* Adds one flag and one following byte. */
    unsigned char sections = link->profile == AUDIO_AAC_ER_LTP_VCB ? 0x80 : 0;
    unsigned char config[] = {bits >> 8, (bits & 255) | er, sections};
    decoder = NeAACDecOpen();
    /* A failed module start receives no later stop. Unwind here if
     * the library disagrees with the header or runs out of memory. */
    if (!decoder || NeAACDecInit2(decoder, config, 2 + er, &rate, &channels) ||
        rate != link->rate || channels != link->channels) goto failed;
    AacDecode submit = aac_worker_start(main_packet, "main_decode", "main_packets");
    /* No worker means there is no private stack for decoding. */
    if (!submit) goto failed;
    *link->decoder = (AacDecoder){packet, submit, banks};
    /* The worker now owns decode requests until stop. */
    return 0;
failed:
    /* The allocator can be live even when Open returned no handle. */
    if (decoder) NeAACDecClose(decoder);
    __libcglue_deinit();
    /* No pointer has escaped. The caller can unload this module. */
    return 1;
}
```

### [`module_stop`](../src/modules/codecs/aac_main.c#L180)

The player has drained the last row. Stopping the thread first means no prediction code can still use the memory FAAD2 is about to release.

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    aac_worker_stop();
    NeAACDecClose(decoder);
    __libcglue_deinit();
    /* No code or output row remains in use. */
    return 0;
}
```

### [`decode_thread`](../src/modules/codecs/aac_worker.c#L36)

When playback pauses, this thread sleeps waiting for REQUEST. A real request returns COMPLETE even on a bad packet. A null bank means stop, so the caller waits for thread exit instead.

```c
static int decode_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Stop waits for the thread itself, so a shutdown needs no reply. */
    while (sceKernelWaitEventFlag(events, REQUEST, PSP_EVENT_WAITCLEAR, NULL, NULL) == 0) {
        /* A null bank belongs to module_stop. No packet follows it. */
        if (!destination) break;
        result = decode_packet(destination, length);
        /* Release the bank even on failure so the caller can close us. */
        sceKernelSetEventFlag(events, COMPLETE);
    }
    /* Return to the kernel before module_stop releases our stack. */
    return 0;
}
```

### [`submit_packet`](../src/modules/codecs/aac_worker.c#L62)

Imagine the speakers are using bank zero. The caller lends the thread bank one and waits for COMPLETE before reusing the input. A failed exchange returns an error instead of yesterday’s sample count.

```c
static int submit_packet(int16_t *output, unsigned int bytes) {
    void *previous; /* The module and player address different globals. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    destination = output;
    length = bytes;
    int pairs = -1; /* Never play a stale result after a failed exchange. */
    /* Wait only after a successful request. The reply releases the row. */
    if (sceKernelSetEventFlag(events, REQUEST) == 0 &&
        sceKernelWaitEventFlag(events, COMPLETE, PSP_EVENT_WAITCLEAR, NULL, NULL) == 0)
        pairs = result;
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* The worker submits only a verified row and closes on failure. */
    return pairs;
}
```

### [`aac_worker_start`](../src/modules/codecs/aac_worker.c#L89)

Try following an allocation failure after the event was created. A thread that never started can be deleted directly. The event is always returned before the caller closes its decoder.

```c
AacDecode aac_worker_start(AacDecode decode, const char *name, const char *flag) {
    decode_packet = decode;
    /* The empty flag lets both sides wait for their respective bits. */
    events = sceKernelCreateEventFlag(flag, PSP_EVENT_WAITMULTIPLE, 0, NULL);
    /* A missing flag leaves nothing to release. */
    if (events < 0) return NULL;
    /* Priority 24 matches the player thread waiting for our answer. */
    thread = sceKernelCreateThread(name, decode_thread, 0x18,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* Only a running thread can answer a request. Short circuiting
     * skips the start call when creation itself failed. */
    if (thread >= 0 && sceKernelStartThread(thread, 0, NULL) == 0)
        return submit_packet;
    /* An allocated thread that never ran does not need a stop signal. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    /* The module still owns its library handle and must close it. */
    return NULL;
}
```

### [`aac_worker_stop`](../src/modules/codecs/aac_worker.c#L116)

The last request already finished. Wake the idle thread with no output bank. Waiting for it before sending that signal would leave both threads asleep.

```c
void aac_worker_stop(void) {
    /* The last synchronous call has returned. Wake the idle decoder
     * with the shutdown marker, then join it before freeing its code. */
    destination = NULL;
    sceKernelSetEventFlag(events, REQUEST);
    sceKernelWaitThreadEnd(thread, NULL);
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
}
```

## Reading the emulator test

### [`sample`](../tests/ppsspp-navigation.mjs#L565)

Each pair takes four bytes. At index 1 the left ear starts at byte 4 and the right at byte 6.

```js
(_, j) => pcm.readInt16LE(j * 4 + ear * 2)
```

### [`crossing`](../tests/ppsspp-navigation.mjs#L566)

A step from −2 to 1 crosses zero once. Counting those steps checks the tone pitch separately for each ear.

```js
(v, j) => v > 0 && values[j - 1] <= 0
```

### [`mono`](../tests/ppsspp-navigation.mjs#L569)

Compare each value with the left sample at the same instant. A silent right channel would fail even if the displayed label said MONO.

```js
(v, j) => v === pcm.readInt16LE(j * 4)
```
