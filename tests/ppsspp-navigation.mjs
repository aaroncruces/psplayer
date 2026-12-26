// Check native playback in PPSSPP using a piano recording, generated tones and a broken file.
// Update the screen references when the browser layout changes.
import {readFileSync} from 'node:fs';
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

// Two VRAM buffers each have 272 rows of 512 packed four-byte pixels.
const size = 512 * 272 * 4;
/**
 * Read live VRAM because pausing the CPU can stall an idle player.
 * While the app draws one buffer, the other holds the completed frame.
 * Require a matching frame across samples before saving the visible area.
 * @param {string} name Screenshot basename relative to the test output folder.
 * @param {?string} expected Optional reference digest. Omit it for visual review.
 * @param {boolean|string} dynamic True masks the browser clock. The string
 *     "progress" masks the player's time and bar. The saved PNG is unmasked.
 * @returns {Promise<string>} Digest of the stable, optionally masked buffer.
 */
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

const files = '4b38d530d56bb3d0bc2e83f92bee5c10e07f17724c393434c50df9d3af698e44';
const browsing = 'd7485042b7956b52f94e5caf9c7a9c0a32a600efd0b9d669ae05d260b3886df8';
const finished = '2ee69a65612b95dc0f2adee53a4817281cba655383f70aca13f6447f9e121763';
const replaced = '557152965e3b56c0303e5fe5a06bcac22e30428623786e8eb7dd81de5a829867';
const unsupported = '6d44bc95844d9167b8712493bd0a5cdd42ced7b4e13d853b1aa34553f1b4e82a';
const invalid = '285750d747cd6e3d931eb5da37f392cb3e3afff1087967d2335c3417f6560055';

/** @returns {number} Successful audio channel releases so far, or zero before the first. */
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
try {
    await request('cpu.resume');
    await delay(350);
    if (process.argv[3] === 'demo') {
        await checkAlbum();
    } else {
        await checkFolders();
    }
} finally {
    socket.close();
}

/**
 * Default one-song demo. Check startup, stereo format, output calls and
 * release. Peak, channel differences, block count and pictures are recorded
 * for inspection. They are measurements without pass thresholds here.
 * @returns {Promise<void>} Resolves after the final capture and release check.
 */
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

/**
 * Exercise independent cursor and playback positions in the --folders run.
 * A capture without an expected hash only checks frame stability. The
 * release counter and PCM checks cover the transitions between songs.
 * @returns {Promise<void>} Rejects if a requested action or playback check fails.
 */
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
