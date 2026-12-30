# Can the PSP play WMA songs through its Media Engine?

The [album check](#private-album-test) plays real songs from the card.
In the original tone check, a listener should hear two short tones of the same pitch with a gap in
between. One was encoded at 44,100 stereo pairs per second and the other
at 48,000. This experiment lives under tests/psplink. The [regular player](wma-playback.md) now uses the same helper
in its PSPLink volume session. The [WMA investigation](007-formats.md#wma-feasibility)
explains why we are testing this path.

## Which part needs special permission?

A PRX is a file containing code the PSP can load. An ordinary PRX runs
with the same access as the music player. A kernel PRX runs with system
privileges. The temporary helper asks Sony’s driver for mode 3 once
on its own startup thread. The ordinary program can read the saved status
and cannot supply pointers, choose a mode or issue a second request.
The helper opens no files and installs no plugin. A faulty driver call
can still freeze the console. A PSPLink reset removes the test modules.

```mermaid
sequenceDiagram
    participant L as PSPLink
    participant H as Kernel helper
    participant U as Ordinary test program
    participant M as Sony Media Engine
    L->>L: Load Sony ASF reader and volume meter
    L->>H: Start temporary helper
    H->>M: Request mode 3
    M-->>H: Save driver status
    L->>U: Start test
    U->>H: Read saved status
    H-->>U: Return one number
    U->>M: Query workspace and submit packets from Sony ASF reader
    M-->>U: Stereo PCM samples
    U->>U: Check pitch and peak, release decoder memory
    U->>U: Cross plays the checked excerpts
```

## Results on the PSP-3000

An early test stalled in the system module loader before the helper
call. The final version loads only the base audio library in the test
program. Loading Sony's ASF reader from ordinary code returned
`0x80020148`. PSPLink successfully loaded the console's own copy.
This makes a standalone launch a separate piece of work.

Without startup in the helper, the WMA query returned status zero and an
unusable workspace size of `0x80000003`. Requesting mode 3 through a
direct user call into the helper returned `0x800200D1`. Making that
request once on the helper's own startup thread returned zero, and the
workspace became `0xA8E0` (43,232 bytes). An intermediate test using
estimated packet fields failed with `0x807F00FC`. The final test used
Sony’s frame descriptions and successfully decoded both WMA files.

| WMA v2 stereo | Compressed block | Rising crossings per channel | Peak per channel |
| --- | ---: | ---: | ---: |
| 44,100 Hz | 743 bytes | 122 | 2,909 |
| 48,000 Hz | 682 bytes | 113 | 2,917 |

The automatic check saved 24,576 pairs per file in RAM. It measured
the second half of each excerpt to allow for startup delay. The listening
test replays those samples without reopening either file. This verifies a
short decode. Seeking, suspend, standalone startup and a
switch back to MP3 are outside this test. We have not established that every
other way to start the decoder requires kernel privileges.

### Listening check

On the first manual run the listener heard silence. For the retry the
test used PSPlayer's [audio output](../src/audio/audio_output.c), flushed
the copied clips to memory and used the player's regular button sampling.
It displayed the active rate and reported when both channels had been
released. Those changes were tested together, so this does not isolate
the cause of the initial silence.

The listener heard both tones on the retry but had to put an ear against
the PSP. An independent PC decode of the same two WMA files gave the
same peaks as the PSP in the measured halves, 2,909 and 2,917 out of
32,768 in magnitude. Both are approximately −21 dBFS. The test files
themselves are quiet. These measurements cover the digital samples
before system volume and the speakers. They cannot establish how loud
a real song will sound. Keep application gain at the usual full level.

For the firmware interfaces see LightMP3's [driver identifiers](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/cooleyesBridge/src/sceMeCore_driver3xx.S),
[mode selection](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/players/player.c#L125-L147),
[ASF layout](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/players/libasfparser/pspasfparser.h)
and [WMA decoding](https://github.com/ErikPshat/lightmp3/blob/master/src_v2/players/wmaplayerME.c).
The test PSP reported firmware 6.61 and the matching driver export.
Only Sony's existing firmware modules supply the parser and decoder.

## Private album test

Start on Kaizin with the system volume low. Cross starts playback, pauses
and resumes. Left and Right start the previous or next song immediately.
Left on the first track restarts it. Select exits. Finishing or skipping
the last song exits too. The isolated test uses Classic's renderer, button
art and real volume reading on a single Now Playing screen. It knows
the artist and album in advance. The release's album browser, artwork
loader and supported formats are unchanged.

Create the [private test album](../tests/fixtures/README.md#private-wma-album).
Copy its 14 WMA files and cover to
`ms0:/PSP/MUSIC/Kaizin Formats/WMA 44100/`. Leave the source folder
untouched. Follow the isolated build and module setup below, changing
only the final launch command for each fresh PSPLink session.

| Launch command | What to look for |
| --- | --- |
| `./wma/probe.prx album-silent` | Decode tracks 01 and 02 through the end, then 40 packets of each remaining song. The result stays visible for 45 seconds. |
| `./wma/probe.prx album` | Start paused. Play through the transition around 00:59, then try pausing and skipping. Keep PSPLink idle during listening. |

```mermaid
flowchart TD
    list[Read 14 filenames and counts once from the PC] --> open[Open one song on the card]
    open --> read[Sony ASF reader supplies a packet]
    read --> decode[Media Engine fills the free row]
    decode -->|Zero pairs| read
    decode -->|Sound| output[Write directly from this row in blocks of 1024 pairs]
    output -->|All writes accepted| swap[Choose the other row]
    swap --> read
    output -->|Write failed| stop
    read -->|Expected end or skip| close[Drain audio, release decoder, close file]
    close -->|Another song| open
    read -->|Early error| stop[Release resources and show the failure]
    decode -->|Decoder error| stop
```

A packet contains compressed music. For this test a decoded packet
normally produces 2,048 stereo pairs. Each pair contains two 16-bit
samples, so the decoder reports 8,192 bytes. Two writes of 1,024
pairs use that sound. The next packet can fill the other buffer.
The total amount of music on the card has no effect on buffer size.

### Automated checks

The PC decoded all 14 files, about 52 minutes 15 seconds in total.
The title, artist, album and track tags matched the WAVs. Each duration
was within 0.1 seconds of its source. The PSP directory contained all
15 expected files with matching lengths, 54,342,722 bytes including the
cover. PPSSPP checked cleanup with the host drive absent.

On track 01 the PSP reader reported `0x86400404` after 1,266 packets.
The PC counted 1,267. The test accepts that specific code only on the
last expected read. If it arrives after 42 packets, the test stops on
that song. This is a rule for these fixtures. It does not establish an
end-of-file convention for arbitrary WMA files. Two packets of decoder
delay and that last read leave 1,264 × 2,048 = 2,588,672 stereo pairs.
The test does not establish sample-perfect endings.

Two earlier runs with PSPLink captures during decoding failed on track
02. One reported `0x807F00FC` after 941 packets and one waited for
`SceMediaEngineRpcWait` with no progress across checks. With a fresh
session and no mid-decode captures the shorter check passed both full
songs and all 12 openings. Track 14 reported 79,872 stereo pairs from
40 packets. These observations do not prove what caused the failures.

### Comparing decoded sound with the PC

The silent run saves 24,576 pairs from track 01 starting at pair
180,224 in the private file `tmp/wma/check.pcm`. These are signed
16-bit little-endian numbers, alternating left and right. Aligning the
same passage with the PC decode put its start at pair 182,272 there.
All 49,152 values differed by at most one step. The largest absolute
sample was 18,580 on both. This tests that passage before speaker output.
It cannot measure a pop introduced while the driver reads the samples.

### Why alternate two buffers?

While the speakers play the end of Kaizin, the driver can still be
reading our last submitted block. DMA means the hardware reads the
samples directly from their addresses in RAM. The PSP's SRC audio
channel can hold two such addresses. With one writer, a blocking call
can return while the newest block is still playing. See the
[hardware tests and driver explanation](https://github.com/hrydgard/ppsspp/blob/master/docs/sceAudio.md#two-buffers-on-the-src-channel).

The original text test cleared the same row for the next decode. The
first version that sounded clean copied the sound into 24 separate
slots. The new version gives the decoder two destinations and passes
the resulting addresses straight to the driver. Both versions use
Classic, full gain, the same songs, and 1,024 stereo pairs per write.

| Turn | Decoder destination | What the driver may still be reading afterwards |
| --- | --- | --- |
| Decode 2,048 pairs and submit both halves | A | The second half of A |
| Receive an empty packet, submit nothing | B | The second half of A |
| Decode 2,048 pairs and submit both halves | B again | The second half of B |
| Decode the next packet | A | B can finish while A fills |

Try tracing the second turn in [play_song](#play_song). The packet
counter advances. The buffer choice stays on B because no new write
has allowed A to finish. Choosing by odd or even packet number would
erase A too early. An output failure ends the run through channel
cleanup before another packet can overwrite either buffer.

| Playback memory | Previous Classic test | Direct output |
| --- | ---: | ---: |
| Decoder destinations | 16 KiB | 32 KiB |
| Separate playback copy | 96 KiB | 0 |
| PCM used to play an album | 112 KiB | 32 KiB |
| Total static zero-initialized storage in the test executable | 494,620 bytes | 314,396 bytes |

The difference in static storage is 176 KiB. The previous build also
kept a second unused 96 KiB tone clip during album listening. The silent
comparison now allocates one clip and the tone test allocates two, both
from the existing 1 MiB heap. Playing the album allocates neither.
The copy removed from the listening loop moved 44,100 × 4 = 176,400
bytes per second. The test still clears the free row and makes the
returned bytes visible to the hardware. CPU load and battery life
have not been measured.

### Comparing the two Classic builds

The new build passed the PPSSPP missing-input cleanup check. The PSP-3000
passed the silent album check on the same files, including tracks 01 and
02 and 40 packets from each remaining song. The entire 98,304-byte
excerpt of Kaizin matched the previous PSP capture byte for byte.
Both separate 44.1 and 48 kHz tone checks passed with the new allocation.
These checks run with the speakers closed. Listening is the check for
crackling at the handoff to the audio driver.

A temporary PC test substituted a reader that keeps checking the most
recent block until the next write. Across 10,000 successful writes the
addresses stayed inside the selected decoder rows and the live block
stayed intact, including during empty decodes. The test also simulated
a failed second write, an early and an expected parser stop, and invalid
byte counts. Each run reached channel cleanup exactly once. Address and
undefined-behavior checks passed. Leak detection was unavailable in the
traced test environment.

For the previous Classic build a paused capture confirmed the cover, player
background, controls, track count and real volume meter. A fresh
PSPLink session followed for listening.

### Listener feedback

The initial text diagnostic crackled across songs and showed no GUI.
The listener reported that the 24-slot test sounded good on the PSP-3000
and described the sound as clean when asked about the transition from
Kaizin to Kaikai Kitan. After Select, PSPLink confirmed the test modules
had unloaded. Listening through the entire album remains unverified.
That run changed buffer reuse and display scheduling together, so
the listening result alone cannot attribute the improvement to just one
of those changes.

The listener reported that the two-buffer version sounded excellent
on the PSP-3000. PSPLink confirmed that the test and its helper had
unloaded after the session. This verdict covers the listening run.
Pause, skipping and the automatic transition were not rated separately.

## Reproduce the isolated build

Use the SDK container from the project root. FFmpeg creates artificial
signals on the PC. No FFmpeg component is linked into either PSP module.
The file names below are reserved for these fixtures. Use no other files.

```sh
./pspdev.sh make -f tests/psplink/wma.mk wma-test
for rate in 44100 48000
do
    ffmpeg -nostdin -v error -f lavfi -i "sine=frequency=440:sample_rate=$rate:duration=2" \
        -ac 2 -c:a wmav2 -b:a 128k "tmp/wma/$rate.wma"
done
```

Run `ppsspp-headless --graphics=software --log --timeout=4 tmp/wma/probe.prx`
first. The missing host0 file should lead to unloading the base codec
library and exiting. The emulator cannot validate the kernel call.

Verify the PSPLink prompt, firmware and module list before the separate
hardware check. On the tested firmware 6.61, with host0 mapped to tmp
and no active player, use a fresh session and the following PSPLink
commands. Check that each module loads before starting the next.

```text
cd host0:/
ldstart flash0:/kd/libasfparser.prx
ldstart host0:/volume-reader.prx
ldstart host0:/wma/helper.prx
./wma/probe.prx silent
```


The silent check waits 15 seconds for a screen capture and exits without
opening the speaker channel. For a listening check start again in a fresh
session without the word silent. Leave the debugger idle until the
listener finishes. Cross plays only checked samples and Select exits.

## Function review

Start at [main](#main) in the ordinary program. Follow the small call to
[psplayer_wma_boot_result](#psplayer_wma_boot_result) into the helper. All the file
reading and sample counting happens back in the ordinary program.

### [`module_start`](../src/modules/system/wma_helper.c#L38)

Loading the helper requests mode 3 once on the startup thread. On a different firmware the check rejects the module before the driver call.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A different firmware could use a different driver entry point. */
    if (sceKernelDevkitVersion() != 0x06060110) return 1;
    boot_status = sceMeBootStart660(3);
    /* Keep a failed result readable too. Loading alone never proves sound. */
    return 0;
}
```

</details>

### [`psplayer_wma_boot_result`](../src/modules/system/wma_helper.c#L56)

The number 3 selects a Media Engine mode. The separate number 0x1005 tells the audio library which type of compressed sound it will receive. The caller cannot choose another driver operation.

<details>
<summary>Read the full function</summary>

```c
int psplayer_wma_boot_result(void) {
    /* The number is fixed from startup until this module unloads. */
    return boot_status;
}
```

</details>

### [`module_stop`](../src/modules/system/wma_helper.c#L71)

The reader owns every file and sample. By the time PSPLink removes this helper, there is no reader thread inside it to stop.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No background work can outlive the caller. */
    return 0;
}
```

</details>

### [`test_album`](../tests/psplink/wma_probe.c#L602)

Left on the first song reopens the same file. At the other end, finishing track 14 stops the test. A bad list row prevents every song from opening, so an incomplete list cannot silently change the test order.

<details>
<summary>Read the full function</summary>

```c
static int test_album(int silent) {
    FILE *list = fopen("host0:/wma/album.txt", "rb");
    /* No track can be checked without the expected counts. */
    if (!list) return 0;
    /* Fill one table slot per line. A missing or malformed row cancels
     * the whole run before any audio channel can open. */
    for (int i = 0; i < TRACKS; ++i) {
        char line[80]; /* Five digits, space, up to 63 name bytes, newline and zero. */
        Track *track = &album[i];
        /* The width leaves room for the terminating zero. Reject paths,
         * short lists and zero counts before using the captured name. */
        if (!fgets(line, sizeof(line), list) ||
            sscanf(line, "%5u %63[^\r\n]", &track->packets, track->name) != 2 ||
            !track->packets || track->packets > 99999 || strpbrk(track->name, "/\\:") ||
            strlen(track->name) < 10 || strcmp(track->name + strlen(track->name) - 4, ".wma")) {
            fclose(list);
            return 0;
        }
    }
    fclose(list);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    /* Prepare the picture once. Missing or short artwork fails before
     * the graphics chip or audio driver borrows any of our buffers. */
    if (!silent) {
        FILE *picture = fopen("host0:/wma/cover.rgb565", "rb");
        /* Without this fixture we cannot check the intended screen. */
        if (!picture) return 0;
        size_t bytes = fread(artwork, 1, sizeof(artwork), picture);
        fclose(picture);
        /* Never show leftover rows from a partial image. */
        if (bytes != sizeof(artwork)) return 0;
        sceKernelDcacheWritebackRange(artwork, sizeof(artwork));
        graphical = 1;
        framebuffer_init();
    }
    int current = 0, paused = 1; /* Launch silently on song 01. */
    /* After each closed file, follow Left, Right or natural completion.
     * Finishing the last song ends the run without wrapping to the first. */
    while (current < TRACKS) {
        /* Clear the text console between automatic checks only. */
        if (silent) pspDebugScreenClear();
        REPORT("WMA 44.1 kHz   %d/%d   %s\n", current + 1, TRACKS, album[current].name);
        int action = try_file(0, &album[current], silent, paused);
        /* Keep a failure on this song. A clean Select exit needs no retry. */
        if (action == FAILED || action == EXIT_TEST) return action == EXIT_TEST;
        paused = 0; /* Subsequent tracks start playing after a skip or completion. */
        /* Left on track 01 restarts that song without indexing before the table. */
        if (action == PREVIOUS) current = current ? current - 1 : 0;
        /* NEXT follows either Right or a successfully decoded last packet. */
        else ++current;
    }
    /* After decoding, let the PC compare one excerpt with its own decode.
     * The listening run never writes samples to the PC or Memory Stick. */
    if (silent) {
        FILE *file = fopen("host0:/wma/check.pcm", "wb");
        /* A missing destination leaves no handle to close. */
        if (!file) return 0;
        size_t written = fwrite(clips[0], 1, sizeof(clips[0]), file);
        /* Close first so buffered writes can fail before we report success. */
        if (fclose(file) != 0 || written != sizeof(clips[0])) return 0;
    }
    /* All requested tracks closed successfully. */
    return 1;
}
```

</details>

### [`main`](../tests/psplink/wma_probe.c#L762)

Follow the three paths after the firmware check. Listening to the album needs no saved clips. Comparing a silent excerpt needs one, and replaying both tones needs two. A failed allocation leaves the driver closed. With no host0 test file, PPSSPP reaches cleanup before any allocation.

<details>
<summary>Read the full function</summary>

```c
int main(int argc, char **argv) {
    /* No argument retains the original two-tone listening test. */
    const char *mode = argc > 1 ? argv[1] : "";
    int songs = !strcmp(mode, "album") || !strcmp(mode, "album-silent");
    int silent = !strcmp(mode, "silent") || !strcmp(mode, "album-silent");
    int ready = 0; /* A startup failure leaves either test silent. */
    int hardware = 0; /* Only the PSPLink run can use the helper and meter. */
    int status = 0; /* Firmware return value for the stage printed on failure. */
    int loaded = 0; /* Set only if we own the base audio module. */
    /* Keep early setup failures visible until the graphics chip takes over. */
    pspDebugScreenInit();
    REPORT("PSPlayer  WMA Standard v2\n");
    /* WMA uses the audio codec directly. Avoid starting an unrelated
     * ATRAC or video session while the PSPLink shell is active. */
    REPORT("Loading base audio codec...\n");
    status = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC);
    /* A missing codec leaves no audio library for us to release. */
    if (status < 0) goto done;
    loaded = 1;
    SceIoStat info = {0}; /* Test the development drive before using its modules. */
    status = sceIoGetstat(songs ? "host0:/wma/album.txt" : "host0:/wma/44100.wma", &info);
    /* A missing input or a different firmware ends the test quietly. */
    if (status < 0 || sceKernelDevkitVersion() != 0x06060110) goto done;
    hardware = 1;
    status = psplayer_wma_boot_result();
    REPORT("Mode 3  %08x\n", status);
    /* A driver error ends the test before any decoder reservation. */
    if (status < 0) goto done;
    /* Keep the diagnostic excerpts out of the album listening path.
     * Allocate once from the existing heap, before opening a decoder.
     * A 96 KiB row is a multiple of 64, so both tones stay aligned. */
    if (!songs || silent) {
        size_t rows = songs ? 1 : 2;
        clips = memalign(64, rows * sizeof(*clips));
        /* Without the requested storage a later copy would have no
         * destination. Leave the speakers closed and report failure. */
        if (!clips) {
            REPORT("Cannot allocate test clips\n");
            goto done;
        }
    }
    /* Album mode handles its own controls while the file is open.
     * Return to the common cleanup even after a mid-song failure. */
    if (songs) {
        ready = test_album(silent);
        goto done;
    }
    REPORT("After   ");
    /* Each file opens and releases its own decoder reservation. Stop
     * on the first failure and keep both speakers silent in that case. */
    ready = workspace() && try_file(0, NULL, 0, 0) && try_file(1, NULL, 0, 0);
done:
    /* A listening run owns both framebuffers until the final file has
     * closed. Only return the display to the text console on failure. */
    if (graphical) {
        framebuffer_shutdown();
        /* A clean exit needs no debug screen between Classic and PSPLink. */
        if (!ready) {
            graphical = 0;
            pspDebugScreenInit();
        }
    }
    /* A zero loaded flag means setup stopped at the base audio library. */
    REPORT("\n%s   codec loaded %d   status %08x\n", ready ? "PASS" : "FAIL", loaded, status);
    /* The album takes longer to decode than the tones. Leave 45 seconds
     * for its result capture and the usual 15 seconds for the tones. */
    if (silent) sceKernelDelayThread(songs ? 45000000 : 15000000);
    /* Leave an album failure legible until Select. A successful album
     * exit has already handled controls and must never replay the tones. */
    else if (hardware && songs && !ready) listen_test(0);
    /* Only a hardware session with the helper has a real volume meter. */
    else if (hardware && !songs) listen_test(ready);
    /* Replay and the PC comparison have finished. free(NULL) is safe
     * after early failures and in the normal album listening run. */
    free(clips);
    /* Give back the base library only when this process loaded it. */
    if (loaded) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    sceKernelExitGame();
    /* Keep a meaningful result for launchers that return from ExitGame. */
    return ready ? 0 : 1;
}
```

</details>

### [`workspace`](../tests/psplink/wma_probe.c#L146)

Read both numbers on the display. Even with status zero, a value such as 0x80000003 cannot represent a plausible PSP allocation.

<details>
<summary>Read the full function</summary>

```c
static int workspace(void) {
    memset(codec, 0, sizeof(codec));
    codec[5] = 1; /* WMA setup flag used by LightMP3 before the size query. */
    int status = sceAudiocodecCheckNeedMem(codec, WMA);
    REPORT("query %08x  bytes %08lx\n", status, codec[4]);
    /* This upper bound also rejects a negative error stored as unsigned. */
    return status >= 0 && codec[4] && codec[4] <= 2 * 1024 * 1024;
}
```

</details>

### [`play_song`](../tests/psplink/wma_probe.c#L399)

Press Cross twice to hear the pause. The second press leaves the next packet unread until you resume. When the decoder fills row A with 2,048 pairs, the driver receives two addresses in A, 4,096 bytes apart. Both writes must succeed before the decoder switches to B. A failed second write goes straight to channel cleanup.

<details>
<summary>Read the full function</summary>

```c
static int play_song(const Track *track, int silent, int paused) {
    AudioOutput output = { .rate = rates[0] }; /* Lazy reservation at 44.1 kHz. */
    unsigned int limit = track->packets, pairs = 0, i = 0;
    unsigned int row = 0; /* Both rows are free when a new song opens. */
    /* For a PC comparison, save half a second beginning about four
     * seconds into track 01. Only the silent test keeps this excerpt.
     * Stereo pairs [180224, 204800) -> clips[0] pairs [0, 24576). */
    const unsigned int start = 88 * 2048;
    int result = NEXT; /* Reaching the measured end advances to the next song. */
    /* In the silent run, check the first transition and both complete
     * songs. On tracks 03 to 14 check 40 packets each, about 1.86 s.
     * All track pointers point into album, so their order is defined. */
    if (silent && track >= album + 2 && limit > 40) limit = 40;
    /* Seconds can never reach this sentinel. Force one initial frame,
     * then let a steady picture stay on the display without another swap. */
    unsigned int shown = ~0u;
    int previous_pause = -1, previous_volume = 0;
    /* Every decoded packet advances i, even during decoder startup when
     * it produces no sound. Pausing waits here without consuming a packet. */
    while (i < limit) {
        /* Only the listening run responds to the physical controls. */
        if (!silent) {
            SceCtrlData pad;
            /* Peek keeps the audio clock in charge. A failed read leaves
             * the last good state intact so a held key cannot trigger twice. */
            if (sceCtrlPeekBufferPositive(&pad, 1) > 0) {
                unsigned int pressed = pad.Buttons & ~last_buttons;
                last_buttons = pad.Buttons;
                /* Leave through channel cleanup. Select wins over a skip. */
                if (pressed & PSP_CTRL_SELECT) {
                    result = EXIT_TEST;
                    break;
                }
                /* Pass the direction back to the owner of the file list. */
                if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
                    result = pressed & PSP_CTRL_LEFT ? PREVIOUS : NEXT;
                    break;
                }
                /* A single press toggles pause even if Cross stays down. */
                if (pressed & PSP_CTRL_CROSS) paused = !paused;
            }
            unsigned int seconds = pairs / rates[0]; /* Whole seconds already submitted. */
            int volume = psplayer_system_volume();
            /* Redrawing every packet would wait for the LCD even when
             * nothing changed, leaving less time to prepare the sound. */
            if (seconds != shown || paused != previous_pause || volume != previous_volume) {
                draw_song(track, seconds, paused, volume);
                shown = seconds;
                previous_pause = paused;
                previous_volume = volume;
            }
            /* Without blocking sound writes, sleep 20 ms between key checks. */
            if (paused) {
                sceKernelDelayThread(20000);
                continue;
            }
        }
        int decoded = decode_packet(i, row);
        /* Accept the observed stop code only on the final expected read.
         * For track 01 that means i is 1,266 and limit is 1,267. A
         * genuine read error at packet 42 still stops the entire album. */
        if (decoded == -1 && i + 1 == track->packets) break;
        /* A negative result earlier in the file or a partial output block
         * cannot be passed to the speaker. Release the channel and stop. */
        if (decoded != 1 || codec[9] % (BLOCK * 4)) {
            result = FAILED;
            break;
        }
        unsigned int count = codec[9] / 4; /* Two 16-bit samples per pair. */
        /* Only the automatic run keeps a clip. Copy the overlap with
         * [start, start + PAIRS). If a packet starts 1,024 pairs early,
         * skip those pairs and put the rest at position zero in the clip.
         * Each pair advances two short values and takes four bytes. */
        if (silent && track == album && pairs + count > start && pairs < start + PAIRS) {
            unsigned int first = pairs < start ? start : pairs;
            unsigned int end = pairs + count < start + PAIRS ? pairs + count : start + PAIRS;
            memcpy(clips[0] + (first - start) * 2, pcm[row] + (first - pairs) * 2,
                   (end - first) * 4);
        }
        /* A successful call can delay its first output. Zero pairs need no write. */
        if (!silent && count) {
            /* Publish the filled bytes once before the hardware reads
             * them directly. 2,048 pairs occupy the first 8,192 bytes.
             * Each write advances 1,024 pairs or 2,048 short values. */
            sceKernelDcacheWritebackRange(pcm[row], codec[9]);
            for (unsigned int pos = 0; pos < count; pos += BLOCK) {
                /* A failed second write can leave the first half playing.
                 * Close the channel before either row can be reused. */
                if (audio_output_write(&output, pcm[row] + pos * 2, BLOCK) < 0) {
                    result = FAILED;
                    goto done;
                }
            }
        }
        /* Switch only after a packet produced sound. For example, after
         * playing A, an empty decode into B must retry B. Switching back
         * to A then could clear the music still playing. The silent run
         * follows the same sequence so its excerpt checks both rows. */
        if (count) row = 1 - row;
        pairs += count;
        ++i;
    }
    /* Track 01 produced 1,264 blocks of 2,048 pairs for 1,267 packets.
     * Allow two delayed outputs and the final parser stop. For automatic
     * checks, a larger shortfall or excess fails even if every read worked. */
    if (silent && (!pairs || pairs / 2048 + 3 < limit || pairs / 2048 > limit)) result = FAILED;
    /* A shortened first song must never send an unfinished clip to the PC. */
    if (silent && track == album && pairs < start + PAIRS) result = FAILED;
done:
    /* A busy channel makes it unsafe to start the following track. */
    if (audio_output_close(&output) < 0) result = FAILED;
    /* Keep the exact failing position visible for the operator. */
    if (result == FAILED || silent)
        REPORT("Packets %u/%u   stereo pairs %u\n", i, limit, pairs);
    /* The caller still owns the decoder reservation and input file. */
    return result;
}
```

</details>

### [`draw_song`](../tests/psplink/wma_probe.c#L318)

Press Cross on Kaizin. The picture retains its album and title while the action becomes Pause. At 30 seconds of a 59-second song, the progress bar fills 176 of 348 pixels. The pointer to the selected song also gives its place in the album. The last call passes `NULL` because the test has no menu to draw on top of the song. The player can supply a drawing function there when START opens a menu.

<details>
<summary>Read the full function</summary>

```c
static void draw_song(const Track *track, unsigned int seconds, int paused, int volume) {
    /* Round packet time to seconds. Half a second is 22,050 pairs.
     * The list caps counts at 99,999, so these products fit in 32 bits. */
    unsigned int total = (track->packets * 2048 + 22050) / rates[0];
    char text[72]; /* One formatted label at a time, copied into the draw list. */
    framebuffer_begin_frame();
    framebuffer_clear(0xffffffff);
    framebuffer_background(BACKGROUND_NOW_PLAYING_HEADER, 0, 0);
    framebuffer_background(BACKGROUND_NOW_PLAYING_BODY, 0, 31);
    framebuffer_background(BACKGROUND_NOW_PLAYING_FOOTER, 0, 250);
    /* Select colors after the header selects the player palette.
     * Keep Classic's cover and controls in their usual pixel rectangles.
     * [19,187) x [47,215) cover     [208,458) x [46,210) labels and keys
     * [66,414) x [231,239) time bar       [250,272) footer rows */
    unsigned int ink = theme_colors[COLOR_PLAYER_INK];
    unsigned int accent = theme_colors[COLOR_PLAYER_ACCENT];
    unsigned int gray = theme_colors[COLOR_PLAYER_MUTED];
    framebuffer_text(201, 11, "Now Playing", ink);
    framebuffer_draw_region(19, 47, &cover);
    framebuffer_icon(paused ? ICON_PAUSE : ICON_PLAY, 218, 50);
    framebuffer_text(234, 46, paused ? "Paused" : "Playing", accent);
    snprintf(text, sizeof(text), "%d of %d", (int)(track - album) + 1, TRACKS);
    framebuffer_text(458 - 7 * (int)strlen(text), 46, text, ink);
    /* Skip five prefix bytes and omit four extension bytes from the name.
     * The validated filename contains at least ten bytes including a title. */
    snprintf(text, sizeof(text), "%.*s", (int)strlen(track->name) - 9, track->name + 5);
    framebuffer_text(208, 72, text, ink);
    framebuffer_text(209, 72, text, ink);
    framebuffer_text(208, 95, "Eve", accent);
    framebuffer_text(208, 114, "Kaizin", gray);
    framebuffer_icon(ICON_LEFT, 218, 174);
    framebuffer_icon(ICON_PREVIOUS, 245, 174);
    framebuffer_icon(ICON_NEXT, 421, 174);
    framebuffer_icon(ICON_RIGHT, 448, 174);
    framebuffer_fill_rect(279, 159, 108, 30, accent);
    framebuffer_background(BACKGROUND_PLAYBACK_BUTTON, 279, 159);
    framebuffer_icon(ICON_CROSS, 311, 174);
    framebuffer_text(328, 170, paused ? "Play" : "Pause", theme_colors[COLOR_PLAYER_BUTTON]);
    framebuffer_text(208, 205, "WMA", gray);
    framebuffer_icon(ICON_RATE_44100, 248, 209);
    /* Mute and unavailable readings have no numerical bar. */
    if (volume < 0) framebuffer_text(390, 205, volume == PSP_VOLUME_MUTED ? "Muted" : "Vol ?", accent);
    /* Two pixels per step fill the 60-pixel meter at maximum volume. */
    else {
        framebuffer_text(364, 205, "Vol", gray);
        framebuffer_background(BACKGROUND_VOLUME_TRACK, 390, 206);
        framebuffer_fill_rect(390, 206, volume * 2, 5, accent);
        snprintf(text, sizeof(text), "%d", volume);
        framebuffer_text(456, 205, text, ink);
    }
    snprintf(text, sizeof(text), "%02u:%02u", seconds / 60, seconds % 60);
    framebuffer_text(19, 231, text, ink);
    snprintf(text, sizeof(text), "%02u:%02u", total / 60, total % 60);
    framebuffer_text(423, 231, text, gray);
    framebuffer_background(BACKGROUND_PROGRESS_TRACK, 65, 230);
    /* Keep the fill inside the border even if the total rounds down. */
    unsigned int width = seconds < total ? seconds * 348 / total : 348;
    framebuffer_fill_rect(66, 231, width, 8, accent);
    framebuffer_fill_rect(66, 231, width, 3, theme_colors[COLOR_PROGRESS_LIGHT]);
    framebuffer_text(19, 257, "WMA playback test", gray);
    framebuffer_icon(ICON_SELECT, 417, 261);
    framebuffer_text(439, 257, "Exit", gray);
    framebuffer_swap_buffers(NULL); /* The probe has no menu to draw over the song. */
}
```

</details>

### [`try_file`](../tests/psplink/wma_probe.c#L530)

One 128 kbit/s song needs 16,000 compressed bytes per second. That header check comes before acquiring decoder memory. An initialization failure after acquisition still reaches release.

<details>
<summary>Read the full function</summary>

```c
static int try_file(int index, const Track *track, int silent, int paused) {
    char path[128]; /* Fixed directory plus a name of at most 63 bytes and zero. */
    /* Only the small test list crosses USB when playing from the card. */
    if (track) snprintf(path, sizeof(path), "ms0:/PSP/MUSIC/Kaizin Formats/WMA 44100/%s", track->name);
    /* A tone on the PC takes its filename from the expected rate. */
    else snprintf(path, sizeof(path), "host0:/wma/%u.wma", rates[index]);
    input = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* A missing fixture has no handle to close. */
    if (input < 0) return 0;
    int ok = 0, reserved = 0; /* Track the result separately from memory ownership. */
    memset(parser, 0, sizeof(parser));
    memset(scratch, 0, sizeof(scratch));
    /* LightMP3's parser setup for the first audio stream. These two
     * firmware selectors are independent of the song's sample rate. */
    parser[0] = 1;
    parser[2] = 0x000cc003;
    int status = sceAsfCheckNeedMem(parser);
    /* The parser may write only inside the 32 KiB we have set aside. */
    if (status < 0 || !parser[8] || parser[8] > sizeof(scratch)) goto done;
    parser[9] = (unsigned long)scratch;
    status = sceAsfInitParser(parser, NULL, read_bytes, seek_bytes);
    /* Do not inspect unfinished header fields after a parser failure. */
    if (status < 0) goto done;
    /* The rate and byte rate occupy two 16-bit slots each. Copying the
     * bytes avoids treating the same storage as incompatible C types. */
    unsigned int rate, bytes;
    memcpy(&rate, scratch + 2, sizeof(rate));
    memcpy(&bytes, scratch + 4, sizeof(bytes));
    unsigned int block = scratch[6]; /* Compressed bytes per frame. */
    REPORT("%u Hz %u B/s block %u flags %x\n", rate, bytes, block, scratch[7]);
    /* Refuse other layouts or a packet too large for the input array. */
    if (scratch[0] != 2 || rate != rates[index] || bytes != 16000 || !block ||
        block > sizeof(packet) || !workspace()) goto done;
    status = sceAudiocodecGetEDRAM(codec, WMA);
    /* Release only a reservation we actually acquired. */
    if (status < 0) goto done;
    reserved = 1;
    /* Pack the two half-words in each PSP word. For example 0x00020161
     * means two channels in the upper half and WMA v2 in the lower. */
    codec[10] = (2u << 16) | 0x0161;
    codec[11] = rate;
    codec[12] = bytes;
    codec[13] = (16u << 16) | block;
    codec[14] = scratch[7];
    status = sceAudiocodecInit(codec, WMA);
    /* Even a rejected format can already own working memory. */
    if (status < 0) goto done;
    int start = 0; /* The parser seeks in milliseconds on stream one. */
    status = sceAsfSeekTime(parser, 1, &start);
    /* Collect only after the parser has located the first packet. */
    if (status >= 0) ok = track ? play_song(track, silent, paused) : collect_tone(index);
done:
    /* Release the codec before the next rate. A failed release invalidates
     * this run even if the tone itself happened to sound right. */
    if (reserved && sceAudiocodecReleaseEDRAM(codec) < 0) ok = 0;
    sceIoClose(input);
    REPORT("%s (%08x)\n", ok ? "PASS" : "FAIL", status);
    /* Only a successful close of the decoder allows another test file. */
    return ok;
}
```

</details>

### [`read_bytes`](../tests/psplink/wma_probe.c#L112)

The parser might ask for 512 bytes with only 40 remaining. Returning 40 keeps it from treating stale buffer contents as part of the file.

<details>
<summary>Read the full function</summary>

```c
static int read_bytes(void *owner, void *buffer, SceSize size) {
    (void)owner;
    /* The PSP advances the file cursor by the number actually read. */
    return sceIoRead(input, buffer, size);
}
```

</details>

### [`seek_bytes`](../tests/psplink/wma_probe.c#L130)

The parser chooses a position. Passing the signed distance to the PSP also permits a backward seek.

<details>
<summary>Read the full function</summary>

```c
static SceOff seek_bytes(void *owner, void *reserved, SceOff offset, int origin) {
    (void)owner;
    (void)reserved;
    /* Report the position reached so the parser can detect a failed seek. */
    return sceIoLseek(input, offset, origin);
}
```

</details>

### [`decode_packet`](../tests/psplink/wma_probe.c#L170)

Word 8 points to the row the caller chose. Word 9 starts at the capacity of one row, 16,384 bytes, and then reports the bytes the decoder wrote. A result of 8,192 bytes gives 2,048 pairs of left and right samples. A negative result stops either test before it can reuse stale audio.

<details>
<summary>Read the full function</summary>

```c
static int decode_packet(int i, unsigned int row) {
    unsigned long *frame = parser + 3338; /* Eight words inside the parser's own record. */
    frame[0] = (unsigned long)packet;
    int status = sceAsfGetFrameData(parser, 1, frame);
    /* Firmware 6.61 returned this code after 1,266 of 1,267 packets
     * on track 01. Only the caller knows whether that is near the end. */
    if ((unsigned int)status == 0x86400404u) return -1;
    /* Other parser errors always stop the test, even at the last packet. */
    if (status < 0) {
        REPORT("packet %d error %08x\n", i, status);
        return 0;
    }
    /* Clear only the free row. A decoder that writes nothing must not
     * fool the tone check by leaving the previous sound in memory.
     * Passing the size of both rows would let a write cross the boundary. */
    memset(pcm[row], 0, sizeof(pcm[row]));
    codec[6] = (unsigned long)packet;
    codec[8] = (unsigned long)pcm[row];
    codec[9] = sizeof(pcm[row]);
    /* Firmware frame fields 2,3,5,6,4 are passed in this exact order.
     * In particular the first-frame marker belongs in word 19. */
    codec[15] = frame[2];
    codec[16] = frame[3];
    codec[17] = frame[5];
    codec[18] = frame[6];
    codec[19] = frame[4];
    /* Record one frame description per file for comparing sample rates. */
    if (i == 0) REPORT("Frame %lu %lu %lu %lu %lu\n",
        codec[15], codec[16], codec[17], codec[18], codec[19]);
    status = sceAudiocodecDecode(codec, WMA);
    /* Word 9 now reports bytes. Each 16-bit stereo pair needs four.
     * Reject an overrun or a partial pair before copying anything. */
    if (status < 0 || codec[9] > sizeof(pcm[row]) || codec[9] % 4) {
        REPORT("decode %08x bytes %lu\n", status, codec[9]);
        return 0;
    }
    /* The caller now owns a temporary view of zero or more whole pairs. */
    return 1;
}
```

</details>

### [`collect_tone`](../tests/psplink/wma_probe.c#L221)

This test can reuse row A every time because each excerpt is copied into its own clip before playback begins. For 48,000 Hz, count 440 × 12,288 ÷ 48,000 ≈ 113 rising zero crossings in each channel. A buffer full of zeroes fails even if the decoder said it succeeded.

<details>
<summary>Read the full function</summary>

```c
static int collect_tone(int index) {
    unsigned int pairs = 0; /* First free left/right position in this clip. */
    /* Advance one compressed packet each pass, stopping at a full clip
     * or after 40 attempts, enough for the two-second test inputs. */
    for (int i = 0; i < 40 && pairs < PAIRS; ++i) {
        /* Tone playback starts later from a saved clip, so row zero is
         * free again after each copy. A missing packet fails this clip. */
        if (decode_packet(i, 0) != 1) return 0;
        unsigned int count = codec[9] / 4;
        /* The final packet may contain more sound than the clip needs. */
        if (count > PAIRS - pairs) count = PAIRS - pairs;
        memcpy(clips[index] + pairs * 2, pcm[0], count * 4);
        pairs += count;
    }
    /* A short buffer cannot be sent to the speaker as a full clip. */
    if (pairs != PAIRS) return 0;
    /* Count positive-going crossings in the second half to skip any initial
     * decoder delay. At 48 kHz, 12,288 pairs should span about 113 cycles. */
    int expected = (PAIRS / 2) * 440 / rates[index];
    /* Check left, then right. A silent channel must fail independently. */
    for (int channel = 0; channel < 2; ++channel) {
        int cycles = 0, peak = 0; /* Positive crossings and largest absolute sample. */
        /* Step by stereo pairs. Multiplying by two skips the other channel. */
        for (int i = PAIRS / 2; i < PAIRS; ++i) {
            int pos = 2 * i + channel;
            int value = clips[index][pos];
            /* Crossing zero once in this direction marks one new cycle. */
            if (value > 0 && clips[index][pos - 2] <= 0) ++cycles;
            int magnitude = value < 0 ? -value : value;
            /* Track the loudest sample to reject silence or excessive noise. */
            if (magnitude > peak) peak = magnitude;
        }
        REPORT("%c %d cycles peak %d  ", channel ? 'R' : 'L', cycles, peak);
        /* Allow rounding and a little codec noise around the expected count. */
        if (cycles < expected - 3 || cycles > expected + 3 || peak < 500 || peak > 6000) return 0;
    }
    /* Both channels have plausible amplitude and pitch. */
    return 1;
}
```

</details>

### [`show_volume`](../tests/psplink/wma_probe.c#L285)

Try mute and then unmute. The spaces after the number erase the last letters of the previous reading. This function only displays what the system reports.

<details>
<summary>Read the full function</summary>

```c
static void show_volume(void) {
    int volume = psplayer_system_volume();
    pspDebugScreenSetXY(0, 28);
    /* A negative value cannot be displayed as a volume step. */
    if (volume < 0) REPORT("Volume %-10s", volume == PSP_VOLUME_MUTED ? "Muted" : "?");
    /* Show both the current setting and its maximum for ordinary readings. */
    else REPORT("Volume %2d / 30   ", volume);
}
```

</details>

### [`listen_test`](../tests/psplink/wma_probe.c#L723)

Cross must go down after the test opens. Holding it through playback leaves its bit in the previous reading, so replay waits for a release and another press.

<details>
<summary>Read the full function</summary>

```c
static void listen_test(int ready) {
    REPORT("\n%s   SELECT exit\n", ready ? "X play both tones" : "No sound");
    unsigned int last = ~0u; /* Treat buttons already down at launch as old presses. */
    /* Match the player's standard digital controller sampling. A blocking
     * read waits for the next sample, avoiding gaps between repeated polls. */
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    /* Each pass consumes another sample until the listener presses Select. */
    for (;;) {
        show_volume();
        SceCtrlData pad;
        /* A failed read gives no new button information. Try next pass. */
        if (sceCtrlReadBufferPositive(&pad, 1) > 0) {
            unsigned int pressed = pad.Buttons & ~last; /* Down now, up last time. */
            last = pad.Buttons;
            /* Give exit priority over playback when both buttons arrive. */
            if (pressed & PSP_CTRL_SELECT) return;
            /* Keep unverified data silent. Stop replay after an output error. */
            if (ready && (pressed & PSP_CTRL_CROSS) && !play_clips()) {
                ready = 0;
                pspDebugScreenSetXY(0, 25);
                REPORT("Output failed. SELECT exits.");
            }
        }
    }
}
```

</details>

### [`play_clips`](../tests/psplink/wma_probe.c#L678)

Twenty-four blocks of 1,024 pairs give 24,576 stereo pairs. Play each excerpt at its own rate and return the channel between them.

<details>
<summary>Read the full function</summary>

```c
static int play_clips(void) {
    /* Play 44.1 kHz first, then 48 kHz. A fresh channel selects each clock. */
    for (int i = 0; i < 2; ++i) {
        AudioOutput output = { .rate = rates[i] }; /* No channel yet. */
        pspDebugScreenSetXY(0, 23);
        REPORT("Playing %u Hz     %d of 2 complete     ", rates[i], i);
        /* Make our copied samples visible in memory before audio output
         * reads them. Each clip is 24,576 pairs times four bytes. */
        sceKernelDcacheWritebackRange(clips[i], sizeof(clips[i]));
        /* Move forward one block per write until every pair has played.
         * Two 16-bit numbers make one pair, so double the array offset. */
        for (int pos = 0; pos < PAIRS; pos += BLOCK) {
            /* A failed reservation or write must leave no channel behind.
             * Record the exact rate and block that stopped the test. */
            if (audio_output_write(&output, clips[i] + pos * 2, BLOCK) < 0) {
                audio_output_close(&output);
                pspDebugScreenSetXY(0, 23);
                REPORT("Output failed at %u Hz, block %d    ", rates[i], pos / BLOCK);
                return 0;
            }
        }
        /* Wait for the last queued samples before changing clocks. */
        if (audio_output_close(&output) < 0) {
            pspDebugScreenSetXY(0, 23);
            REPORT("Channel busy after %u Hz             ", rates[i]);
            return 0;
        }
        /* A quarter-second gap makes the equal pitches easier to compare. */
        if (i == 0) sceKernelDelayThread(250000);
    }
    pspDebugScreenSetXY(0, 23);
    REPORT("2 of 2 complete    X to replay           ");
    /* Both channels have been relinquished. Cross may replay the clips. */
    return 1;
}
```

</details>
