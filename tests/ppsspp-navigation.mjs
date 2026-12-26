// Check native playback in PPSSPP using a piano recording, generated tones and a broken file.
// Update the screen references when the browser layout changes.
import {existsSync, readFileSync} from 'node:fs';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { on, once } from 'node:events';
import { setTimeout as delay } from 'node:timers/promises';

const socket = new WebSocket('ws://127.0.0.1:28701/debugger', 'debugger.ppsspp.org');
await once(socket, 'open');

/**
 * Send one debugger command. Only one request may be outstanding because
 * replies are matched by event name. Ignore unrelated notifications.
 * @param {string} event PPSSPP debugger event name.
 * @param {object} fields Command arguments merged into the request.
 * @returns {Promise<object>} Matching reply, or a rejection on error or timeout.
 */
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

// One framebuffer has 272 rows of 512 two-byte RGB565 pixels.
const size = 512 * 272 * 2;
// The two physical buffers keep different icons when they swap roles.
// Compare those bytes separately so a screen has the same visual hash
// regardless of which buffer the emulator happened to present.
const atlasFile = process.argv[2] + '/themes/classic/icons.rgba4444';
const atlas = existsSync(atlasFile) ? readFileSync(atlasFile) : null;
const black = Buffer.alloc(32 * 2);

/**
 * Read PPSSPP's display selections and GE submissions from one log snapshot.
 * The initial display buffer is black. Subsequent latches present UI frames.
 * @returns {{address: number, frames: number, lists: number}} Last display
 *     address, UI presentation count and total lists including startup.
 */
function displayStats() {
    // Ignore the unfinished last line while the log writer is appending.
    const text = log();
    const complete = text.slice(0, text.lastIndexOf('\n') + 1);
    const flips = [...complete.matchAll(/Setting latched framebuffer ([0-9a-f]+)/gi)];
    const address = flips.length ? parseInt(flips.at(-1)[1], 16) : 0;
    const lists = complete.match(/=sceGeListEnQueue\(/g)?.length ?? 0;
    return { address, frames: flips.length - 1, lists };
}

/**
 * Read the buffer PPSSPP selected for display. The other buffer can contain
 * a complete older screen or an unfinished draw. Compare two displayed
 * samples before saving the visible area, leaving the emulated CPU running.
 * @param {string} name Screenshot basename relative to the test output folder.
 * @param {?string} expected Optional reference digest. Omit it for visual review.
 * @param {boolean|string} dynamic True masks the browser clock. The string
 *     "progress" masks the player's time and bar. The saved PNG is unmasked.
 * @returns {Promise<string>} Digest of the stable, optionally masked buffer.
 */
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
        // Each margin row is 64 bytes. After row 255 the last 16
        // rows should still have the opaque black from initialization.
        const page = address === 0x04000000 ? 0 : 1;
        for (let y = 0; y < 272; y++) {
            const start = (y * 512 + 480) * 2;
            const offset = (page * 256 + y) * black.length;
            const row = atlas?.length === 32768 && y < 256
                ? atlas.subarray(offset, offset + black.length) : black;
            assert.ok(frame.subarray(start, start + black.length).equals(row),
                      `Unexpected VRAM margin in buffer ${page}, row ${y} on ${name}`);
            frame.fill(0, start, start + black.length);
        }
        if (dynamic === 'progress') {
            frame.fill(0, 226 * 512 * 2, 244 * 512 * 2);
        } else if (dynamic) {
            // Ignore the elapsed clock while selecting a stable browser frame.
            for (let y = 226; y < 234; y++) {
                frame.fill(255, (y * 512 + 416) * 2, (y * 512 + 475) * 2);
            }
        }
        if (!previous || !previous.equals(frame)) {
            previous = frame;
            continue;
        }
        // Compare the masked copy, then save the original unmasked pixels.
        const digest = createHash('sha256').update(frame).digest('hex');
        if (expected && digest !== expected && attempt < 9) continue;
        // Convert only the visible pixels to RGB for inspection. The PSP
        // puts red in the low five bits. Repeat the high bits to fill
        // eight bits, so full red (31) becomes 255 instead of 248.
        const rgb = Buffer.alloc(480 * 272 * 3);
        let out = 0;
        for (let y = 0; y < 272; y++) {
            for (let x = 0; x < 480; x++) {
                const word = original.readUInt16LE((y * 512 + x) * 2);
                const r = word & 31, g = (word >> 5) & 63, b = word >> 11;
                rgb[out++] = (r << 3) | (r >> 2);
                rgb[out++] = (g << 2) | (g >> 4);
                rgb[out++] = (b << 3) | (b >> 2);
            }
        }
        execFileSync('magick', ['-size', '480x272', '-depth', '8', 'rgb:-',
            process.argv[2] + '/' + name + '.png'], { input: rgb });
        if (expected) assert.equal(digest, expected, 'Unexpected screen: ' + name);
        console.log(name,digest);
        return digest;
    }
    throw new Error('No stable displayed frame for ' + name + ' ' + JSON.stringify(displayStats()));
}


/**
 * Release the simulated button even if the wait after pressing fails.
 * @param {string} button PPSSPP button name such as "cross".
 * @returns {Promise<void>} Resolves after the gap before the next action.
 */
async function press(button) {
    await request('input.buttons.send', { buttons: { [button]: true } });
    try {
        await delay(130);
    } finally {
        await request('input.buttons.send', { buttons: { [button]: false } });
    }
    await delay(150);
}

/** @returns {string} Current emulator log, including output since the last read. */
const log = () => readFileSync(process.argv[2] + '/ppsspp.log', 'utf8');

/**
 * Check the gain on every logged submission, then select full PCM blocks.
 * @returns {RegExpMatchArray[]} Group 1 holds each emulated PCM address in hex.
 */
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

/**
 * Check one known-tone block using the left sample in each stereo pair.
 * @returns {Promise<void>} Rejects for missing output, low peaks or an unexpected crossing count.
 */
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

// The first frame must be Browse itself. Check the visible display
// buffer so a startup menu or a stale row also fails the comparison.
const albumView = '0e1621beda644c501f16bd5aff6769f232fcdd97cfd5cf37680c927a137a09ce';
const files = '4d1f8674015bbcde3413a512c1314582768bf3d0a610f09aa2f8cf60c116ff64';
const browsing = '4630d6561f0b52028456c880b33a630437ba031c3f75957fb499e36ac84f2639';
const finished = '7959bd8904e61d1f5cfad0e34032869749b28ce190d2e469635d03b996e3e762';
const replaced = '7571d15129b09acfda8e87e330930a3008ec998496f15129503b68c124611609';
const unsupported = '61bc20d8f3de62d65d92dbc459ccc57bf4c76432f8456a1b1f6cd7c4984a24f4';
const invalid = 'ea341369b18671d5ebcf8ec63263be5a8c17efa70364122e398525a849ade18e';

/** @returns {number} Successful audio channel releases so far, or zero before the first. */
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
try {
    await request('cpu.resume');
    await delay(350);
    if (process.argv[3] === 'demo') {
        await checkAlbum();
    } else if (process.argv[3] === 'exit') {
        await checkExit();
    } else {
        await checkFolders();
    }
} finally {
    socket.close();
}

/**
 * Verify native decoder ownership after the last worker has stopped.
 * @param {number} tracks Expected number of playable 44.1 kHz tracks.
 * @returns {void} Fails on a leaked decoder, early cleanup or PCM copy.
 */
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

/**
 * Check the independent file worker's bounded handoff and exit order.
 * @param {string} text Complete emulator trace after playback or exit.
 * @returns {void} Fails on overlapping work, lost results or leaked objects.
 */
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

/**
 * Check one worker's lifetime, including requests that fail before output.
 * @param {string} job Log from one audio flag creation to the next.
 * @returns {void} Fails on overlapping ownership or an unexpected PCM address.
 */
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

/**
 * Send SELECT during the piano demo and verify final release before exit.
 * @returns {Promise<void>} Resolves after the kernel logs application exit.
 */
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

/**
 * Default one-song demo. Check startup, stereo format, output calls and
 * release. Peak, channel differences, block count and pictures are recorded
 * for inspection. They are measurements without pass thresholds here.
 * @returns {Promise<void>} Resolves after the final capture and release check.
 */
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

/**
 * Exercise independent cursor and playback positions in the --folders run.
 * A capture without an expected hash only checks frame stability. The
 * release counter and PCM checks cover the transitions between songs.
 * @returns {Promise<void>} Rejects if a requested action or playback check fails.
 */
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
    await capture('parent', 'a69bdb193279bc9d3c90c511ec217270067a5cbae695b01ae5d339c1e813d25e');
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
