# Checking playback in PPSSPP and on the PSP-3000

The [launcher](../scripts/ppsspp-test.sh) creates a private Memory Stick,
starts PPSSPP Headless and runs the [test client](../tests/ppsspp-navigation.mjs)
over a debugger connection isolated on loopback. The client reads memory
and sends button presses. Each run saves screenshots and a filtered log
under `tmp/ppsspp-tests/run.*/`. These local results are ignored by Git.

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

### [`checkAlbum`](../tests/ppsspp-navigation.mjs#L161)

The client verifies silence at startup by counting logged calls, presses Cross and samples one output buffer. A channel release alone cannot establish audible sound or an exact duration.

<details>
<summary>Read the full function</summary>

```js
async function checkAlbum() {
    await capture('ready');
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
    console.log('Output blocks:', outputs().length);
    assert.equal(releases(), 1);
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
Avoid PSPLink screenshots while audio is running. Use Ready before Cross
or wait for Finished. Keep PPSSPP captures for progress checks.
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

All seven cases passed in PPSSPP. The normal demo JPEG also matched the
previous Ready capture pixel for pixel. These tests check the displayed
result and the audio API calls. They do not measure physical PSP memory
use or how long it takes to load a cover from a Memory Stick.

## Folder playback

Run `bash scripts/ppsspp-test.sh --folders` separately. FFmpeg generates
a stereo excerpt and two tones. The launcher also creates a truncated ID3
tag and a short invalid file. It copies the EBOOT into the test directory
so the optional demo cannot replace Home during this run.

The earlier run `run.vZ2K7qrR` produced the return-to-Home capture and
logged six releases. Some calls to `capture` supply no expected digest.
Those calls check stability and save a picture for visual review.
The automatically checked frames are the calls with an expected digest.

### [`checkFolders`](../tests/ppsspp-navigation.mjs#L191)

Follow the cursor as it leaves the original album. Next and Previous must still use the original playback list until a different file is selected.

<details>
<summary>Read the full function</summary>

```js
async function checkFolders() {
    const home = await capture('home');
    await press('cross');
    await capture('files', files);
    await press('cross');
    await capture('album');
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
    await delay(150);
    assert.equal(outputs().length, before, 'Audio continued after pause');
    await press('square');
    await capture('resumed', null, true);
    assert.ok(outputs().length > before, 'Playback failed to resume');
    await press('circle');
    await capture('browsing', browsing, true);
    await press('right');
    await capture('finished', finished, true);
    await press('right');
    await capture('boundary', finished, true);
    assert.equal(releases(), 3, 'Next at the end should not wrap');
    await press('left');
    await capture('previous', browsing, true);
    await checkTone();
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
    await press('triangle');
    await capture('stopped');
    await press('circle');
    await capture('parent', files);
    await press('circle');
    await capture('back', home);
    assert.equal(releases(), 6, 'Expected six clean output releases');
    console.log('PASS: Folder order, MP3 PCM, pause, resume, browse, skip, stop, finish, invalid file, Home');
}
```

</details>

### [`checkTone`](../tests/ppsspp-navigation.mjs#L121)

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

### [`capture`](../tests/ppsspp-navigation.mjs#L46)

Read both buffers twice or more. Compare stable copies while masking changing time or progress pixels. Save the unmasked pixels, cropped from the 512-pixel stride to the visible width of 480.

<details>
<summary>Read the full function</summary>

```js
async function capture(name, expected, dynamic = false) {
    let previous = [];
    for (let attempt = 0; attempt < 10; attempt++) {
        await delay(55);
        const reply = await request('memory.read', { address: 0x04000000, size: size * 2 });
        const original = Buffer.from(reply.base64, 'base64');
        const pixels = Buffer.from(original);
        assert.equal(pixels.length, size * 2);
        if (dynamic === 'progress') {
            for (const start of [0, size]) {
                pixels.fill(0, start + 226 * 512 * 4, start + 244 * 512 * 4);
            }
        } else if (dynamic) {
            // Ignore the elapsed clock while selecting a stable frame.
            for (const start of [0, size]) {
                for (let y = 226; y < 234; y++) {
                    pixels.fill(255, start + (y * 512 + 416) * 4, start + (y * 512 + 475) * 4);
                }
            }
        }
        const frames = [pixels.subarray(0, size), pixels.subarray(size)];
        for (const frame of frames) {
            if (!previous.some(old => old.equals(frame))) continue;
            const digest = createHash('sha256').update(frame).digest('hex');
            if (expected && digest !== expected && attempt < 9) continue;
            execFileSync('magick', ['-size', '512x272', '-depth', '8', 'rgba:-',
                '-crop', '480x272+0+0', '+repage', process.argv[2] + '/' + name + '.png'],
                { input: original.subarray(frames.indexOf(frame) * size, (frames.indexOf(frame) + 1) * size) });
            if (expected) assert.equal(digest, expected, 'Unexpected screen: ' + name);
            console.log(name,digest);
            return digest;
        }
        previous = frames;
    }
    throw new Error('No stable frame for ' + name);
}
```

</details>

### [`press`](../tests/ppsspp-navigation.mjs#L89)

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

### [`log`](../tests/ppsspp-navigation.mjs#L100)

Read the current filtered log from the test directory passed on the command line.

<details>
<summary>Read the full function</summary>

```js
const log = () => readFileSync(process.argv[2] + '/ppsspp.log', 'utf8');
```

</details>

### [`outputs`](../tests/ppsspp-navigation.mjs#L106)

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

### [`releases`](../tests/ppsspp-navigation.mjs#L142)

Count successful channel releases. A failed call or SDK import line must not count as a completed release.

<details>
<summary>Read the full function</summary>

```js
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
```

</details>
