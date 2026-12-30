# AAC in the shared FFmpeg module

Open Format Battery at row 104 and press ×. PLAYERS and Biri-Biri play in
stereo, followed by New me and UNDEAD in mono. The CPU icon identifies
software playback. The player uses FAAD2 here. A separate silent test
forced the same files through FFmpeg 0.8.2 to find out whether that port
could help with recordings that our preferred decoders miss.

## What the FFmpeg test established

Each row below counts **files**, including repeated profiles in different
wrappers. PPSSPP ran first. The PSP-3000 then produced the same outcome,
sample rate, pair count, channel energies, peaks and stereo difference
count on every file. A pair is one left sample and one right sample.

| Inputs | Number | Result with the trial module |
| --- | ---: | --- |
| Main and MPEG-4 LTP in ADTS, 104–107 | 4 | Decoded |
| Main and LTP in M4A, 57 and 61 | 2 | Decoded |
| Explicit HE-AAC v1 and v2 in M4A, 25 and 53 | 2 | Decoded |
| Implicit HE-AAC v1 and v2 tones, each in ADTS and M4A | 4 | Decoded at 44.1 kHz with different left and right channels |
| SSR, Scalable, ER LC, ER LTP, LD, ELD and ELD with SBR in M4A, 65, 72, 76, 80, 88, 92 and 100 | 7 | Open failed. All seven examples already have other player routes. |
| LC tone in LOAS/LATM | 1 | Open failed. This port lacks a reader for the LOAS file framing. |
| LC tone in ADTS immediately afterward | 1 | Decoded |

For the 13 successful files, each ear's sum of squared sample values was
within 0.01 dB of the desktop reference. The largest peak difference was
one signed 16-bit step. These checks can catch lost stereo and large level
errors. They do not compare every waveform sample or establish gapless
playback. The old reader emitted 1,024 extra pairs on 105, 107, 57 and 61.
The v1 and v2 M4A examples had 5,058 and 7,106 extra pairs respectively.
The other five counts matched. The eight failures returned zero pairs.

The [subsequent music test](implicit-he.md) followed up on implicit HE-AAC. A file can name the low-rate core
in its header and carry the extra information for the higher frequencies
inside the music packets. A 22.05 kHz header alone could also mean
ordinary 22.05 kHz LC. The regular player now checks a narrow set of silent first packets for the extension.
The results apply to these files. Unsupported combinations within each
profile, such as additional error recovery tools, need their own inputs.

The [trial build](../tests/psplink/ffmpeg_aac.mk) enables the AAC and
LATM decoders and parsers plus the AAC file reader in a separate
[FFmpeg configuration](../src/modules/codecs/ffmpeg.mk). The PRX grew
from 1,677,202 to 1,811,922 bytes on disk. Both have a 2 MiB private heap.
The test uses its own 64 KiB stack. The normal audio worker keeps its
32 KiB stack. File size and silent decoding alone cannot predict playback
RAM, battery use or the ability to meet every audio deadline.
The production FFmpeg module keeps its existing decoder list.

## What changed in the player

An .aac file with ADTS framing puts a small header before each compressed
packet. Try the first packet of Biri-Biri. Its profile bits are 11 and
its MPEG version is 4, so [adts_rate](playback-review.md#adts_rate)
recognizes LTP. In MPEG-2 the same bits are reserved. Returning zero in
that case prevents the player from starting the wrong decoder.

```mermaid
flowchart TD
    A[Read first ADTS header] --> B{Profile and supported layout}
    B -->|LC| C[Open hardware AAC module]
    B -->|Main or MPEG-4 LTP| D[Open FAAD2 module]
    B -->|Unknown or unsafe| E[Reject before decoding]
    C --> F[Read next packet header]
    D --> F
    F -->|Profile, channels or rate changed| G[Stop with error]
    F -->|Matches| H[Strip header and send compressed payload]
    H --> F
    F -->|Clean end| I[Advance queue]
```

[open_aac](playback-review.md#open_aac) keeps the initial header details
for the lifetime of this song. [adts_packet](playback-review.md#adts_packet)
checks every successive packet against them. A 417-byte frame with a
seven-byte header leaves 410 bytes for the decoder. If only 409 arrive,
the player reports an error. This check also applies to skipped packets.
The .aac wrapper still selects the ID3 tag reader and the ADTS label
in Song information. Existing English and Spanish strings and both states
of the theme badges cover these files.

## Regular player verification

- The [private recipe](format-battery.md#encode) produced 422, 69, 642 and
  73 prediction detections for rows 104–107. The [table](decoder-compatibility.md#format-battery-by-track)
  records channels, rates and bitrates. The four copies read back from the
  PSP matched the PC files. A host test also checked malformed headers,
  mismatched channels and rates, multiple raw blocks and truncated packets.
- PPSSPP opened each song once and advanced automatically. The existing
  FFmpeg, mono ADTS and stereo ADTS regression checks passed.
- PSPLink on the PSP-3000 gave the same 882,688 pairs at 44.1 kHz and
  960,512 at 48 kHz with no late blocks. The longest measured gap between
  submissions was 7.754 ms. The two mono clips had identical left and right
  samples. The FAAD2 totals were 1,024 pairs shorter than the desktop
  reference for Main and matched for LTP. Per-ear energy differed by at
  most 0.026 dB. Browse showed AAC-MAIN on 104 and Song information showed
  AAC-LTP, ADTS, 48 kHz and two channels on 105.
- Listening check on the regular build with physical buttons and volume
  meter. The listener reported good sound for the 104–107 test.
- Both development and standalone package trees were built. Installed
  playback, sleep and resume on the new files remain unverified. The
  installed v0.3 was left untouched. This change uses the existing decoder
  initialization guard. No physical POWER tests were performed here.

## Repeating the comparison

Prepare the [local recordings](../tests/fixtures/README.md#format-battery)
and use a desktop FFmpeg build with libfdk_aac for the test tones.
The [preparation and comparison script](../tests/psplink/ffmpeg_aac.py)
stages private copies under tmp/ffaac. A fresh run must produce two new
report.tsv files. Check their timestamps before comparing.

```sh
./pspdev.sh make -f tests/psplink/ffmpeg_aac.mk -j6 tmp/ffaac/trial/check.prx tmp/ffaac/trial/codecs/ffmpeg.prx
python3 -B tests/psplink/ffmpeg_aac.py
HOME="$PWD/tmp/ffaac/emu" XDG_CONFIG_HOME="$PWD/tmp/ffaac/emu/config" XDG_CACHE_HOME="$PWD/tmp/ffaac/emu/cache" ppsspp-headless --graphics=software --timeout=300 tmp/ffaac/trial/check.prx
```

After PPSSPP finishes, verify the PSPLink prompt and use a clean session
with this project's tmp directory mounted as host0. Run
`./scripts/psplink-send.sh 'ldstart host0:/ffaac/trial/check.prx usb'`.
Wait for the test to exit, then run
`python3 -B tests/psplink/ffmpeg_aac.py --check`. A missing line, a
changed rejection or a mismatch in the measurements fails the comparison.

## Function review

### [`av_probe_input_buffer`](../src/third_party/ffmpeg-0.8.2/libavformat/utils.c#L503)

The first PSP run stopped at file 20. FFmpeg had read 49,016 bytes of
LOAS data without recognizing the file. While trying a larger search
buffer it requested about 1 MiB and lost its old pointer when the new
allocation failed. The PSP reported a bus error while writing padding
at address 49,016, exactly the file length added to a null pointer.

Read the assignment to `larger` below. On success it becomes the buffer
for the next read. On failure the old allocation is still owned by this
function, so it can free it and report insufficient memory before the
padding write. Both module builds include this correction. The rerun
rejected file 20 cleanly and decoded file 21. This function belongs to
[FFmpeg and the PSP port](ffmpeg-08.md), with the local change identified
in the [module notice](../src/modules/codecs/licenses/ffmpeg.txt).

<details>
<summary>Read the full function</summary>

```c
int av_probe_input_buffer(AVIOContext *pb, AVInputFormat **fmt,
                          const char *filename, void *logctx,
                          unsigned int offset, unsigned int max_probe_size)
{
    AVProbeData pd = { filename ? filename : "", NULL, -offset };
    unsigned char *buf = NULL;
    int ret = 0, probe_size;

    if (!max_probe_size) {
        max_probe_size = PROBE_BUF_MAX;
    } else if (max_probe_size > PROBE_BUF_MAX) {
        max_probe_size = PROBE_BUF_MAX;
    } else if (max_probe_size < PROBE_BUF_MIN) {
        return AVERROR(EINVAL);
    }

    if (offset >= max_probe_size) {
        return AVERROR(EINVAL);
    }

    for(probe_size= PROBE_BUF_MIN; probe_size<=max_probe_size && !*fmt && ret >= 0;
        probe_size = FFMIN(probe_size<<1, FFMAX(max_probe_size, probe_size+1))) {
        int ret, score = probe_size < max_probe_size ? AVPROBE_SCORE_MAX/4 : 0;
        int buf_offset = (probe_size == PROBE_BUF_MIN) ? 0 : probe_size>>1;

        if (probe_size < offset) {
            continue;
        }

        /* YAPMP, 2026-12-30. An unrecognized recording can make this
         * search grow to 1 MiB on a PSP with a 2 MiB decoder heap.
         * Keep the old allocation until the larger one succeeds. */
        unsigned char *larger = av_realloc(buf, probe_size + AVPROBE_PADDING_SIZE);
        if (!larger) {
            /* The old buffer still belongs to this search. Release it
             * and report failure before reading or padding through NULL. */
            av_free(buf);
            return AVERROR(ENOMEM);
        }
        buf = larger;
        if ((ret = avio_read(pb, buf + buf_offset, probe_size - buf_offset)) < 0) {
            /* fail if error was not end of file, otherwise, lower score */
            if (ret != AVERROR_EOF) {
                av_free(buf);
                return ret;
            }
            score = 0;
            ret = 0;            /* error was end of file, nothing read */
        }
        pd.buf_size += ret;
        pd.buf = &buf[offset];

        memset(pd.buf + pd.buf_size, 0, AVPROBE_PADDING_SIZE);

        /* guess file format */
        *fmt = av_probe_input_format2(&pd, 1, &score);
        if(*fmt){
            if(score <= AVPROBE_SCORE_MAX/4){ //this can only be true in the last iteration
                av_log(logctx, AV_LOG_WARNING, "Format %s detected only with low score of %d, misdetection possible!\n", (*fmt)->name, score);
            }else
                av_log(logctx, AV_LOG_DEBUG, "Format %s probed with size=%d and score=%d\n", (*fmt)->name, probe_size, score);
        }
    }

    if (!*fmt) {
        av_free(buf);
        return AVERROR_INVALIDDATA;
    }

    /* rewind. reuse probe buffer to avoid seeking */
    if ((ret = ffio_rewind_with_probe_data(pb, buf, pd.buf_size)) < 0)
        av_free(buf);

    return ret;
}
```

</details>

### [`measure_clip`](../tests/psplink/ffmpeg_aac.c#L38)

Read the count and final result together. A song could fail after returning
one good second. Only a zero final result confirms that the module reached
the end. A mono recording should have identical output in both ears.

<details>
<summary>Read the full function</summary>

```c
static void measure_clip(CodecEntry entry, const char *path, FILE *report) {
    /* One bank of 1,024 interleaved left and right samples, reused only
     * after both levels have been measured. Keep it off the thread stack. */
    static int16_t pcm[CODEC_PAIRS * 2] __attribute__((aligned(64)));
    long long energy[2] = {0}; /* A million squared 16-bit values exceed 32 bits. */
    int peak[2] = {0}, different = 0, total = 0;
    int count = -1; /* Zero means the decoder reached its own end marker. */
    unsigned int start = sceKernelGetSystemTimeLow();
    int hz = entry(CODEC_OPEN, path, 0, NULL);
    /* Limit a looping decoder to 1,500 banks, enough for a 20-second
     * clip with encoder padding. A positive final count exposes that cap. */
    for (int bank = 0; hz > 0 && bank < 1500; ++bank) {
        count = entry(CODEC_READ, NULL, 0, pcm);
        /* Stop at EOF, an error or a size that would overrun the bank. */
        if (count <= 0 || count > CODEC_PAIRS) break;
        total += count;
        /* Each pair contains two signed samples. Visit only the returned
         * pairs so a short last block cannot reuse old sound. */
        for (int i = 0; i < count; ++i) {
            /* Count stereo differences before discarding this pair. */
            if (pcm[2*i] != pcm[2*i+1]) ++different;
            /* Channel zero is left, channel one is right. Squaring keeps
             * positive and negative waves from cancelling each other. */
            for (int c = 0; c < 2; ++c) {
                int sample = pcm[2*i+c];
                energy[c] += sample * sample;
                /* Keep the largest magnitude even if the peak is negative. */
                if (abs(sample) > peak[c]) peak[c] = abs(sample);
            }
        }
    }
    /* Close also releases a partly opened file. The next clip can now
     * reuse this module. Elapsed microseconds include reads and metering. */
    entry(CODEC_CLOSE, NULL, 0, NULL);
    fprintf(report, "%s\t%d\t%d\t%d\t%u\t%lld\t%lld\t%d\t%d\t%d\n",
            path, hz, total, count, sceKernelGetSystemTimeLow() - start,
            energy[0], energy[1], peak[0], peak[1], different);
    fflush(report);
}
```

</details>

### [`main`](../tests/psplink/ffmpeg_aac.c#L90)

Read each path from the test folder and reuse one module. Ending with
a playable file after a rejected one makes a cleanup mistake visible.
On hardware, usb directs both the list and the report to the PC.

<details>
<summary>Read the full function</summary>

```c
int main(int argc, char **argv) {
    const char *base = argc == 2 && !strcmp(argv[1], "usb") ? "host0:/ffaac/probe/" : "ms0:/";
    char path[1026]; /* Up to 1,024 path bytes, one newline and a terminator. */
    snprintf(path, sizeof(path), "%sffmpeg.prx", base);
    int id = sceKernelLoadModule(path, 0, NULL);
    int status = -1, result = 1; /* Only a complete list clears the failure. */
    CodecEntry entry = NULL;
    CodecLink link = {CODEC_VERSION, &entry}; /* Borrowed during module startup. */
    /* A failed load owns no module. Never pass its error code to Start. */
    if (id >= 0) {
        int started = sceKernelStartModule(id, sizeof(link), &link, &status, NULL);
        /* Only a resident module can lend us an entry point. */
        if (started >= 0 && !status) {
            snprintf(path, sizeof(path), "%scases.txt", base);
            FILE *cases = fopen(path, "r");
            snprintf(path, sizeof(path), "%sreport.tsv", base);
            FILE *report = fopen(path, "w");
            /* Require both handles and the verified interface before decoding. */
            if (cases && report && entry) {
                /* Advance one complete line at a time. Stop before a truncated
                 * name can select an unrelated song. Each line ends in LF. */
                while (fgets(path, sizeof(path), cases)) {
                    char *line = strchr(path, '\n');
                    /* Reject a missing terminator or empty name. */
                    if (!line || line == path) break;
                    *line = 0;
                    measure_clip(entry, path, report);
                }
                /* Only a clean end after the last record means success. */
                result = !feof(cases) || ferror(cases) || ferror(report);
            }
            /* Each open can fail independently. Close only owned handles. */
            if (cases) fclose(cases);
            /* Flush and release the output even if the input was missing. */
            if (report) fclose(report);
            sceKernelStopModule(id, 0, NULL, &status, NULL);
        }
        sceKernelUnloadModule(id);
    }
    /* Return to the test launcher even when the list could not open. */
    sceKernelExitGame();
    return result;
}
```

</details>
