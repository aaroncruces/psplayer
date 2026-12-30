# Can the PSP play HE-AAC in stereo?

The PSP-3000 decoded **HE-AAC v1** with separate left and right tones
and reconstructed treble at both 44.1 and 48 kHz. With **HE-AAC v2**,
it recovered the treble but delivered identical samples to both ears.
The same v2 packets produced two distinct channels in the PC reference.
These measurements cover the firmware decoder. The player now uses
[a dedicated v2 stereo module](he-aac-stereo.md).

## What we measured

[The PSP music manual](https://manuals.playstation.net/document/en/psp/current/music/filetypes.html)
lists MPEG-4 AAC without promising either extension. The
[Fraunhofer explanation](https://www.iis.fraunhofer.de/en/ff/amm/broadcast-streaming/heaac.html)
describes two features that matter to the listener.

* Spectral band replication (SBR) supplies information for rebuilding
  high frequencies. Our 44.1 kHz test has a 22.05 kHz AAC core. Decoding
  only that core loses the test signal above 11.025 kHz.
* Parametric stereo (PS) lets v2 describe the stereo image around a mono
  core. A decoder can recover the treble and still put both instruments
  in the center. We tested the two effects independently.

The [generator and reader](../tests/psplink/he_aac.py) makes steady tones,
with a lower one on the left and a higher one on the right. At 48 kHz
these are 468.75 and 1,031.25 Hz. A third tone at 13,500 Hz goes to
both ears. Each tone completes a whole number of cycles over 2,048
samples. The detector measures each pitch separately. SBR can move
energy to nearby pitches, so it takes the strongest peak in bins 536
through 616 for the high tone. Even the lowest bin exceeds the
half-rate core's frequency limit. See also the [Fraunhofer stereo
test design](https://www2.iis.fraunhofer.de/AAC/stereo.html). All input
here was generated locally.

```mermaid
flowchart LR
    A[Six generated recordings] --> B[PC verifies profiles with ffprobe]
    B --> C[16 packets per recording]
    C --> D[PSP firmware]
    C --> E[PPSSPP]
    C --> F[PC reference]
    D --> G[Compare last blocks]
    E --> G
    F --> G
    G --> H[Check output length and treble]
    G --> I[Check left and right independently]
```

## PSP results

The table shows the raw-packet setting with the core rate and the
larger output enabled. Numbers in the last three columns are measured
tone amplitudes in 16-bit sample units, left ear then right ear.
The last column gives the strongest treble component per ear.

| Recording | Pairs | Low tone L / R | Higher tone L / R | Treble L / R |
| --- | ---: | ---: | ---: | ---: |
| HE v1 44.1 kHz | 2,048 | 6,519 / 0 | 0 / 6,518 | 1,287 / 911 |
| HE v1 48 kHz | 2,048 | 6,519 / 0 | 0 / 6,514 | 1,289 / 1,178 |
| HE v2 44.1 kHz | 2,048 | 4,647 / 4,647 | 4,641 / 4,641 | 1,515 / 1,515 |
| HE v2 48 kHz | 2,048 | 4,641 / 4,641 | 4,641 / 4,641 | 2,314 / 2,314 |
| PC v2 48 kHz | 2,048 | 6,568 / 19 | 19 / 6,559 | 2,333 / 2,333 |

For example, 20 cycles in 2,048 pairs at 48,000 pairs per second
give 468.75 Hz. Using the same clock for 1,024 pairs would double the
pitch. Both LC controls matched the PC reference at their expected
length of 1,024 pairs. Each measured v2 block in the table contained
2,048 exactly equal left and right pairs. These are observations about
this console and the settings tried. They do not rule out another
firmware configuration.

The [firmware notes in PPSSPP](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceAudiocodec.cpp#L101-L106)
suggested testing two option bytes. The diagnostic sets them separately.
The first column below is the test's flag value, distinct from the
[Media Engine boot mode](wma-probe.md).

| Flags | Byte 0x2c | Byte 0x2d | Input supplied | PSP result with HE core clock |
| ---: | ---: | ---: | --- | --- |
| 0 | 0 | 0 | Raw packet | 1,024 pairs, core only |
| 1 | 1 | 0 | ADTS frame | 1,024 pairs, core only |
| 2 | 0 | 1 | Raw packet | 2,048 pairs with treble |
| 3 | 1 | 1 | ADTS frame | 2,048 pairs with treble |

For these packets the raw input needed 22,050 or 24,000 Hz in
context word 10. Giving it 44,100 or 48,000 instead produced
`0x807f00fd`. With ADTS headers the full-rate setting worked too.
The two 279,208-byte PSPLink reports matched byte for byte, first
without explicitly starting a helper and then with the existing
WMA helper requesting mode 3. The test cannot read back the starting
mode, so this does not prove the same behavior on a cold Game menu
launch. PPSSPP 1.20.4 with ADTS input recovered v2 stereo. The
emulator also wrote 8,192 bytes for some settings where the console
wrote 4,096. Always reserve the larger bank when probing HE.

## Repeating the silent comparison

Use FFmpeg with libfdk_aac on the PC. Run from the checkout root.
The program writes only to the private emulator card or this checkout's
USB host folder. The SDK build is separate from the release.

```sh
python3 -B tests/psplink/he_aac.py
./pspdev.sh make -f tests/psplink/he_aac.mk tmp/he/probe.prx
mkdir -p tmp/he/emulator/.ppsspp
cp tmp/he/cases.bin tmp/he/emulator/.ppsspp/
HOME="$PWD/tmp/he/emulator" XDG_CONFIG_HOME="$PWD/tmp/he/emulator/config" \
  XDG_CACHE_HOME="$PWD/tmp/he/emulator/cache" \
  ppsspp-headless --graphics=software --timeout=22 tmp/he/probe.prx
python3 -B tests/psplink/he_aac.py tmp/he/emulator/.ppsspp/report.bin
```

On a fresh PSPLink prompt with this checkout's bridge running, use
`ldstart host0:/he/probe.prx usb`. Wait for the shell to reconnect.
Save `tmp/he/report.bin` before repeating the test. The second run
used `ldstart host0:/wma/helper.prx` just before the probe.
Run `python3 -B tests/psplink/he_aac.py tmp/he/report.bin` on the PC.
A short report means the run did not complete. Each trial stores
five 32-bit words followed by a full 8 KiB row. Stage 1 queries
memory, stage 2 reserves it, stage 3 initializes the decoder, and
stages 4 through 19 correspond to the sixteen packets. A successful
call with no samples is insufficient evidence of playback.

## Listening comparison

The three quiet WAV files in **Kaizin Formats → HE AAC Check** replay
the 48 kHz PSP v1, PSP v2 and PC v2 observations. Each repeats a single
block for three seconds with fades and reduced gain. Listen for the
low tone on the left and higher tone on the right. The middle file
should place both in the center. This checks the captured output.
This diagnostic tested individual packets. The separate player test
covers continuous music. The PSP-1000 remains untested.

**Listener verdict on the PSP-3000.** Only `02 - HE v2 PSP` sounded
centered. The listener could hear tones in `01 - HE v1 PSP` and
`03 - HE v2 PC`, but both sounded a bit off. The cause is unknown.
The measurements above establish channel separation for clips 1 and
3. The listener did not confirm that either sounded natural. These
short, repeated blocks cannot establish how a full song will sound.
The separate PPSSPP replay check counted 432,000 stereo pairs across
the three WAV files.

## Applying the measurements

The player reads the full clock from an explicit HE description.
Its on-demand module lends two banks of 2,048 pairs × 4 bytes
each. The player counts 2,048 pairs per packet when seeking. A half-rate ADTS
header alone cannot distinguish plain AAC-LC from an implicit HE
extension. The [implicit reader](implicit-he.md) checks the opening packet to avoid guessing from the sample rate.

## Functions

### [`observe`](../tests/psplink/he_aac.c#L54)

Compare flags 0 and 2 at 24,000 Hz. Both use the same raw packets.
With 0, the second half of the row retains the test pattern. With 2,
the PSP fills both halves. A failed initialization still returns its
memory and records the error so the next trial can run.

<details>
<summary>Read the full function</summary>

```c
static int observe(FILE *report, unsigned int rate, unsigned int flags) {
    /* Word 11 holds two separate option bytes at offsets 0x2c and
     * 0x2d. For example, flags 2 puts a one in the second byte only.
     * Reset all private words before asking for a fresh workspace. */
    memset(context, 0, sizeof(context));
    context[10] = rate;
    context[11] = (flags & 1) | ((flags >> 1) << 8);
    memset(output, 0x55, sizeof(output));
    /* The last three result words identify the call that stopped,
     * its signed return code and the size reported for the last block. */
    int stage = 1, status = sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC);
    /* Only a successful size query permits a memory request. */
    if (status >= 0) {
        stage = 2;
        status = sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC);
    }
    /* Only the owner of a workspace may initialize or release it.
     * Even a refused option pair still owes the firmware a release. */
    if (status >= 0) {
        stage = 3;
        status = sceAudiocodecInit(context, PSP_CODEC_AAC);
        /* Advance one packet per call. Stop at the first failure or
         * after packet 16. A failed Init never enters the loop. */
        for (int i = 0; status >= 0 && i < PACKETS; ++i) {
            stage = 4 + i;
            const unsigned char *h = source[i]; /* One padded test frame. */
            /* Its 13-bit length spans three bytes and includes the header.
             * Refuse a checksum or an impossible size before subtraction. */
            unsigned int bytes = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
            /* Invalid PC input ends this trial without sending it to the PSP. */
            if (h[0] != 255 || (h[1] & 0xf7) != 0xf1 || bytes <= 7 || bytes > 1543) {
                status = -1;
                break;
            }
            /* For raw input skip the header and move the payload to an
             * aligned address. Clear the rest of the firmware read window. */
            unsigned int skip = flags & 1 ? 0 : 7;
            memset(input, 0, sizeof(input));
            memcpy(input, h + skip, bytes - skip);
            memset(output, 0x55, BANK);
            context[6] = (unsigned long)input;
            context[7] = bytes - skip;
            context[8] = (unsigned long)output;
            context[9] = flags & 2 ? BANK : BANK / 2;
            status = sceAudiocodecDecode(context, PSP_CODEC_AAC);
        }
        /* Save the returned count before release can reuse private words. */
        unsigned long count = context[9];
        /* An uncertain release must stop the next reservation. */
        if (sceAudiocodecReleaseEDRAM(context) < 0) return 0;
        context[9] = count;
    }
    /* Compare one sentinel byte per step after the trial. If a write
     * reached past the larger bank, never start the next trial. */
    for (int i = BANK; i < BANK + GUARD; ++i) {
        /* A changed guard invalidates this measurement. */
        if (output[i] != 0x55) return 0;
    }
    /* Five 32-bit words precede the fixed-size bank even for errors.
     * A short write stops the run so later records cannot slide left. */
    unsigned int result[] = {rate, flags, stage, (unsigned int)status, context[9]};
    return fwrite(result, sizeof(result), 1, report) == 1 && fwrite(output, BANK, 1, report) == 1;
}
```

</details>

### [`main`](../tests/psplink/he_aac.c#L130)

Six files make 34 records. Each rate has one LC control, eight
HE trials and eight v2 trials. The third entry of each group is v2.
An incomplete input stops the test before the next decode, and the
PC rejects the resulting short report.

<details>
<summary>Read the full function</summary>

```c
int main(int argc, char **argv) {
    /* USB points at this checkout's tmp folder. The emulator uses a
     * private Memory Stick. Both paths keep results outside MUSIC. */
    int usb = argc == 2 && !strcmp(argv[1], "usb");
    FILE *data = fopen(usb ? "host0:/he/cases.bin" : "ms0:/cases.bin", "rb");
    FILE *report = fopen(usb ? "host0:/he/report.bin" : "ms0:/report.bin", "wb");
    /* Do not start a firmware session without both files. */
    int loaded = data && report && sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) >= 0;
    int ok = loaded;
    /* Each pass consumes exactly one recording. Stop on a transfer
     * failure. A codec rejection still produces a complete record. */
    for (int song = 0; ok && song < 6; ++song) {
        /* Never combine a partial recording with the previous rows. */
        if (fread(source, sizeof(source), 1, data) != 1) {
            ok = 0;
            break;
        }
        unsigned int rate = song < 3 ? 44100 : 48000;
        /* LC only needs the regular settings. For either HE profile,
         * compare both clocks and all four combinations of option bytes.
         * The first four use the core rate and the rest the full rate. */
        int trials = song % 3 ? 8 : 1;
        /* Each step records a different setting for the same packets.
         * Keep even failed Init results so the PC can explain a refusal. */
        for (int i = 0; ok && i < trials; ++i) {
            unsigned int clock = trials > 1 && i < 4 ? rate / 2 : rate;
            ok = observe(report, clock, i % 4);
        }
    }
    /* Release only the library opened by this run. */
    if (loaded) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    /* Each open can fail independently. Close whichever handles exist. */
    if (data) fclose(data);
    /* A buffered error on the last write also invalidates the report. */
    if (report && fclose(report)) ok = 0;
    sceKernelExitGame();
    /* Some launchers return here after closing the application. */
    return ok ? 0 : 1;
}
```

</details>
