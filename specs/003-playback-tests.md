# Checking playback in PPSSPP and on the PSP-3000

The [launcher](../scripts/ppsspp-test.sh) creates a private Memory Stick,
starts PPSSPP Headless and runs the [test client](../tests/ppsspp-navigation.mjs)
over a debugger connection isolated on loopback. The client reads memory
and sends button presses. Each run saves screenshots and a filtered log
under `tmp/ppsspp-tests/run.*/`. These local results are ignored by Git.

## Display timing

The launcher keeps PPSSPP's `Setting latched framebuffer` and
`sceGeListEnQueue` log lines. The [display reader](#displaystats) counts
actual buffer changes and GE lists separately. These messages were verified
on PPSSPP Headless 1.20.4 with software graphics. If the log format changes,
check the filter in the launcher and the parser together.

## One-song demo

Run `bash scripts/ppsspp-test.sh` against an existing build. If the EBOOT
has a sibling `demo/track.mp3`, the test uses that album. Otherwise it
stages the [piano recording and cover](../tests/fixtures/README.md).

| Evidence | Meaning |
| --- | --- |
| Automated checks | No matching output before Cross, a 44.1 kHz stereo decoder report, full gain on output calls, more than ten matching blocks and one channel release. |
| Full channel gain | PPSSPP logged 3,609 stereo blocks at `0x8000` (100% player gain). The [full-gain listening check](#full-gain-listening-check) covers the physical buttons. |
| Prior observation in `run.zXI282PW` | The run logged 3,609 blocks. A sampled block had a peak of 5,473 and different left and right samples in all 1,152 stereo frames. |
| Visual check | The saved frames showed the cover and title, playback in progress and completion at 01:34. The demo captures do not enforce reference hashes. |
| Still open | The test prints the peak, channel differences and block count without asserting their values. See the [hardware listening check](#psp-3000-listening-check) for the separate audio result. |

### [`checkDecoder`](../tests/ppsspp-navigation.mjs#L202)

The launcher retains decoder, output and worker events. Each playable
track initializes the MP3 pool, reserves one output channel and releases
it before the decoder handle and pool. Failed file opens still need worker
cleanup. Outside the exit test no UI action may wait for thread termination.
The folder test verifies that Resume, Skip and Stop each wake a sleeping
worker. The tests inspect PSP API calls and cannot measure Media Engine load.

<details>
<summary>Read the full function</summary>

```js
function checkDecoder(tracks) {
    // One channel per fixture track. Both initialization and cleanup must
    // succeed once per stream, including when the user skips or stops it.
    const text = log();
    const rates = Array(tracks).fill(44100);
    const channels = [...text.matchAll(/00000000=sceAudioSRCChReserve\(1152, (\d+), 2\)/g)];
    assert.deepEqual(channels.map(call => Number(call[1])), rates, 'Wrong output rate or channel count');
    const events = [...text.matchAll(/^D 0+=(sceMp3InitResource|sceMp3Init|sceAudioSRCChRelease|sceMp3ReleaseMp3Handle|sceMp3TermResource)\(/gm)];
    const order = ['sceMp3InitResource', 'sceMp3Init', 'sceAudioSRCChRelease',
                   'sceMp3ReleaseMp3Handle', 'sceMp3TermResource'];
    assert.deepEqual(events.map(call => call[1]), rates.flatMap(() => order),
                     'Expected channel release before decoder teardown');

    // The steady-state tests must never join from a UI action. Match
    // actual calls only, since imports are also listed before startup.
    if (process.argv[3] !== 'exit') assert.doesNotMatch(text, /=sceKernelWaitThreadEnd\(/);
    assert.doesNotMatch(text, /sceKernelDelayThread\(00004e20/i, 'Timed pause polling');
    const jobs = text.split(/(?=^D \d+=sceKernelCreateEventFlag\(psplayer_audio, )/m).slice(1);
    // The folder run tries the oversized ID3 twice and a short file once.
    assert.equal(jobs.length, tracks + (process.argv[3] === 'folders' ? 3 : 0));
    for (const job of jobs) checkWorker(job);
    checkFileWorker(text);
    // outputs() independently checks the gain on every submission.
    console.log('Native output blocks:', outputs().length, 'workers:', jobs.length);
}
```

</details>

### [`checkFileWorker`](../tests/ppsspp-navigation.mjs#L233)

The file event and thread IDs differ from the audio worker IDs. One
startup probe runs in the demo. The folder scenario includes the probe,
five scans and nine track requests. Circle at the music root keeps the
existing list. Each WORK must alternate with DONE.
The exit scenario checks that QUIT wakes the thread and its event is
deleted only after the thread.

<details>
<summary>Read the full function</summary>

```js
function checkFileWorker(text) {
    // Use the file event ID. The same bit values on audio flags carry
    // different meanings, including Stop and first output.
    const flags = [...text.matchAll(/(\d+)=sceKernelCreateEventFlag\(psplayer_files,/g)];
    const threads = [...text.matchAll(/(\d+)=sceKernelCreateThread\(psplayer_files,/g)];
    assert.equal(flags.length, 1, 'Expected one file event flag');
    assert.equal(threads.length, 1, 'Expected one file worker');
    const flag = flags[0][1];
    const signals = [...text.matchAll(/00000000=sceKernelSetEventFlag\((\d+), (\w+)\)/g)]
        .filter(call => call[1] === flag).map(call => parseInt(call[2], 16));
    // The demo probes one path. Folder tests also scan directories and
    // request tags. Each WORK must receive DONE before the next WORK.
    if (process.argv[3] === 'exit') {
        assert.equal(signals.pop(), 4, 'Missing file worker shutdown');
        const deleted = text.indexOf('0=sceKernelDeleteThread(' + threads[0][1] + ')');
        const freed = text.indexOf('00000000=sceKernelDeleteEventFlag(' + flag + ')');
        assert.ok(deleted >= 0 && freed > deleted && freed < text.indexOf('sceKernelExitGame('));
    }
    const jobs = process.argv[3] === 'folders' ? 15 : 1;
    assert.deepEqual(signals, Array(jobs).fill([1, 2]).flat(), 'File handoff out of order');
}
```

</details>

### [`checkWorker`](../tests/ppsspp-navigation.mjs#L260)

The launcher retains kernel transitions. Each audio event flag identifies
one worker lifetime. Only an explicit cancellation may leave the final
decoded block unsubmitted. All earlier blocks must keep their original
addresses and order.

<details>
<summary>Read the full function</summary>

```js
function checkWorker(job) {
    // Every worker sends exactly one terminal event after decoder teardown.
    // Bits 8 and 16 indicate natural completion and failure/cancellation.
    const flag = job.match(/^D (\d+)=sceKernelCreateEventFlag/)[1];
    const terminal = [...job.matchAll(/=sceKernelSetEventFlag\((\d+), 000000(?:08|10)\)/g)];
    assert.equal(terminal.length, 1, 'Expected one completion event');
    assert.equal(terminal[0][1], flag, 'Completion sent to another worker');
    const thread = job.match(/(\d+)=sceKernelCreateThread\(psplayer_audio,/);
    assert.ok(thread, 'Missing audio worker');
    const deleted = job.indexOf('0=sceKernelDeleteThread(' + thread[1] + ')');
    assert.ok(job.lastIndexOf('=sceMp3TermResource(') < terminal[0].index);
    assert.ok(deleted > terminal[0].index, 'Worker deleted before completion');
    assert.ok(job.indexOf('00000000=sceKernelDeleteEventFlag(' + flag + ')') > deleted,
              'Worker flag must outlive its thread');

    // Stop may arrive inside a decode call or while holding a paused
    // block. Only the final unsubmitted block of that job may be discarded.
    const decoded = [...job.matchAll(/4608=sceMp3Decode\(\w+, \w+\[([0-9a-f]+)\]\)/gi)];
    const submitted = [...job.matchAll(/00000480=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
    if (decoded.length !== submitted.length) {
        assert.ok(job.includes('=sceKernelSetEventFlag(' + flag + ', 00000002)'), 'Lost PCM without Stop');
        assert.equal(decoded.length, submitted.length + 1);
        assert.ok(decoded.at(-1).index > (submitted.at(-1)?.index ?? -1));
    }
    for (let i = 0; i < submitted.length; ++i) {
        assert.equal(submitted[i][1], decoded[i][1], 'PCM address changed at block ' + i);
        assert.ok(decoded[i].index < submitted[i].index, 'Submission preceded decode');
    }
}
```

</details>

### [`checkExit`](../tests/ppsspp-navigation.mjs#L294)

Run `bash scripts/ppsspp-test.sh --exit` to press START during active
output. Check that audio continues, then press SELECT. The test follows
the log through teardown because process exit
closes the debugger connection. It checks the channel, worker and flag
before the final return to the system.

<details>
<summary>Read the full function</summary>

```js
async function checkExit() {
    await capture('ready');
    await press('cross');
    assert.ok(outputs().length > 10 && !releases(), 'Expected active playback');
    // START is reserved for the menu. Playback must survive that press.
    const beforeStart = outputs().length;
    await press('start');
    assert.ok(outputs().length > beforeStart && !releases(), 'START interrupted playback');
    // SELECT ends the process. A button-up request would target a closed
    // debugger. Follow the local log instead of reading another screen.
    await request('input.buttons.send', { buttons: { select: true } });
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    const text = log();
    assert.match(text, /sceKernelExitGame\(/);
    const audio = text.match(/(\d+)=sceKernelCreateEventFlag\(psplayer_audio,/);
    assert.ok(audio && text.includes('=sceKernelSetEventFlag(' + audio[1] + ', 00000002)'));
    const cleanup = text.indexOf('=sceKernelDeleteEventFlag(');
    assert.ok(cleanup >= 0 && cleanup < text.indexOf('sceKernelExitGame('));
    checkDecoder(1);
    console.log('PASS: SELECT during playback released audio and exited');
}
```

</details>

### [`checkAlbum`](../tests/ppsspp-navigation.mjs#L322)

The client verifies silence at startup by counting logged calls, presses Cross and samples one output buffer. A channel release alone cannot establish audible sound or an exact duration.
The clock test counts full 1,152-frame stereo blocks at 44.1 kHz. The
presentation count must cover the whole seconds and the initial and final
screens. The upper bound also allows Loading, Playing and the two extra
device changes in the indicator preview. List and presentation counts
after Ready must advance together for this scene.

<details>
<summary>Read the full function</summary>

```js
async function checkAlbum() {
    await capture('ready');
    // The first device sample and initial screen share one presentation.
    const ready = displayStats();
    assert.equal(ready.frames, 1, 'Ready should draw exactly once');
    assert.equal(outputs().length, 0, 'Demo should wait for Cross');
    await press('cross');
    await capture('playing', null, 'progress');
    assert.match(log(), /channels=2, samplerate=44100Hz/);
    const calls = outputs();
    assert.ok(calls.length > 10, 'Expected stereo MP3 output');
    const address = parseInt(calls.at(-1)[1], 16);
    const reply = await request('memory.read', { address, size: 4608 });
    const pcm = Buffer.from(reply.base64, 'base64');
    let peak = 0, differences = 0;
    for (let i = 0; i < pcm.length; i += 4) {
        const left = pcm.readInt16LE(i), right = pcm.readInt16LE(i + 2);
        peak = Math.max(peak, Math.abs(left), Math.abs(right));
        if (left !== right) differences++;
    }
    console.log('PCM peak', peak, 'different stereo frames', differences);
    for (let i = 0; i < 150 && !releases(); ++i) await delay(100);
    await capture('finished');
    // Each full 1,152-frame block advances the clock at 44.1 kHz. Allow
    // Ready, Loading, Playing, Finished and two preview device changes.
    const blocks = outputs().length;
    const seconds = Math.floor(blocks * 1152 / 44100);
    const end = displayStats();
    // A frozen timer would pass an upper bound alone. Require the clock
    // updates plus at least the initial and final screens.
    assert.ok(end.frames >= seconds + 2 && end.frames <= seconds + 6,
              'Expected one presentation per visible playback update');
    assert.equal(end.lists - ready.lists, end.frames - ready.frames,
                 'Expected one GE list per playback presentation');
    console.log('Output blocks:', blocks);
    console.log('UI presentations:', end.frames, 'GE lists including startup:', end.lists);
    assert.equal(releases(), 1);
    // Natural completion must end with a native EOF before cleanup.
    assert.match(log(), /^D 0=sceMp3Decode\(/m);
    checkDecoder(1);
}
```

</details>

## PSP-3000 listening check

The standard `psplayer.prx` ran under PSPLink with the 44.1 kHz stereo
demo MP3 and a PNG copy of its cover in `host0:/demo/`. Both files were
served over USB. This leaves playback from the Memory Stick untested.

On the first run, the listener heard piano for about five seconds and
then silence. Three framebuffer captures showed Playing at 00:05 of
01:34. The first capture's 168 × 168 cover matched the PPSSPP PNG run
pixel for pixel. A capture alone cannot confirm what the LCD displayed.

Repeated `thinfo @psplayer_audio` samples showed an unchanged release
count of 543 and a wait on the same event. `evinfo` identified that
event as `SceMediaEngineRpcWait`. Later, `user_main` was waiting for
the audio worker. This locates the stall without establishing its cause.

After a PSPLink reset, the same player and files ran to completion. The
listener confirmed clear playback through 01:34, a stable cover on the
LCD, and pause and resume with Cross. The listener found the volume low.
PSPlayer supplied 75% of the output API's maximum volume on both runs.
The physical volume setting was not recorded.

No screenshot or diagnostic command was sent during the second playback.
Afterward the full Finished frame matched PPSSPP pixel for pixel. START
returned to PSPLink and `modinfo @psplayer` confirmed the module was gone.
The first screenshot coincided with the earlier stall. During a later
volume test, a capture intended for Ready instead caught Playing at
00:01. The clock stayed there and two thread samples showed the same
`SceMediaEngineRpcWait` with an unchanged release count of 229. The UI
kept responding to volume changes. These observations suggest a problem
with capturing during playback, but they do not establish the cause.
For audio checks, leave PSPLink idle from launch through Finished.
Use a separate run for Ready screenshots. Keep PPSSPP captures for
progress checks. See the [decoder retest](#decoder-retest-on-psp-3000).
After resetting the stalled volume test and leaving the debugger idle,
the listener confirmed playback resumed. The stall remains unresolved.

### Full-gain listening check

The standard PRX matched the executable inside the EBOOT byte for byte.
PPSSPP played the same 44.1 kHz piano MP3 and PNG album used on the
PSP-3000. The emulator log recorded all 3,609 blocks at full gain.

On the PSP, both physical volume buttons changed the sound, but the
listener still found the piano very quiet. This build had no in-player
system volume indicator. The song reached Finished at 01:34 and START
returned to PSPLink. PSPLink stayed idle during playback and confirmed
that PSPlayer had unloaded after exit.

FFmpeg measured the source MP3 at −18.0 LUFS integrated loudness and
−2.2 dB true peak relative to full scale. A change from 75% to 100%
linear gain is about 2.5 dB. These figures describe the file and the
gain change. The console's actual listening level remains unknown.
Compare this same MP3 in the native PSP player at the same system volume
and with the same speakers or headphones to isolate the source of the
low level.

### Decoder retest on PSP-3000

On the USB-input build, a physical Cross on Ready opened the piano
file. The screen stayed on Loading at 00:00. The file position on the
host was the file length, consistent with the seek during setup. Both
`sceAvcodec_wrapper` and `sceMp3_Library` were loaded. The worker's release
count stayed at 42 and its event was `SceMediaEngineRpcWait`. This
locates the wait inside the firmware path. The evidence does not identify
the exact SDK call or the cause of the stall.

We used three-second silent stereo MP3s at 128 kb/s to separate firmware
completion from listening quality. Each file used the same USB demo path.
On a fresh PSPLink session the 44.1 kHz file also stuck on Loading after
a Ready screenshot. The worker waited on the same event. We reset the
session again, skipped the Ready screenshot and sent Cross through the
USB test controller. We waited seven seconds before checking the result.

| Sample rate | PPSSPP | PSP-3000 without a Ready capture |
| --- | --- | --- |
| 44.1 kHz | 117 submissions and one channel release | Finished at 00:03 |
| 48 kHz | `SCE_MP3_ERROR_BAD_SAMPLE_RATE`, no output | Finished at 00:03 |

Both hardware workers exited. The files exercised time advancement,
output acceptance and EOF. They contain silence, so they cannot verify
audible quality. The successful runs also differed in launch timing and
firmware state. A screenshot alone has not been established as the cause.

On the next piano run the listener confirmed playback. The host closed
the MP3 and the PSP showed Finished at 01:34. That frame matched PPSSPP
pixel for pixel. START unloaded the player.
This USB-input build lacked the system volume import, so the listener
saw no volume bar. Use the [volume build](003-device-status.md#emulator-and-hardware-checks)
for physical listening tests that need the system level.

We loaded the same decoder in `psplayer-volume.prx` with the read-only
PSPLink volume module. The listener confirmed that the meter responded,
the piano played and START exited. Both modules were absent from the
final module list and the host bridge was closed.

### Listening after separating the controls

The [controls change](004-mvp-alignment.md#step-7-evidence) kept the
existing bindings. We repeated the [piano demo](../tests/fixtures/README.md)
with the original 44.1 kHz stereo MP3 and JPEG. Both PPSSPP indicator
runs submitted 3,609 blocks each. All six indicator checks passed.

On the PSP-3000, PSPLink served the same files from `host0:/demo/`.
The volume reader loaded before `psplayer-volume.prx`. We left the debugger
idle during playback. The listener reported normal sound and responsive
controls, confirmed Finished at 01:34 and exited with START. The player
and reader were absent from the module list afterwards. We closed the
bridge and removed the temporary demo from the launch directory.

The cover looked a little bigger to the listener. The visible square
remains 168 × 168 at (19, 47). In PPSSPP the Ready, Playing and Finished
cover pixels matched the earlier controls build exactly. We did not
capture the physical LCD during the listening run. Physical HOLD and
the individual volume steps were not separately confirmed on this run.

## Classic icon checks

The disposable [build test](../tests/check-build.py) compares Cross and
Play with the first slot of each sheet, replaces Play with a red BMP and
checks that the first sheet and a locally edited installation stay intact.
The [capture check](#capture) compares the physical margins with the
packed file before checking the visible pixels. The two margins can
contain different data even when two screenshots look identical.

PPSSPP passed the folder run, the six device status frames, the UTF-16
tag case, and playback and exit with a missing or truncated theme file.
The debugger timed out reading a late folder frame once. Repeating the
same run with unchanged images passed. The [hardware indicators](003-device-status.md)
in the preview use simulated values.

The user tried Classic on the PSP-3000, approved the appearance and
asked to keep it. They did not report separate results for HOLD or
headphones during this icon test.

## Folder artwork

Run [`bash tests/check-folder-art.sh`](../tests/check-folder-art.sh) after
building the EBOOT. The script stages the demo track in a temporary folder.
It runs the [one-song test](#checkalbum) for each case and samples pixel
(45, 75) inside the thumbnail in Ready, Playing and Finished. Solid colors
make the expected result independent of the crop. The sample avoids the
border and the placeholder text.

| Folder contents | Expected screen pixel after RGB565 conversion |
| --- | --- |
| Red JPEG and blue PNG | Red `FF0000` |
| Only a 512 × 512 blue PNG | Blue `0000FF` |
| Broken JPEG and a half-opaque red PNG | Pink `FF7D7B` |
| Broken JPEG and a grayscale PNG | Gray `848284` |
| Broken JPEG and a half-opaque black grayscale PNG | Gray `7B7D7B` |
| Broken JPEG and a 513 × 2 PNG | Placeholder `DFE4E8` |
| Both files broken | Placeholder `DFE4E8` |
| 240 × 168 indexed PNG with green side margins | Red left half and blue right half |
| Same indexed PNG using Adam7 interlacing | Identical centered square |
| Progressive 512 × 512 JPEG | Red `FF0000` |
| CMYK JPEG | Blue `0000FF` |
| JPEG missing its end marker beside an intact green PNG | Green `00FF00` |
| Baseline 1200 × 1200 JPEG with full color sampling | Red left half and blue right half |
| Same 1200 × 1200 JPEG with progressive encoding | Identical square |
| Only a tall 512 × 2049 cover.jpeg and a green PNG | Blue JPEG wins |
| Progressive 1600 × 1600 JPEG and green PNG | Green PNG wins |
| JPEG 4097 pixels wide and green PNG | Green PNG wins |

All 17 cases passed in PPSSPP. Run `bash tests/check-folder-art.sh --large-jpeg` for just the five new
cases. The two 1200-pixel JPEGs and both PNG crop tests compare every
pixel of the 168 × 168 region at Ready, Playing and Finished. Each run
checks the file names and contents of the temporary album before and
after playback, including any hidden files.
The [device measurements](004-mvp-alignment.md#step-6-evidence) cover
decoder allocations and time with the image bytes already in memory.

### Keeping a cover steady between songs

The listener saw the Eve artwork on the PSP-3000 and reported a brief
“PSPlayer” flash when changing songs within one album. The
[queue test](functions/app-state-test.md#main) reproduced the missing
cover address immediately after automatic advance. It now checks that
frame, a manual skip, reopening the folder and switching albums.
The on-device check is to open Now Playing and use Right and Left within
one album. The track number should change while the picture stays still.

On the first retest the listener confirmed the cover stayed steady and
noticed a second flash in the metadata. The queue test then reproduced
the temporary title reset. The updated test checks the labels, duration
and cover together while the reply is pending. It also checks that a
rejected request falls back to the correct filename. PPSSPP passed
folder playback and the UTF-16 tag tests after this change.

On the second PSP-3000 retest the listener confirmed the song changes
worked with both fixes in place. This check covered skipping within one
album. Opening a different folder still releases the previous picture
before the file thread can reuse its storage.

## Folder playback

Run `bash scripts/ppsspp-test.sh --folders` separately. FFmpeg generates
a stereo excerpt and two tones. The launcher also creates a truncated ID3
tag and a short invalid file. It copies the EBOOT into the test directory
so the optional demo cannot replace Browse during this run.

Run `bash scripts/ppsspp-test.sh --psp-music` for the same test under
`ms0:/PSP/MUSIC`. The first displayed frame must already show the list.
Circle at the root must stay there before, during and after playback.
Both layouts passed the direct launch and playback checks. PPSSPP's
debugger timed out reading a frame on the first PSP/MUSIC run. A repeat
with unchanged checks passed.

### [`checkFolders`](../tests/ppsspp-navigation.mjs#L370)

Count the displayed frames as well as checking their contents. Browse
should be the first frame and the album the second. An extra menu at
startup would fail even if the final list looked right. Circle at the root,
Up at the first row and a blocked skip must leave the picture alone.

Follow the cursor as it leaves the original album. Next and Previous must still use the original playback list until a different file is selected.

<details>
<summary>Read the full function</summary>

```js
async function checkFolders() {
    await capture('files', files);
    // This copy of the player started in an empty application folder.
    // By the first frame, it should have written exactly two lines and
    // left the C string's terminating zero out of the editable file.
    assert.equal(readFileSync(process.argv[2] + '/store/settings.ini', 'utf8'),
                 '[theme]\nactive=default\n');
    // Exactly one frame should have reached the LCD. Circle at the music
    // root and Up on its first row must both leave the list untouched.
    const root = displayStats();
    assert.equal(root.frames, 1);
    await press('start');
    await press('circle');
    await press('up');
    assert.deepEqual(displayStats(), root, 'Blocked navigation redrew Browse');
    await press('cross');
    await capture('album', albumView);
    const album = displayStats();
    assert.equal(album.frames, 2);
    assert.equal(album.lists, root.lists + 1);
    assert.notEqual(album.address, root.address);
    await press('cross');
    // A short stereo excerpt should play before the stereo tone.
    await capture('playing', null, true);
    const first = log().split('00000000=sceAudioSRCChRelease')[0];
    assert.match(first, /channels=2, samplerate=44100Hz/);
    const blocks = first.match(/00000480=sceAudioSRCOutputBlocking/g)?.length ?? 0;
    assert.ok(blocks >= 200 && blocks <= 215, 'Expected about 5.36 seconds of music');
    assert.equal(releases(), 1);
    await checkTone();
    await press('square');
    await capture('paused', null, true);
    const before = outputs().length;
    const paused = displayStats();
    await delay(150);
    assert.deepEqual(displayStats(), paused, 'Paused screen redrew while idle');
    assert.equal(outputs().length, before, 'Audio continued after pause');
    await press('square');
    await capture('resumed', null, true);
    assert.ok(outputs().length > before, 'Playback failed to resume');
    await press('circle');
    await capture('browsing', browsing, true);
    // Skip must wake a paused worker and start the next song.
    await press('square');
    await press('right');
    await capture('finished', finished, true);
    const last = displayStats();
    await press('right');
    await capture('boundary', finished, true);
    assert.deepEqual(displayStats(), last, 'Blocked skip requested another frame');
    assert.equal(releases(), 3, 'Next at the end should not wrap');
    await press('left');
    await capture('previous', browsing, true);
    await checkTone();
    // Stay at the music root during playback. The timer can advance,
    // but Circle must preserve the visible list and the playing album.
    await press('circle');
    await capture('returned', browsing, true);
    await press('down');
    await press('cross');
    // Solo ends in this new folder and the malformed tag fails.
    await capture('replaced', replaced, true);
    assert.equal(releases(), 5);
    await press('down');
    await press('cross');
    await capture('unsupported', unsupported);
    await press('down');
    await press('cross');
    await capture('invalid', invalid);
    await press('up');
    await press('up');
    await press('up');
    await press('cross');
    await press('down');
    await press('cross');
    await capture('recovered', null, true);
    await checkTone();
    // Stop must also wake a paused worker without starting a successor.
    await press('square');
    await press('triangle');
    await capture('stopped');
    await press('circle');
    // Stop keeps the queue for replay. The root now shows the L/R shortcut.
    await capture('parent', '66c77e4e88c8c2462bb1a6060fb9677204c726022b1e48bc4b86da84804f83ce');
    // No parent exists here. Keep the selection available for replay.
    const stoppedRoot = displayStats();
    await press('circle');
    assert.deepEqual(displayStats(), stoppedRoot, 'Circle left the music root');
    assert.equal(releases(), 6, 'Expected six clean output releases');
    // Resume, Skip and Stop each wake one actual sleeping pause.
    // Audio waits for RUN or STOP (mask 3). File waits use a separate flag.
    assert.equal(log().match(/sceKernelWaitEventFlag\(\d+, 00000003, .*: wait/g)?.length, 3);
    checkDecoder(6);
    console.log('PASS: Folder order, MP3 PCM, pause, resume, browse, skip, stop, finish, invalid file, direct Browse');
}
```

</details>

### [`checkTone`](../tests/ppsspp-navigation.mjs#L158)

At 44,100 samples per second a 1,152-frame buffer contains about 11.5 cycles of a 440 Hz tone. Counting upward zero crossings checks the left channel for that known signal.

<details>
<summary>Read the full function</summary>

```js
async function checkTone() {
    const calls = outputs();
    assert.ok(calls.length > 10, 'No sustained audio output');
    const address = parseInt(calls.at(-1)[1], 16);
    const reply = await request('memory.read', { address, size: 4608 });
    const pcm = Buffer.from(reply.base64, 'base64');
    const left = Array.from({length: 1152}, (_, i) => pcm.readInt16LE(4 * i));
    // 440 Hz at 44.1 kHz gives about 11.5 cycles in a 1152-frame buffer.
    const crossings = left.filter((v, i) => v > 0 && left[i-1] <= 0).length;
    assert.ok(Math.max(...left) > 1000 && crossings >= 10 && crossings <= 13,
              'Expected a non-silent 440 Hz tone in the PSP output buffer');
}
```

</details>

## Debugger and log helpers

### [`request`](../tests/ppsspp-navigation.mjs#L20)

Install the listener before sending the request. Ignore unrelated notifications and identify the request that timed out.

<details>
<summary>Read the full function</summary>

```js
async function request(event, fields = {}) {
    const messages = on(socket, 'message', { signal: AbortSignal.timeout(6500) });
    socket.send(JSON.stringify({ event, ...fields }));
    try {
        for await (const [message] of messages) {
            const reply = JSON.parse(message.data);
            if (reply.event === 'error') throw new Error(reply.message);
            if (reply.event === event) return reply;
        }
    } catch (error) {
        throw new Error('PPSSPP request failed for ' + event, { cause: error });
    }
}
```

</details>

### [`displayStats`](../tests/ppsspp-navigation.mjs#L49)

Read one log snapshot to keep the address and counts together. Skip a
partial last line. The first latched address is the black buffer chosen
by libGU during setup. Subtract that one choice when counting UI frames.
Keep all GE lists in the total, including initialization. Comparing count
differences after startup excludes that fixed cost.

<details>
<summary>Read the full function</summary>

```js
function displayStats() {
    // Ignore the unfinished last line while the log writer is appending.
    const text = log();
    const complete = text.slice(0, text.lastIndexOf('\n') + 1);
    const flips = [...complete.matchAll(/Setting latched framebuffer ([0-9a-f]+)/gi)];
    const address = flips.length ? parseInt(flips.at(-1)[1], 16) : 0;
    const lists = complete.match(/=sceGeListEnQueue\(/g)?.length ?? 0;
    return { address, frames: flips.length - 1, lists };
}
```

</details>

### [`capture`](../tests/ppsspp-navigation.mjs#L69)

Use the most recent display selection to read a single VRAM buffer. The
other can legitimately contain a different screen. Compare each hidden row
to the corresponding physical sheet before masking the margin. This catches
a clear that damages a key even if the current screen never draws that key.
Expect opaque black in the last 16 rows and throughout both margins on a
missing or short file. Compare two visible samples after masking the
changing clock or progress area. Save the original
unmasked crop. A missing display selection fails the check instead of
guessing which buffer is current.

<details>
<summary>Read the full function</summary>

```js
async function capture(name, expected, dynamic = false) {
    let previous;
    for (let attempt = 0; attempt < 10; attempt++) {
        await delay(55);
        const { address, frames } = displayStats();
        // Wait for the first UI frame and reject unexpected VRAM layouts.
        if (frames < 1) continue;
        assert.ok(address === 0x04000000 || address === 0x04000000 + size,
                  'Unexpected display buffer address');
        const reply = await request('memory.read', { address, size });
        const original = Buffer.from(reply.base64, 'base64');
        assert.equal(original.length, size);
        // Compare copies so neither clock mask alters the saved screenshot.
        const frame = Buffer.from(original);
        // Each margin row is 128 bytes. After row 255 the last 16
        // rows should still have the opaque black from initialization.
        const page = address === 0x04000000 ? 0 : 1;
        for (let y = 0; y < 272; y++) {
            const start = (y * 512 + 480) * 4;
            const offset = (page * 256 + y) * black.length;
            const row = atlas?.length === 65536 && y < 256
                ? atlas.subarray(offset, offset + black.length) : black;
            assert.ok(frame.subarray(start, start + black.length).equals(row),
                      `Unexpected VRAM margin in buffer ${page}, row ${y} on ${name}`);
            frame.fill(0, start, start + black.length);
        }
        if (dynamic === 'progress') {
            frame.fill(0, 226 * 512 * 4, 244 * 512 * 4);
        } else if (dynamic) {
            // Ignore the elapsed clock while selecting a stable browser frame.
            for (let y = 226; y < 234; y++) {
                frame.fill(255, (y * 512 + 416) * 4, (y * 512 + 475) * 4);
            }
        }
        if (!previous || !previous.equals(frame)) {
            previous = frame;
            continue;
        }
        // Compare the masked copy, then save the original unmasked pixels.
        const digest = createHash('sha256').update(frame).digest('hex');
        if (expected && digest !== expected && attempt < 9) continue;
        execFileSync('magick', ['-size', '512x272', '-depth', '8', 'rgba:-',
            '-crop', '480x272+0+0', '+repage', process.argv[2] + '/' + name + '.png'],
            { input: original });
        if (expected) assert.equal(digest, expected, 'Unexpected screen: ' + name);
        console.log(name,digest);
        return digest;
    }
    throw new Error('No stable displayed frame for ' + name + ' ' + JSON.stringify(displayStats()));
}
```

</details>

### [`press`](../tests/ppsspp-navigation.mjs#L126)

Send both edges of a button press. A finally block attempts release even when the delay is interrupted.

<details>
<summary>Read the full function</summary>

```js
async function press(button) {
    await request('input.buttons.send', { buttons: { [button]: true } });
    try {
        await delay(130);
    } finally {
        await request('input.buttons.send', { buttons: { [button]: false } });
    }
    await delay(150);
}
```

</details>

### [`log`](../tests/ppsspp-navigation.mjs#L137)

Read the current filtered log from the test directory passed on the command line.

<details>
<summary>Read the full function</summary>

```js
const log = () => readFileSync(process.argv[2] + '/ppsspp.log', 'utf8');
```

</details>

### [`outputs`](../tests/ppsspp-navigation.mjs#L143)

The first pass checks the gain argument of every logged submission in the
snapshot. A quieter block would otherwise disappear from the second pass,
which selects 1,152-frame blocks and extracts their buffer addresses.
The PSP's system volume cannot be inferred from those arguments.

<details>
<summary>Read the full function</summary>

```js
function outputs() {
    // Use one snapshot so the worker cannot append an unchecked call between
    // the volume assertion and the address lookup. Ignore incomplete lines.
    const text = log();
    for (const call of text.matchAll(/=sceAudioSRCOutputBlocking\(([0-9a-f]+),/gi)) {
        assert.equal(parseInt(call[1], 16), 0x8000, 'Expected full player gain');
    }
    // A full block has 0x480 stereo frames. Keep group 1 as the PCM address.
    return [...text.matchAll(/00000480=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
}
```

</details>

### [`releases`](../tests/ppsspp-navigation.mjs#L182)

Count successful channel releases. A failed call or SDK import line must not count as a completed release.

<details>
<summary>Read the full function</summary>

```js
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
```

</details>
