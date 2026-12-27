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
const theme = process.argv[2] + '/themes/classic/';
const sheets = [];
for (const file of ['buttons.rgba4444', 'symbols.rgba4444']) {
    sheets.push(existsSync(theme + file) ? readFileSync(theme + file) : null);
}
const black = Buffer.alloc(32 * 2);
// Background A follows both physical framebuffers. B begins 256
// texture rows later. Each row has 512 pixels of two bytes each.
const pageA = 0x04000000 + 2 * size;
const pageB = pageA + 256 * 1024;
const browseFiles = [['browse_a.rgb565', pageA, 152]];
const playerFiles = [['now_playing_a.rgb565', pageA, 256], ['now_playing_b.rgb565', pageB, 61]];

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
            const offset = y * black.length;
            const row = sheets[page]?.length === 16384 && y < 256
                ? sheets[page].subarray(offset, offset + black.length) : black;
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
        // Compare the actual uploaded rows on first use and after every
        // switch in the dedicated tab test. Unused rows retain old bytes.
        if (['files', 'ready', 'playerTab', 'browseTab'].includes(name)) {
            const browsing = name === 'files' || name === 'browseTab';
            const pages = browsing ? browseFiles : playerFiles;
            const images = [];
            for (const [filename, address, rows] of pages) {
                const path = theme + filename;
                const data = existsSync(path) ? readFileSync(path) : null;
                if (data?.length !== rows * 1024) break;
                images.push({address, data});
            }
            // A damaged tab deliberately uses fills. Compare the full set
            // only when every file is valid, just as the renderer does.
            if (images.length === pages.length) {
                for (const {address, data} of images) {
                    const part = await request('memory.read', {address, size: data.length});
                    assert.ok(Buffer.from(part.base64, 'base64').equals(data),
                              'Unexpected background contents at ' + address.toString(16));
                }
                // The highlight and header both start at row zero of
                // their respective pages. On return the tone is in slot 1.
                const strip = images.at(-1).data;
                const y = browsing ? (name === 'browseTab' ? 71 : 51) : 0;
                for (let row = 0; row < (browsing ? 20 : 31); row++) {
                    assert.equal(original.readUInt16LE((y + row) * 1024),
                                 strip.readUInt16LE(row * 1024),
                                 'Wrong background pixel on LCD row ' + (y + row));
                }
            }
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
const albumView = '900752215784963a545cd1289a5449874d0ef6e58698de9ef1280c3e3b9973e2';
const files = '3f571e347311be7f2cf30d286ad4b446f16989b5d803939476d4e9b820d34d3d';
const browsing = 'e07c2dd1d8fa9aed2b7d904f1d8391a2f0f7e64a5fa9250ffcfc1dc90109cef3';
const finished = '6d684ff678b9277c0181e8e968a70e44cae9e6d6fb9fd7d021d099ece79b5005';
const replaced = '46964df4f06ecfdf276daeeb792cb71c38ffedbb808a91863e21e86691503830';
const unsupported = '28c478f3a20f14658bbc87aecf47c2ac5ea1b1af307c2e0f4c34abe0b7522b56';
const invalid = '38bce8f4cfc557eefc4d723c1bf6d4b9738be90b7b3bb8a2baabe989bf8ba873';

/** @returns {number} Successful audio channel releases so far, or zero before the first. */
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
try {
    await request('cpu.resume');
    await delay(350);
    if (process.argv[3] === 'demo') {
        await checkAlbum();
    } else if (process.argv[3] === 'atrac') {
        await capture('atracRows', null);
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/at[13]\.prx/);
        // Each container has one of each generation, with identical packets.
        for (const [index, pairs] of [1024, 2048, 1024, 2048, 512, 512].entries()) {
            const start = log().length;
            await press('cross');
            await press('rtrigger');
            await capture('atrac' + index, null, 'progress');
            const part = log().slice(start);
            const calls = [...part.matchAll(/([0-9a-f]+)=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(calls.length > 10, 'Expected speaker blocks on row ' + (index + 1));
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(' + pairs + ', 44100, 2)'));
            assert.equal(new Set(calls.map(call => call[2])).size, 2);
            const address = parseInt(calls.at(-1)[2], 16);
            const data = await request('memory.read', {address, size: pairs * 4});
            const pcm = Buffer.from(data.base64, 'base64');
            const left = Array.from({length: pairs}, (_, i) => pcm.readInt16LE(i * 4));
            const cycles = left.filter((v, i) => v > 0 && left[i - 1] <= 0).length;
            // The mono MiniDisc must feed exactly the same samples to both ears.
            if (index === 5) assert.ok(left.every((v, i) => v === pcm.readInt16LE(i * 4 + 2)));
            console.log('ATRAC row', index + 1, 'blocks', calls.length, 'peak', Math.max(...left), 'cycles', cycles);
            assert.ok(Math.abs(cycles - 440 * pairs / 44100) < 1.3 && Math.max(...left) > 1000);
            await press('square');
            await press('ltrigger');
            await press('down');
        }
        // A partial final packet is an error. Only a new press starts MP3.
        const before = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(before), /sceAudioSRCOutputBlocking|PSPlayerAT3/);
        await press('down');
        await press('cross');
        assert.match(log().slice(before), /sceAudioSRCChReserve\(1152, 44100, 2\)/);
        await press('square');
        console.log('PASS MiniDisc mono and stereo, ATRAC3 and ATRAC3plus in OMA and RIFF, bad tail and MP3 recovery');
    } else if (['aac', 'adts'].includes(process.argv[3])) {
        const standalone = process.argv[3] === 'adts';
        await capture('aacRows', 'cb018f0e3cbe9f362a90339d4c4d68b5b263f1fdfacc5552138f9e1d0566377b');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/aac\.prx/);
        for (const hz of [44100, 48000]) {
            const start = log().length;
            await press('cross');
            await press('rtrigger');
            await capture('aac' + hz, hz === 44100
                ? 'd97e707b630f899f75239c2bcca30bde76c34ccbd7cd8f5a600f14a97c21d049'
                : standalone ? '4477f22efe68a832d2de377fea5e137a933f833dd900c095ba6156a222a3884c'
                    : '88d8a69a3e082c483878b44d2a9821dd12fd04c7b22ce267c28b703a2313414b', 'progress');
            const part = log().slice(start);
            const calls = [...part.matchAll(/([0-9a-f]+)=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(calls.length > 10, 'Expected AAC output at ' + hz);
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(1024, ' + hz + ', 2)'));
            const banks = new Set(calls.map(call => call[2]));
            assert.equal(banks.size, 2, 'Both speaker banks must be used');
            const address = parseInt(calls.at(-1)[2], 16);
            const data = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(data.base64, 'base64');
            const left = Array.from({length: 1024}, (_, i) => pcm.readInt16LE(i * 4));
            const cycles = left.filter((v, i) => v > 0 && left[i - 1] <= 0).length;
            console.log('AAC', hz, 'blocks', calls.length, 'peak', Math.max(...left), 'cycles', cycles);
            assert.ok(Math.abs(cycles - 440 * 1024 / hz) < 1.2 && Math.max(...left) > 1000);
            await press('square');
            await press('ltrigger');
            await press('down');
        }
        // Unsupported M4A must never skip to the recovery MP3 by itself.
        const before = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(before), /sceAudioSRCOutputBlocking|PSPlayerAAC/);
        await press('down');
        await press('cross');
        assert.match(log().slice(before), /sceAudioSRCChReserve\(1152, 44100, 2\)/);
        await press('square');
        console.log('PASS stereo AAC, lossless rejection and recovery to MP3');
    } else if (process.argv[3] === 'wma') {
        // Browsing reads the two real headers without starting the decoder.
        await capture('wmaRows', 'f9370a8b57a6ba21f75955dcafd8d0eaa164791832f48d25753d27cbed42e918');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/wma\.prx/);
        // A missing native service must leave each selected song in place.
        for (const rate of [44100, 48000]) {
            await press('cross');
            await press('rtrigger');
            await capture('wma' + rate, rate === 44100
                ? 'f17ea95246f74b1aed8652134545d0978d20dcec9d1ecc543f2c5faeaf3856d8'
                : 'd630590a89cd319739d84f504bdf34c016352b386173218b670db8dc2b8a429c');
            assert.doesNotMatch(log(), /=sceAudioSRCOutputBlocking/);
            await press('ltrigger');
            await press('down');
        }
        // Only the explicit third selection can start the recovery MP3.
        await press('cross');
        assert.match(log(), /=sceAudioSRCOutputBlocking/);
        await press('square');
        console.log('PASS WMA rows, missing decoder, MP3 recovery');
    } else if (['formats', 'missing-flac'].includes(process.argv[3])) {
        await checkFormats();
    } else if (process.argv[3] === 'exit') {
        await checkExit();
    } else if (process.argv[3] === 'resume') {
        await checkResume();
    } else if (process.argv[3] === 'tabs') {
        await checkTabs();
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
 * Check both directions of a tab change during the long tone. Use a
 * marker in the invisible padding of a row to detect redundant copies.
 * @returns {Promise<void>} Rejects on stale artwork or a repeated upload.
 */
async function checkTabs() {
    const playerView = '83c45a0bf317a22049f7ebce06f53701c1ba8ce3924d45348526cd30d1a5fe7d';
    const playingList = 'e20dc4cd64b462bb6c6b10db40a39a30e1efd918fef0ba9ec9baf2ee87e011e7';
    await capture('files', files);
    // L/R must work before a selection. No playback action can invent
    // a song, change the empty screen or start an audio worker.
    await press('rtrigger');
    await capture('empty', '79d26d4269ceae63dc01488ec801d0db3f0d189f215771faace1f0e26b40c677');
    const empty = displayStats();
    for (const button of ['cross', 'right', 'left', 'square']) await press(button);
    assert.deepEqual(displayStats(), empty);
    assert.equal(outputs().length, 0);
    await press('ltrigger');
    await capture('listAgain', files);
    // The first row has 480 visible pixels. The next four bytes are
    // padding inside the emulator's texture, clear in every packed file.
    const marker = 0x12345678;
    const padding = pageA + 480 * 2;
    await request('memory.write_u32', {address: padding, value: marker});
    await press('cross');
    // The first note and MP3 badge are selected. browseTab below
    // moves both variants to row two while the album stays the same.
    await capture('album', albumView);
    assert.equal((await request('memory.read_u32', {address: padding})).value, marker,
                 'Opening a folder uploaded Browse again');
    await press('down');
    await press('cross');
    await checkTone();
    // The new A file must replace the marker. B holds the header.
    await press('rtrigger');
    await capture('playerTab', playerView, 'progress');
    for (const address of [padding, pageB + 960]) {
        await request('memory.write_u32', {address, value: marker});
    }
    await press('cross');
    const paused = outputs().length;
    await capture('pausedTab');
    assert.equal(outputs().length, paused, 'Player did not pause');
    for (const address of [padding, pageB + 960]) {
        assert.equal((await request('memory.read_u32', {address})).value, marker,
                     'Pausing uploaded the same player backgrounds again');
    }
    await press('cross');
    await press('ltrigger');
    await capture('browseTab', playingList, true);
    assert.equal((await request('memory.read_u32', {address: pageB + 960})).value, marker,
                 'Browse modified unused page B');
    // Cross on the same Browse row must keep the decoder open.
    // Count output calls across a pause and check they resume in place.
    await press('cross');
    const browsePaused = outputs().length;
    await capture('browsePaused', '63171ebb09bdeca1526825e2f927a530c207aa0875e944179dc6d02d17c65860', true);
    assert.equal(outputs().length, browsePaused);
    await press('cross');
    assert.ok(outputs().length > browsePaused && !releases(), 'Browse restarted the song');
    await press('rtrigger');
    await capture('playerTab', playerView, 'progress');
    await checkTone();
    assert.ok(outputs().length > paused && releases() === 0, 'Audio stopped across tabs');
    // Stop keeps the last song. Move the Browse cursor to another
    // song without playing it and check that the player stays identical.
    await press('square');
    const stopped = await capture('stoppedTab', 'ba141663dbec2f5ce069cc0d7753279ab1d23ce74d8250232374332e6983172f');
    await press('circle');
    await press('down');
    await press('rtrigger');
    await capture('lastSong', stopped);
    // No first-run bookmark exists during playback, navigation or Stop.
    const save = process.argv[2] + '/store/session.bin';
    assert.ok(!existsSync(save));
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(releases(), 1);
    assert.equal(readFileSync(save, 'utf8'), 'PS1P\0\0\0\0ms0:/MUSIC/Album/Test tone.mp3\0');
    console.log('PASS: Both VRAM pages replaced on demand, no copies on folder open or pause');
}

/**
 * Start with a five-minute bookmark. Compare the silent tab and the new
 * Browse row, then verify the actual sound after Cross and save on exit.
 * @returns {Promise<void>} Resolves after verifying the updated bookmark.
 */
async function checkResume() {
    const save = process.argv[2] + '/store/session.bin';
    const before = readFileSync(save);
    await capture('restored', 'ed90c3528060218256133286f39ccb45e52a2e8fa0bebe210833bb9b4080cc47');
    await press('ltrigger');
    await capture('restoredRows', 'c9958499adea1ba6d7001e96aad566c1f2d41849c9d0675070a8f772783ac2e3');
    assert.doesNotMatch(log(), /=sceMp3InitResource\(/);
    assert.equal(outputs().length, 0);
    // Cross on the restored Browse row must resume the same song.
    await press('cross');
    for (let i = 0; i < 80 && outputs().length < 20; ++i) await delay(50);
    await checkTone();
    await press('square');
    await capture('pausedRows', '87c8aed6efc55c7cdc84099da2ce957cca3e0e78589f9a0ff8e6173db6378431', true);
    assert.deepEqual(readFileSync(save), before);
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    const after = readFileSync(save);
    assert.equal(after.toString('ascii', 0, 4), 'PS1B');
    assert.deepEqual(after.subarray(8), before.subarray(8));
    const played = Math.floor(outputs().length * 1152 / 44100);
    assert.ok(Math.abs(after.readUInt32LE(4) - 300 - played) <= 1);
    console.log('PASS: Silent restore, current row, resumed PCM and exit-only bookmark');
}

/**
 * Select all six rows and check the actual output block at each rate.
 * A title alone would still pass if the reader produced silence or played
 * a 48 kHz recording at 44.1 kHz. The album override uses real music,
 * so only the generated test tones have a known pitch.
 * @returns {Promise<void>} Rejects on bad samples, speed or atlas contents.
 */
async function checkFormats() {
    await capture('formatRows', 'fca64e76db5598664a5324fbb2db64956020a6c137128f6c5eab05e12c395f6a');
    // Merely reading both FLAC headers must leave the decoder on disk.
    const missing = process.argv[3] === 'missing-flac';
    assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/flac\.prx/);
    let played = 0;
    for (const codec of ['flac', 'wav', 'mp3']) {
        for (const hz of [44100, 48000]) {
            const start = log().length;
            await press('cross');
            const part = log().slice(start);
            // SRC logs its rate in decimal. MP3 blocks have 1152 pairs,
            // while WAV and FLAC each supply 1024 interleaved pairs.
            const pairs = codec === 'mp3' ? 1152 : 1024;
            const calls = [...part.matchAll(/([0-9a-f]+)=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            // Missing code must fail just this row. A silent automatic
            // skip would accidentally play the WAV further down the list.
            if (missing && codec === 'flac') {
                assert.match(part, /sceKernelLoadModule\(.*codecs\/flac\.prx/);
                assert.equal(calls.length, 0);
                await capture('missingFlac' + hz);
                await press('down');
                continue;
            }
            // One start for two FLAC songs. The first WAV takes over
            // only after the PSP has stopped and unloaded that same ID.
            if (!missing && codec === 'wav' && hz === 44100) {
                const starts = [...log().matchAll(/sceKernelStartModule\(([0-9a-f]+),.*PSPlayerFLAC/gi)];
                assert.equal(starts.length, 1);
                const id = starts[0][1];
                const stop = part.indexOf('sceKernelStopModule(' + id);
                const unload = part.indexOf('sceKernelUnloadModule(' + id + ')');
                assert.ok(stop >= 0 && unload > stop && part.indexOf('sceAudioSRCChReserve(') > unload);
            }
            // This PPSSPP version rejects 48 kHz MP3 in the firmware
            // call. Only that specific failure counts as a known limitation.
            if (!calls.length && codec === 'mp3' && hz === 48000 &&
                part.includes('samplerate=48000Hz, bitrate=320kbps') &&
                part.includes('SCE_MP3_ERROR_BAD_SAMPLE_RATE=sceMp3Init')) {
                await capture('mp348000Rejected');
                console.log('UNSUPPORTED in this emulator: native 48 kHz MP3');
                continue;
            }
            assert.ok(calls.length > 10, 'No sustained output for ' + codec + hz);
            assert.equal(parseInt(calls.at(-1)[1], 16), pairs);
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(' + pairs + ', ' + hz + ', 2)'),
                      'Expected a stereo reservation for ' + codec + hz);
            const address = parseInt(calls.at(-1)[2], 16);
            const data = await request('memory.read', {address, size: pairs * 4});
            const pcm = Buffer.from(data.base64, 'base64');
            const left = Array.from({length: pairs}, (_, i) => pcm.readInt16LE(i * 4));
            const cycles = left.filter((v, i) => v > 0 && left[i - 1] <= 0).length;
            if (!process.env.PSPLAYER_FORMATS) {
                assert.ok(Math.abs(cycles - 440 * pairs / hz) < 1.2 && Math.max(...left) > 1000);
            }
            await press('square');
            await press('rtrigger');
            await capture(codec + hz, null, 'progress');
            const atlas = await request('memory.read', {address: pageB + 64 * 1024, size: 8192});
            assert.ok(Buffer.from(atlas.base64, 'base64').equals(readFileSync(theme + 'formats.rgba4444')));
            played++;
            console.log('Output', codec, hz, calls.length, 'blocks, peak', Math.max(...left));
            await press('ltrigger');
            await press('down');
        }
    }
    // MP3 and WAV must work without the optional package in either mode.
    assert.equal((log().match(/sceKernelStartModule\(.*PSPlayerFLAC/g) || []).length, missing ? 0 : 1);
    console.log('Format probe completed with audio output for ' + played + ' of 6 combinations');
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
    await capture('parent', '3f571e347311be7f2cf30d286ad4b446f16989b5d803939476d4e9b820d34d3d');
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
