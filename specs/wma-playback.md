# WMA through Browse

Open **Kaizin Formats → WMA 44100**. Choose a song with ×, then press R twice
to see its credits and the folder cover. Press × to pause and resume.
Left and Right in Now Playing change songs. The [original experiment](wma-probe.md)
read a list made on the PC. In the player you can rename a song or put a
different album on the card. Browse uses the actual directory and the
decoder opens the exact path you selected.

## What the player needs

For the PSP-3000 running firmware 6.61, build with
`./pspdev.sh make volume-test`, then start
`PSP_APP_NAME=psplayer-volume ./scripts/psplink-run.sh` in a fresh PSPLink
session. The launcher loads the volume reader, Sony's ASF file reader and
a temporary kernel helper that starts the Media Engine in mode 3. These
services last until reset. Only a WMA selection loads `codecs/wma.prx`
and its two sound buffers. No firmware files are installed.

**Standalone on ARK 6.61.** Launch the [card installation](wma-startup.md)
from the PSP menu. It prepares the same services at the first valid
WMA selection. Only the WMA modules need the custom firmware loader.
A failed open leaves the selected song on screen with Cannot play.

Use unprotected WMA Standard v2, one stereo stream numbered 1, 16-bit
output at 44,100 or 48,000 Hz. Pro, Voice, Lossless and protected files
are outside this implementation. FLAC and ATRAC1 use the chip warning.
WMA uses Sony's decoder and needs no FFmpeg library on the PSP.

## Follow one selection

```mermaid
flowchart TD
    Folder[Browse sees .wma] --> Header[Read speed from the ASF header]
    Header --> Press[Press Cross]
    Press --> Tags[Read credits and look for folder artwork]
    Press --> Open[Audio worker opens the selected path]
    Open --> Ready{Header and decoder available?}
    Ready -->|No| Fail[Release resources and stay on this song]
    Ready -->|Yes| Packet[Sony reader finds a compressed packet]
    Packet --> Row[Decode into the free row A or B]
    Row --> Output[Send blocks of 1024 stereo pairs]
    Output -->|More music| Packet
    Output -->|Stop or end| Drain[Drain output before releasing the module]
```

Start with [audio_wma](playback-review.md#audio_wma) to see how the player
checks lengths before reading any text. ASF is the outer file layout.
It stores the length of the music and the initial wait separately.
For a song lasting 58.8 seconds after that wait, Now Playing rounds to
00:59. The decoder uses the finer measurement to distinguish an ordinary
end from a broken file that stops just after it starts.

Follow [open_wma](playback-review.md#open_wma) into the functions below.
If a packet produces 8,192 bytes, each pair of left and right samples
occupies four bytes. The speaker gets two blocks of 1,024 pairs.
The second block starts 4,096 bytes into the same row. Decoding the next
packet into the other row lets the last block finish undisturbed.

## Verification

- **Standalone PSP-3000** — The listener confirmed clean playback from
  the PSP menu, including WMA → MP3 → WMA. See [startup checks](wma-startup.md#how-we-checked-it).

- The PC read the headers of all 14 private Kaizin tracks and both test
  rates. No list of those tracks ships with the player.
- [The emulator check](003-playback-tests.md#wma-in-browse) exercises
  the two badge states, a missing module and recovery to MP3. It cannot
  establish that the hardware decoder produces clean sound.
- **Listener report on the PSP-3000** — WMA played in the regular
  player. The first report said covers were missing. A separate silent
  launch restored Aisai with its Kaizin cover. After a fresh launch and
  a song change, the listener confirmed both sound and artwork on WMA
  and MP3. The artwork code did not change between those runs.
- A clean build verified that the WMA decoder and both Classic badges
  are packaged. The 29 host tests passed. A separate simulated PSPLink
  session checked the 6.61 startup order. The hardware session loaded
  the same services manually. Confirm automatic launch on a future run.

## Functions in the WMA module

### [`wma_bytes`](../src/modules/codecs/wma.c#L65)

The file stays open across calls. Asking for 743 bytes and receiving 100 reports 100 to the parser, so a short read never becomes a complete packet by accident.

<details>
<summary>Read the full function</summary>

```c
static int wma_bytes(void *owner, void *data, SceSize bytes) {
    (void)owner;
    /* The open file retains the new position for the following call. */
    return sceIoRead(input, data, bytes);
}
```

</details>

### [`wma_seek`](../src/modules/codecs/wma.c#L83)

The parser gives us byte positions. A negative offset can be valid when counting from the end. A negative result from the driver means the jump failed.

<details>
<summary>Read the full function</summary>

```c
static SceOff wma_seek(void *owner, void *unused, SceOff offset, int origin) {
    (void)owner;
    (void)unused;
    /* Pass back the actual position so a failed seek remains visible. */
    return sceIoLseek(input, offset, origin);
}
```

</details>

### [`wma_close`](../src/modules/codecs/wma.c#L99)

Closing the file and returning decoder memory are separate steps. If the firmware refuses a release, the flag remains set for the next stop attempt.

<details>
<summary>Read the full function</summary>

```c
static int wma_close(void) {
    /* A failed file open never produced a handle to close. */
    if (input >= 0) sceIoClose(input);
    input = -1;
    /* Refuse a clean stop while the decoder still owns special memory. */
    if (reserved && sceAudiocodecReleaseEDRAM(codec) < 0) return 1;
    reserved = 0;
    /* Nothing borrows the decoder workspace now. */
    return 0;
}
```

</details>

### [`wma_fill`](../src/modules/codecs/wma.c#L120)

Follow a new song through two empty decoder results. The third result can finally put 8,192 bytes into row A. An early parser stop with minutes left is a failure.

<details>
<summary>Read the full function</summary>

```c
static int wma_fill(void) {
    unsigned long *frame = parser + 3338; /* Eight words owned by the ASF reader. */
    /* Each turn consumes one packet. Eight empty results in a row stop
     * a broken stream without trapping the audio worker in a busy loop. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        frame[0] = (unsigned long)packet;
        int status = sceAsfGetFrameData(parser, 1, frame);
        /* The parser stop code is valid near the measured end only.
         * Allow four 2,048-pair packets for delay and rounded timing. */
        if ((unsigned int)status == 0x86400404u) return remaining <= 4 * 2048 ? 0 : -1;
        /* Never submit stale bytes after a failed card read. */
        if (status < 0) return -1;
        codec[6] = (unsigned long)packet;
        codec[8] = (unsigned long)pcm[row];
        codec[9] = sizeof(pcm[row]); /* Capacity on input, produced bytes afterwards. */
        /* Preserve the precise frame description tested on firmware 6.61.
         * The first-frame flag belongs in word 19, after the lengths. */
        codec[15] = frame[2];
        codec[16] = frame[3];
        codec[17] = frame[5];
        codec[18] = frame[6];
        codec[19] = frame[4];
        status = sceAudiocodecDecode(codec, WMA_CODEC);
        /* A channel write always takes 1,024 pairs of four bytes each.
         * Reject any incomplete block or output exceeding this row. */
        if (status < 0 || codec[9] > sizeof(pcm[row]) || codec[9] % (4 * CODEC_PAIRS)) return -1;
        /* Leave row unchanged during the decoder's initial delay. */
        if (!codec[9]) continue;
        sceKernelDcacheWritebackRange(pcm[row], codec[9]);
        first = 0;
        ready = codec[9] / 4;
        /* Return before another packet can overwrite these samples. */
        return 1;
    }
    /* Persistent silence from the decoder is a failure, never an automatic skip. */
    return -1;
}
```

</details>

### [`wma_read`](../src/modules/codecs/wma.c#L168)

One packet can feed two speaker writes. Pair 1,024 begins at short index 2,048. The second call returns that address in the same row. Only the following packet needs row B.

<details>
<summary>Read the full function</summary>

```c
static int wma_read(int16_t **samples) {
    /* The caller belongs to another PRX. Restore its global pointer on
     * every exit, including parser errors. Compile this wrapper with -G0. */
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    *samples = NULL;
    /* An unread second half must be delivered before asking for more. */
    int result = first == ready ? wma_fill() : 1;
    /* Negative and zero results leave the caller with no output address. */
    if (result > 0) {
        *samples = pcm[row] + first * 2;
        first += CODEC_PAIRS;
        remaining = remaining > CODEC_PAIRS ? remaining - CODEC_PAIRS : 0;
        /* Flip only on the last block. A pause retains the borrowed row. */
        if (first == ready) row = 1 - row;
        result = CODEC_PAIRS;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A failure asks the worker to drain the last successful submission. */
    return result;
}
```

</details>

### [`wma_open`](../src/modules/codecs/wma.c#L201)

A resume at second 25 asks the ASF parser for 25,000 milliseconds. Check the reported speed against the selected file before reserving memory. The worker keeps the speaker clock at that speed.

<details>
<summary>Read the full function</summary>

```c
static int wma_open(const WmaLink *song) {
    /* This module imports a fixed firmware service. Check its startup
     * result before asking the decoder for workspace. */
    if (psplayer_wma_boot_result() < 0) return 0;
    input = sceIoOpen(song->path, PSP_O_RDONLY, 0);
    /* A missing file must not leave a callable reader behind. */
    if (input < 0) return 0;
    parser[0] = 1; /* Stream one, the single audio stream checked at open. */
    parser[2] = 0x000cc003; /* Firmware ASF parser configuration used in the probe. */
    /* The firmware must fit its private tables inside our 32 KiB array. */
    if (sceAsfCheckNeedMem(parser) < 0 || !parser[8] || parser[8] > sizeof(scratch)) return 0;
    parser[9] = (unsigned long)scratch;
    /* The two callbacks remain valid until the module is stopped. */
    if (sceAsfInitParser(parser, NULL, wma_bytes, wma_seek) < 0) return 0;
    /* The parser uses 16-bit fields. Assemble both halves of each word. */
    unsigned int rate = scratch[2] | (unsigned int)scratch[3] << 16;
    unsigned int bytes = scratch[4] | (unsigned int)scratch[5] << 16;
    unsigned int block = scratch[6];
    /* A mismatched or oversized frame cannot use the verified layout. */
    if (scratch[0] != 2 || rate != song->rate || !bytes || !block || block > sizeof(packet)) return 0;
    codec[5] = 1; /* WMA workspace query flag. Reject error values in word 4. */
    if (sceAudiocodecCheckNeedMem(codec, WMA_CODEC) < 0 || !codec[4] ||
        codec[4] > 2 * 1024 * 1024 || sceAudiocodecGetEDRAM(codec, WMA_CODEC) < 0) return 0;
    reserved = 1;
    /* High half holds two channels or 16 bits. Low half holds the format
     * tag 0x0161 or the compressed frame size, respectively. */
    codec[10] = (2u << 16) | 0x0161;
    codec[11] = rate;
    codec[12] = bytes;
    codec[13] = (16u << 16) | block;
    codec[14] = scratch[7];
    /* Even an unsuccessful initialization must return reserved memory. */
    if (sceAudiocodecInit(codec, WMA_CODEC) < 0) return 0;
    int ms = song->second * 1000; /* The caller checked signed millisecond range. */
    /* A failed resume must not quietly play the beginning with a later clock. */
    if (sceAsfSeekTime(parser, 1, &ms) < 0) return 0;
    remaining = song->frames - (uint64_t)song->second * rate;
    /* The new module's zero-initialized first and ready trigger a decode. */
    return 1;
}
```

</details>

### [`module_start`](../src/modules/codecs/wma.c#L252)

The loader copies the startup message. The pointer inside it still names a slot in the player. A rejected header or failed decoder setup leaves that slot empty.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    WmaLink *song = argp;
    /* Reject unrelated launchers before following any pointer. */
    if (!song || args != sizeof(*song) || song->version != CODEC_VERSION ||
        !song->read || !song->path) return 1;
    /* On error no function address escapes the failed module. */
    if (!wma_open(song)) {
        wma_close();
        return 1;
    }
    *song->read = wma_read;
    /* The player can call the reader until the channel has drained. */
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/wma.c#L277)

After the output channel drains, a stop returns special decoder memory. Only an accepted stop lets the player unload the module containing both sample rows.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A failed release keeps the module loaded for another cleanup attempt. */
    return wma_close();
}
```

</details>

## Checking the reported MP3 stall

The listener confirmed that the cover appeared on the separate screenshot
run. The display then stayed on Loading for YOASOBI's second MP3 in
THE BOOK 3. Two observations found the same audio worker with 651
releases and 162,769 run clocks. Its wait was on `SceMediaEngineRpcWait`.
Sony's MP3 library was present. The WMA decoder was absent.
These observations locate the wait. They do not identify its cause.

The [earlier MP3 investigation](003-playback-tests.md#early-mp3-ends)
found the same wait before WMA integration. This run included debugger
activity. Reset the stalled session and repeat without captures. Never
free the audio worker's buffers while the firmware can still use them.

### Long idle with the display off

On the subsequent listening run the screen went dark without a system
suspend. Loading stalled after that idle period. Choosing another track
restored playback. There was no thread capture during this second stall.
The earlier firmware wait cannot explain this incident by itself.

For a follow-up, compare the same selection immediately after launch
and after the display timeout. Keep the debugger idle. If it happens
again, record the selected format, saved second and whether the audio
worker was opening a stream, waiting for the previous song to stop or
already sending samples. Check the same MP3 outside PSPLink separately.
