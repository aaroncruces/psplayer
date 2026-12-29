// Check native playback in PPSSPP using a piano recording, generated tones and a broken file.
// Update the screen references when the browser layout changes.
import {existsSync, mkdirSync, readFileSync, readdirSync, statSync, unlinkSync} from 'node:fs';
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
    // In turbo mode a large screenshot can wait behind many idle
    // controller turns. Menu and restore checks capture several quiet screens.
    const longRead = ['tabs', 'playlists'].includes(process.argv[3]) || process.argv[3].startsWith('controls')
        || process.argv[3].startsWith('settings') || process.argv[3].startsWith('resume');
    const timeout = longRead && event === 'memory.read' ? 30000 : 6500;
    const messages = on(socket, 'message', { signal: AbortSignal.timeout(timeout) });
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
 * The emulator can finish a three-minute tone during two ordinary taps.
 * Split one tap's time across the two shoulders on the way to the player.
 * @param {string} button PPSSPP button name such as "cross".
 * @param {boolean} quick Use half the normal hold and release times.
 * @returns {Promise<void>} Resolves after the gap before the next action.
 */
async function press(button, quick = false) {
    await request('input.buttons.send', { buttons: { [button]: true } });
    try {
        await delay(quick ? 65 : 130);
    } finally {
        await request('input.buttons.send', { buttons: { [button]: false } });
    }
    await delay(quick ? 75 : 150);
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
const albumView = 'e8155bf782ef11a11f24ffc0c05cad4b2bf8befcf3a95b462036be13ced790de';
const files = 'f43fcecaaf7df59f23fbf672f3ab39ec2933c939a7ae30ad702582452dfc342c';
const browsing = 'c0e95cb11abf9792e16f2ed806f4bf52efa78e5f8744974df64f1b76266d634c';
const emptyPlayer = 'b8625a5bbd6441c9d6036ba4d78c1be8afdf1e8a08a7e109fe13496de6499353';
const replaced = '16918766a6ff293c1c576cba1759e399435eb881747bee25a85905cc2e6c2c0d';
const unsupported = '036392f6b54e8656511f3bbfc7673b3629d6f62fd238d91af74b39c1e905169d';
const invalid = '53a2a3d7c0d56ac5d97d3f29a21916f83bdeeae4b37944f292e295ece7bc50b0';

/** @returns {number} Successful audio channel releases so far, or zero before the first. */
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
try {
    await request('cpu.resume');
    await delay(process.argv[3].startsWith("library") ? 950 : 350);
    // Turbo can advance five PSP seconds during a single debugger read.
    // Hold START only on an empty player. A restored queue would open
    // its context menu before we could check the launch or the saved row.
    // checkTabs releases the key to let the real PSP clock drive the fade.
    const restoredQueue = /^(controls|shuffle|resume|settings-(begin|time|first))/.test(process.argv[3]);
    if (!['demo', 'exit'].includes(process.argv[3]) && !restoredQueue && !process.argv[3].startsWith('library')) {
        await request('input.buttons.send', {buttons: {start: true}});
    }
    // Only the navigation test needs the empty first screen. File tests
    // use the same Circle shortcut a listener uses to jump to Browse.
    const preferences = process.argv[3].startsWith('settings');
    const resume = process.argv[3].startsWith('resume');
    const shuffle = process.argv[3].startsWith("shuffle");
    if (!preferences && !resume && !shuffle && !process.argv[3].startsWith('controls') && !process.argv[3].startsWith('library') && !['tabs', 'playlists', 'demo', 'exit'].includes(process.argv[3])) await press('circle');
    if (process.argv[3] === 'demo') {
        await checkAlbum();
    } else if (process.argv[3] === 'ffmpeg-file') {
        await checkFallbackFile();
    } else if (process.argv[3] === 'ffmpeg') {
        // Check the selected white symbol before loading the module.
        // The partial file stays blank and MP3 has no software badges.
        await capture('fallbackRows', '84e4c032e22efaf56f4e8f29f4ee15237619924acb6efac22a26ce4b967abd05');
        assert.doesNotMatch(log(), /codecs\/ffmpeg\.prx/);
        await press('cross');
        await openPlayerFromBrowse();
        // Now Playing uses the green symbol. Only the clock and bar move.
        await capture('fallbackPlaying', '374c0b78dc3a231d0f244460e0dd7d4230d86db5f28e2ee3e38af9f7a6bd3221', 'progress');
        const before = log();
        const module = before.match(/sceKernelStartModule\((\w+),.*YAPMPFFmpeg/);
        assert.ok(module, 'Shared FFmpeg reader never started');
        assert.match(before, /00000000=sceAudioSRCChReserve\(1024, 48000, 2\)/);
        const calls = [...before.matchAll(/00000400=sceAudioSRCOutputBlocking\(00008000, (\w+)\)/g)];
        assert.ok(calls.length > 10, 'No sustained AC-3 output');
        const banks = new Set(calls.map(call => call[1]));
        assert.equal(banks.size, 2);
        for (const bank of banks) {
            const data = await request('memory.read', {address: parseInt(bank, 16), size: 4096});
            const pcm = Buffer.from(data.base64, 'base64');
            for (const [channel, hz] of [440, 880].entries()) {
                const samples = Array.from({length: 1024}, (_, i) => pcm.readInt16LE(4 * i + 2 * channel));
                const cycles = samples.filter((v, i) => v > 0 && samples[i - 1] <= 0).length;
                const peak = Math.max(...samples.map(Math.abs));
                console.log('AC-3', bank, hz, 'Hz', cycles, 'cycles, peak', peak);
                assert.ok(Math.abs(cycles - hz * 1024 / 48000) < 1.2 && peak > 1000 && peak < 5000);
            }
        }
        await press('cross');
        const paused = log().length;
        await delay(150);
        assert.doesNotMatch(log().slice(paused), /sceAudioSRCOutputBlocking/);
        await press('cross');
        assert.match(log().slice(paused), /00000400=sceAudioSRCOutputBlocking/);
        // Two new formats should reuse the loaded library, even though
        // each song needs its own stream and output sample clock.
        for (const [name, rate, pitch] of [['alac', 44100, 660], ['mp2', 48000, 220]]) {
            const start = log().length;
            await press('right');
            await delay(220);
            await capture(name, null, 'progress');
            const next = log().slice(start);
            assert.ok(next.includes('00000000=sceAudioSRCChReserve(1024, ' + rate + ', 2)'), name);
            const calls = [...next.matchAll(/00000400=sceAudioSRCOutputBlocking\(00008000, (\w+)\)/g)];
            assert.ok(calls.length > 10, name + ' needs sustained output');
            const address = parseInt(calls.at(-1)[1], 16);
            const block = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(block.base64, 'base64');
            const samples = Array.from({length: 1024}, (_, i) => pcm.readInt16LE(4 * i));
            const cycles = samples.filter((v, i) => v > 0 && samples[i - 1] <= 0).length;
            assert.ok(Math.abs(cycles - pitch * 1024 / rate) < 1.2, name + ' cycles ' + cycles);
            assert.doesNotMatch(next, /sceKernelUnloadModule|YAPMPFFmpeg/);
            console.log(name, rate, cycles, 'cycles, same module');
        }
        // A truncated frame must stop before the short MP2.
        await press('right');
        const failed = log().length;
        await delay(180);
        assert.doesNotMatch(log().slice(failed), /sceAudioSRCOutputBlocking/);
        assert.equal(releases(), 3);
        const short = log().length;
        await press('right');
        // No more button presses. The final MPEG packet must end normally
        // even though the historical reader reports EIO at the file end.
        for (let wait = 0; wait < 55 && !log().includes('=sceMp3InitResource('); ++wait) await delay(100);
        const tail = log().slice(short);
        assert.match(tail, /sceAudioSRCChReserve\(1024, 48000, 2\)/);
        assert.ok((tail.match(/00000400=sceAudioSRCOutputBlocking/g) ?? []).length >= 140);
        assert.match(tail, /=sceMp3InitResource\(/);
        const unload = log().indexOf('sceKernelUnloadModule(' + module[1] + ')');
        assert.ok(unload >= 0 && unload < log().indexOf('=sceMp3InitResource('));
        console.log('PASS shared AC-3, ALAC, MP2, two pitches, pause, rejected partial frame, unload and MP3');
    } else if (process.argv[3] === 'artwork') {
        // Navigate while the startup walk is busy. These are real
        // Browse requests, each allowed to interrupt a conversion.
        const cache = process.argv[2] + '/cache/artwork/';
        await press('right');
        await press('right');
        await press('cross');
        await openPlayerFromBrowse();
        assert.ok(outputs().length > 10, 'Music should start without waiting for artwork');
        if (process.env.YAPMP_TEST_LOW_MEMORY) {
            // Use a disposable build with an enlarged player heap.
            await delay(750);
            assert.doesNotMatch(log(), /codecs\/artwork\.prx/);
            assert.ok(!existsSync(cache));
            await capture('lowMemory', null, 'progress');
            console.log('PASS playback with conversion deferred');
        } else {
            // Wait for 24 distinct albums. Photos must never produce
            // an entry and most of the albums have never been selected.
            for (let i = 0; i < 150; ++i) {
                if (existsSync(cache) && readdirSync(cache).length >= 24 &&
                    !existsSync(cache + 'pending.tmp')) break;
                await delay(100);
            }
            await delay(300);
            const names = readdirSync(cache);
            assert.equal(names.length, 24);
            const albums = new Map();
            for (const name of names) {
                const saved = readFileSync(cache + name);
                assert.equal(saved.length, 87136);
                albums.set(saved.toString('utf8', 0, saved.indexOf(0)), name);
            }
            for (let i = 1; i <= 24; ++i)
                assert.ok(albums.has('ms0:/MUSIC/Artist/' + String(i).padStart(2, '0')));
            const during = log().slice(log().indexOf('=sceAudioSRCOutputBlocking('));
            assert.match(during, /sceKernelStartModule\(.*PSPlayerArt/);
            assert.equal(releases(), 0);
            await capture('prepared', null, 'progress');
            assert.equal(execFileSync('magick', [process.argv[2] + '/prepared.png',
                '-format', '%[hex:p{45,75}]', 'info:']).toString().slice(0, 6), 'FF0000');
            // Remove only our private second album's cache entry. Playing
            // that album must leave the slot empty until the next launch.
            unlinkSync(cache + albums.get('ms0:/MUSIC/Artist/02'));
            const before = log().length;
            await press('circle');
            await press('left');
            await press('down');
            await press('right');
            await press('cross');
            await openPlayerFromBrowse();
            assert.equal(releases(), 1);
            assert.match(log().slice(before), /=sceAudioSRCOutputBlocking/);
            assert.doesNotMatch(log().slice(before), /artwork\.prx/);
            assert.equal(readdirSync(cache).length, 23);
            await capture('cacheMiss', null, 'progress');
            console.log('PASS startup walk, audio during conversion and playback-only miss');
        }
    } else if (process.argv[3] === 'mono') {
        // The MP3 recordings have the same tone. Only the first has
        // one channel. The Opus rows must keep both MONO and the chip.
        await capture('monoRows', '559fe2dc9864de4dbc89ca4510f63662ec06a1f872bdf67e92901306e4f51e14');
        const expected = [
            '7bdfc431cb7998a89adb2980720234859cde5ae2ff53f7140657da888f608247',
            '709885088e1497057cb374a891cc5610b48e091b5e3ee8139358715e52e93f20',
            'e1da4ccc77f906e00ef0374fb15d7cd5bf37ee69605ba194ef6d7643cd84a053',
            '6248b85b66662ce5a763b55626abc245fe2fdba73febb0a6c0fd43369ecfbc4c',
        ];
        for (const row of [1, 2, 3, 4]) {
            if (row > 1) await press('down');
            const start = log().length;
            await press('cross');
            await press('cross');
            await openPlayerFromBrowse();
            await capture('monoTrack' + row, expected[row - 1], 'progress');
            assert.match(log().slice(start), /sceAudioSRCOutputBlocking/);
            await press('square');
            await press('circle');
        }
        console.log('PASS mono and stereo MP3, mono Opus in Ogg and Matroska');
    } else if (process.argv[3] === 'opus') {
        // Rows 2 and 4 carry a 44.1 kHz Opus source. Check that label
        // on both screens while still requiring a 48 kHz audio channel.
        await capture('opusRows', '99c021cc17d1c970d63cfb47f3f44bf751cc0f67371823d5ebf0333b31efdcd1');
        const expected = [
            '13b188e36c4efc12da91c3441b67cebc5514b5c2a291842a18d3c36e77704861',
            'f309b2b174ad60991e89ee1966ec3a847fcd59e77c937e099fcc6c0dff850557',
            'ec743b294760b0aa378e6898693c9db4c25d718622566b11ff49d856ff978fac',
            'fde8b8d2ecbc3ff28eaa81eaed5c49d4b945f1f89d886b54d51489c896640edf',
            '6558746a8628a8e3eb681eb75feca2cbd13286ee4c97f3bec414b17b57628f5c',
            'e944d6b3eea96702bd2a822c3eebcfddc5982f1ef984dfcebd4c1b22901f0842',
        ];
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/(?:opus|ogg)\.prx/);
        // Switch directly so the old reader must relinquish the channel.
        for (const [i, type] of ['opus', 'ogg', 'vorbis', 'mka', 'mkv', 'webm'].entries()) {
            const start = log().length;
            await press('cross');
            await openPlayerFromBrowse();
            await capture('opus_' + type, expected[i], 'progress');
            const part = log().slice(start);
            const hz = i === 2 ? 44100 : 48000;
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(1024, ' + hz + ', 2)'), type);
            if (i === 0) assert.match(part, /YAPMPOpus/);
            if (i === 2) assert.match(part, /sceKernelUnloadModule[\s\S]*YAPMPVorbis/);
            if (i === 3) assert.match(part, /sceKernelUnloadModule[\s\S]*YAPMPOpus/);
            const calls = [...part.matchAll(/00000400=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(calls.length > 10, type);
            assert.equal(new Set(calls.map(call => call[1])).size, 2);
            // Hold the last complete bank still. In fast-forward a debugger
            // read can otherwise straddle two writes to the same address.
            await press('cross');
            const pause = log().length;
            await delay(100);
            assert.doesNotMatch(log().slice(pause), /sceAudioSRCOutputBlocking/);
            const address = parseInt(calls.at(-1)[1], 16);
            const bytes = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(bytes.base64, 'base64');
            const left = Array.from({length: 1024}, (_, j) => pcm.readInt16LE(j * 4));
            const cycles = left.filter((v, j) => v > 0 && left[j - 1] <= 0).length;
            const peak = Math.max(...left.map(Math.abs));
            console.log(type, calls.length, 'blocks, peak', peak, 'cycles', cycles);
            assert.ok(Math.abs(cycles - 440 * 1024 / hz) < 1.2 && peak > 1000 && peak < 3600);
            await press('cross');
            assert.match(log().slice(pause), /00000400=sceAudioSRCOutputBlocking/);
            if (i === 5) await press('square');
            await press('circle');
            await press('down');
        }
        const broken = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(broken), /sceAudioSRCOutputBlocking/);
        await press('down');
        await press('cross');
        assert.match(log().slice(broken), /sceAudioSRCChReserve\(1152, 44100, 2\)/);
        await press('square');
        assert.doesNotMatch(log(), /Bad memory access/);
        console.log('PASS Opus containers, Vorbis switch, pause, damage and MP3 recovery');
    } else if (process.argv[3] === 'atrac') {
        await capture('atracRows', 'd2ebc77de6c57d482edae1967362bdadd7d4d9b5a911f472a852abad5a0b2688');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/at[13]\.prx/);
        // Each container has one of each generation, with identical packets.
        for (const [index, pairs] of [1024, 2048, 1024, 2048, 512, 512].entries()) {
            const start = log().length;
            await press('cross');
            await openPlayerFromBrowse();
            await capture('atrac' + index, index === 5
                ? 'bed032bd8596729bb4d90f2ca29acde17eb6d718d6964f0c877749f4550d8323' : null, 'progress');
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
            await press('circle');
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
    } else if (process.argv[3] === 'he-aac') {
        await capture('heRows', '5857bce387a625b142f90ec613ac5809b0a14d1e621f48e7c15ca404119589b0');
        // Every HE packet gives two ordinary AAC blocks. Counting the
        // crossings of a known tone checks the clock independently of the UI.
        for (const [i, hz] of [44100, 44100, 48000, 48000].entries()) {
            const start = log().length;
            await press('cross');
            // Pause before changing tabs. At emulator speed the music
            // could otherwise advance to the next row during capture.
            await press('cross');
            await openPlayerFromBrowse();
            if (i === 1) await capture('heMono', '4556df6a7a1a41680a4be9addfe652d8e6d8e5c73a6ff55bd198f8056e60cffa', 'progress');
            const part = log().slice(start);
            assert.equal((part.match(/00000000=sceAudioSRCChReserve/g) || []).length, 1);
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(2048, ' + hz + ', 2)'));
            const blocks = [...part.matchAll(/00000800=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(blocks.length > 10);
            assert.equal(new Set(blocks.map(block => block[1])).size, 2);
            const address = parseInt(blocks.at(-1)[1], 16);
            const data = await request('memory.read', {address, size: 8192});
            const pcm = Buffer.from(data.base64, 'base64');
            const left = Array.from({length: 2048}, (_, j) => pcm.readInt16LE(j * 4));
            const cycles = left.filter((v, j) => v > 0 && left[j - 1] <= 0).length;
            console.log('HE row', i + 1, hz, 'cycles', cycles, 'peak', Math.max(...left));
            assert.ok(Math.abs(cycles - 440 * 2048 / hz) < 2 && Math.max(...left) > 1000);
            await press('square');
            await press('circle');
            await press('down');
        }
        // No guessed decoding on the ambiguous file. Recovery still needs
        // to acquire the speaker and start the MP3 in the following row.
        const before = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(before), /sceAudioSRCOutputBlocking|PSPlayerAAC/);
        await press('down');
        await press('cross');
        assert.match(log().slice(before), /sceAudioSRCChReserve\(1152, 44100, 2\)/);
        await press('square');
    } else if (['aac', 'adts', 'mp4', 'aac-mono', 'adts-mono', 'mp4-mono', 'vorbis'].includes(process.argv[3])) {
        const standalone = process.argv[3].startsWith('adts');
        const mono = process.argv[3].endsWith('-mono');
        const vorbis = process.argv[3] === 'vorbis';
        const codec = vorbis ? 'Vorbis' : 'AAC';
        if (vorbis) await capture('oggRows', '2dad8638846fecdbef60c58d5345d9abed6aef44843b3250464a6eb03346c988');
        else await capture('aacRows', mono
            ? 'e9fefe3a4207038f7437fc63e4c15ee3a241fd6060c7a5b29c14d581d9a4b489'
            : 'c05868df6de60caf55eeb32b8bb113a99f9878d983eadd192d752587fe9bbc88');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/(?:aac|ogg)\.prx/);
        for (const hz of [44100, 48000]) {
            const start = log().length;
            await press('cross');
            await openPlayerFromBrowse();
            if (vorbis) await capture('ogg' + hz, hz === 44100
                ? 'df37f2f5206de588344bfad47998be52634fc831676f5f961e00ddefde3e8708'
                : '05577c4e23c50ceca99506089b478cbb050eae100906c34bc78259933d16c8a1', 'progress');
            else {
                // Both rates show AAC-LC. The mono references also
                // contain MONO. The untagged ADTS row uses its filename.
                const pictures = mono ? [
                    '80212f9d7eafc7c87aa34f5d11a44839d945f6eeb430548ecee013e51d02569c',
                    'a61e175f3d7b54ff9357a7bbcd79d670165ccadde398c07345354b6a8ca189e2',
                    '451fd6158d35c50cfd13fe64cc18898a0860d3553a679256a9327b818c8132e9',
                ] : [
                    'f9121b012c0307faeaa44bddf0d2fa6b1bc9218a2a2523cac0fd9589be09e937',
                    '8f7e56ad4059d17e7e62b8492759192a14f7a8cfb9ac25c2c410643b5cdeaacf',
                    '3824369a021fec5fe04455b3a5d564ce4bd46ddc3b8519ef783e88fe70c196f3',
                ];
                await capture('aac' + hz, pictures[hz === 44100 ? 0 : standalone ? 2 : 1], 'progress');
            }
            const part = log().slice(start);
            const calls = [...part.matchAll(/([0-9a-f]+)=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(calls.length > 10, 'Expected ' + codec + ' output at ' + hz);
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(1024, ' + hz + ', 2)'));
            const banks = new Set(calls.map(call => call[2]));
            assert.equal(banks.size, 2, 'Both speaker banks must be used');
            const address = parseInt(calls.at(-1)[2], 16);
            const data = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(data.base64, 'base64');
            const left = Array.from({length: 1024}, (_, i) => pcm.readInt16LE(i * 4));
            const cycles = left.filter((v, i) => v > 0 && left[i - 1] <= 0).length;
            console.log(codec, hz, 'blocks', calls.length, 'peak', Math.max(...left), 'cycles', cycles);
            assert.ok(Math.abs(cycles - 440 * 1024 / hz) < 1.2 && Math.max(...left) > 1000);
            // Each mono sample should reach both ears at the same instant.
            // Check all pairs so an empty or stale second channel fails.
            if (mono) {
                for (let i = 0; i < left.length; i++) {
                    assert.equal(pcm.readInt16LE(i * 4 + 2), left[i], 'Mono pair ' + i);
                }
            }
            if (vorbis || mono || process.argv[3] === 'mp4') {
                // A 440 Hz tone at this gain peaks near 2,900. Reject
                // saturation and check that pause leaves both banks idle.
                assert.ok(Math.max(...left.map(Math.abs)) < 3500);
                await press('cross');
                const paused = log().length;
                await delay(100);
                assert.doesNotMatch(log().slice(paused), /sceAudioSRCOutputBlocking/);
                await press('cross');
                assert.match(log().slice(paused), /00000400=sceAudioSRCOutputBlocking/);
            }
            await press('square');
            await press('circle');
            await press('down');
        }
        // This installation deliberately omits the other decoder. The ALAC
        // badge still appears but AAC must never receive the lossless packets.
        const before = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(before), /sceAudioSRCOutputBlocking|PSPlayerAAC/);
        await press('down');
        await press('cross');
        assert.match(log().slice(before), /sceAudioSRCChReserve\(1152, 44100, 2\)/);
        await press('square');
        if (vorbis) {
            // Replacing FLAC with Vorbis must never call the previous reader.
            const flacAt = log().length;
            await press('down');
            await press('cross');
            assert.match(log().slice(flacAt), /PSPlayerFLAC[\s\S]*sceAudioSRCChReserve\(1024, 44100, 2\)/);
            await press('up');
            await press('up');
            await press('up');
            const switchAt = log().length;
            await press('cross');
            assert.match(log().slice(switchAt), /sceKernelUnloadModule[\s\S]*YAPMPVorbis[\s\S]*sceAudioSRCChReserve\(1024, 48000, 2\)/);
            await press('square');
            // PPSSPP can ignore a bad read and still produce correct sound
            // and pictures. Check the whole run, including the rate change.
            assert.doesNotMatch(log(), /Bad memory access/);
        }
        console.log(mono ? 'PASS mono' : 'PASS stereo', codec, 'unsupported stream rejection and recovery to MP3');
    } else if (process.argv[3] === 'wma') {
        // Browsing reads the two real headers without starting the decoder.
        await capture('wmaRows', '82c6bddef69594c7bf713eca6df409ea30e7720f48b1bf909834900b42e46f37');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/wma\.prx/);
        // A missing native service must leave each selected song in place.
        for (const rate of [44100, 48000]) {
            await press('cross');
            await openPlayerFromBrowse();
            await capture('wma' + rate, rate === 44100
                ? '3b35f67f56b373f4ba25e433004438064638c581ddd532552a1cbd6fc872878b'
                : '372f28fb23e126c5be9b6aabb0e423b911ad8d42389c8a9de47323c58174beea');
            assert.doesNotMatch(log(), /=sceAudioSRCOutputBlocking/);
            await press('circle');
            await press('down');
        }
        // Only the explicit third selection can start the recovery MP3.
        await press('cross');
        assert.match(log(), /=sceAudioSRCOutputBlocking/);
        await press('square');
        console.log('PASS WMA rows, missing decoder, MP3 recovery');
    } else if (['flac', 'wav'].includes(process.argv[3])) {
        // The first three and last rows have badges. The others are
        // visible filenames, but their layouts cannot reach the speaker.
        const wav = process.argv[3] === 'wav';
        if (wav) await capture('wavLayouts', 'd9e5daf6802a073e813fa6428e845d29f42457ae74e554d9d9eed694ecdabd82');
        else await capture('flacLayouts', 'eaeb730514117c1cbd575f7a0d2f8796d0e06d404e13335cdf4e50d00f17950a');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/flac\.prx/);
        const layouts = [
            [44100, 8192, -16384], [48000, -16384, -16384], [44100, 8192, 8192],
            null, null, null, [48000, 8192, -16384],
        ];
        // The last song also proves that rejecting a file releases its decoder.
        for (const [i, layout] of layouts.entries()) {
            if (i) await press('down');
            const start = log().length;
            await press('cross');
            const part = log().slice(start);
            if (!layout) {
                assert.doesNotMatch(part, /sceAudioSRC(?:ChReserve|OutputBlocking)/);
                continue;
            }
            const [hz, left, right] = layout;
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(1024, ' + hz + ', 2)'));
            const calls = [...part.matchAll(/00000400=sceAudioSRCOutputBlocking\(00008000, ([0-9a-f]+)\)/gi)];
            assert.ok(calls.length > 10, 'Missing audio on row ' + (i + 1));
            // Pause while the last bank still belongs to this song. Each
            // pair contains a signed left word followed by the right word.
            await press('cross');
            const address = parseInt(calls.at(-1)[1], 16);
            const bytes = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(bytes.base64, 'base64');
            for (let pos = 0; pos < 4096; pos += 4) {
                assert.equal(pcm.readInt16LE(pos), left);
                assert.equal(pcm.readInt16LE(pos + 2), right);
            }
            await press('triangle'); // Browse uses Triangle for Stop.
        }
        assert.doesNotMatch(log(), /Bad memory access/);
        console.log('PASS', process.argv[3], 'stereo and mono, 16 and 24 bits, rejected layouts and recovery');
    } else if (['formats', 'missing-flac'].includes(process.argv[3])) {
        await checkFormats();
    } else if (process.argv[3] === 'exit') {
        await checkExit();
    } else if (shuffle) {
        await checkShuffle();
    } else if (resume) {
        await checkResume();
    } else if (['settings-language', 'settings-spanish'].includes(process.argv[3])) {
        await checkLanguage();
    } else if (['settings-begin', 'settings-empty', 'settings-first'].includes(process.argv[3])) {
        await checkStartup();
    } else if (preferences) {
        await checkSettings();
    } else if (process.argv[3].startsWith('controls')) {
        await checkControls();
    } else if (process.argv[3].startsWith('library')) {
        await checkLibrary();
    } else if (process.argv[3].startsWith('details')) {
        await checkDetails();
    } else if (process.argv[3] === 'playlists') {
        await checkPlaylists();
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
    // Both runs probe the demo, discover the catalog and close the walk.
    // The demo adds one cover. The folder run checks two covers and
    // ten listings with badges, including reentering the finished album.
    // Nine track requests include the two bad tags and one short file.
    const jobs = 3 + (process.argv[3] === 'folders' ? 2 + 10 * 2 + 9 : 1);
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
    // Close the queue menu before SELECT can exit.
    await press('circle');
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
    // Ready can draw before the cover. Wait for any reader to unload
    // and for main to present its answer, then require a quiet screen.
    for (let i = 0; i < 100; ++i) {
        const start = log().match(/sceKernelStartModule\((\w+),.*PSPlayerArt/);
        if (!start || log().includes('sceKernelUnloadModule(' + start[1] + ')')) break;
        await delay(50);
    }
    await delay(100);
    await capture('ready');
    const ready = displayStats();
    await delay(100);
    assert.equal(displayStats().frames, ready.frames, 'Ready should settle after startup');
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
    await capture('finished', emptyPlayer);
    // Each full 1,152-frame block advances the clock at 44.1 kHz. Allow
    // Ready, Loading, Playing, empty and two preview device changes.
    const blocks = outputs().length;
    const seconds = Math.floor(blocks * 1152 / 44100);
    const end = displayStats();
    // A frozen timer would pass an upper bound alone. Require the clock
    // updates plus at least the initial and final screens.
    assert.ok(end.frames - ready.frames >= seconds + 1 && end.frames - ready.frames <= seconds + 5,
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
    const playerView = '4c6c55269ca03cc6d444f4bf7a7c1924f8718a2195b0321de49ede43dd533b9d';
    const playingList = 'aefe49be9800927434b997a2472a7c85f73af901c1a5c96eb6a79c5f43da5b01';
    // Before any input the first screen must be the empty player.
    // No playback action can invent a song or start an audio worker.
    const emptyScreen = await capture('empty', emptyPlayer);
    const empty = displayStats();
    for (const button of ['cross', 'right', 'left', 'square']) await press(button);
    assert.deepEqual(displayStats(), empty);
    assert.equal(outputs().length, 0);
    // Both directions wrap. Face buttons and arrows on Playlist
    // must leave the hidden Browse cursor and playback alone.
    await press('ltrigger');
    const settings = await capture('settings', '6635f79a9d88253f9e66479d3f34912ab2922fb95d605b8bccbd32fae17267df');
    await press('rtrigger');
    await capture('wrapToPlayer', emptyScreen);
    await press('rtrigger');
    const playlist = await capture('playlist', '1d4e132d5087d5c4014cd5861807256d419cde1dcaf3a7c1ca23ce80fd8b51a7');
    await press('cross');
    await press('right');
    const songList = await capture('albumSongs', '1ebbec9d17f1ab33d7a595edcc2fea7d3984ea660fe72086f939c5cbc0998410');
    await press('rtrigger');
    await capture('files', files);
    await press('rtrigger');
    await capture('settingsAgain', settings);
    await press('ltrigger');
    await press('ltrigger');
    await capture('albumStillOpen', songList);
    await press('circle');
    await capture('playlistAgain', playlist);
    await press('ltrigger');
    await capture('playerAgain', emptyScreen);
    assert.equal(outputs().length, 0);
    await press('circle');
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
    await openPlayerFromBrowse();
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
    await press('circle');
    await capture('browseTab', playingList, true);
    assert.equal((await request('memory.read_u32', {address: pageB + 960})).value, marker,
                 'Browse modified unused page B');
    // Cross on the same Browse row must keep the decoder open.
    // Count output calls across a pause and check they resume in place.
    await press('cross');
    const browsePaused = outputs().length;
    await capture('browsePaused', '275b5ac7b35503b7bea45caf8dcd58a6b6dbd353112a9bc9f2cb7b2c4c979d34', true);
    assert.equal(outputs().length, browsePaused);
    await press('cross');
    assert.ok(outputs().length > browsePaused && !releases(), 'Browse restarted the song');
    // Playlist and Settings navigation must leave the current song alone.
    await press('ltrigger');
    // The first item opens the playing song, even with a different Browse cursor.
    const pinned = await capture('pinnedAlbum', 'f0f5686357e69902245027b7ff45f29bc0e54717227dea91a482f5a8dc1a1fda', true);
    // Neither root may time out during playback. At 44.1 kHz, 230
    // blocks of 1152 samples span six seconds, past the five-second delay.
    await request('input.buttons.send', {buttons: {start: false}});
    for (const tab of ['playlistRoot', 'browseRoot']) {
        if (tab === 'browseRoot') {
            // Keep R held while leaving the nested folder. Turbo can
            // otherwise finish the entire fade between these two keys.
            await request('input.buttons.send', {buttons: {rtrigger: true}});
            await delay(100);
            await press('left');
            await request('input.buttons.send', {buttons: {rtrigger: false}});
        }
        const root = await capture(tab, tab === 'browseRoot' ? browsing : pinned, true);
        const end = outputs().length + 230;
        for (let retry = 0; retry < 150 && outputs().length < end; ++retry) await delay(60);
        assert.ok(outputs().length >= end, 'Playback stopped before the idle check');
        await capture(tab + 'StillOpen', root, true);
    }
    // Return to the same song and open the queue. Only now may it fade.
    // Right enters the folder once and holds off idle until we let go.
    // A fresh START on this folder would open its context menu.
    await request('input.buttons.send', {buttons: {right: true}});
    await delay(120);
    await press('ltrigger');
    await press('cross');
    await capture('playlistDuringPlayback', 'afa95972877530f857dcfeffbd5bbd8d0336d2d73d8a13180216833469b8e476', true);
    // Release the last key while the song is still playing. A second
    // of music, a new badge or a spinner update must not reset idle.
    await waitForIdleReturn();
    await capture('playlistReturn', playerView, 'progress');
    await press('ltrigger');
    await press('square');
    await capture('settingsDuringPlayback', settings);
    await press('rtrigger');
    await capture('playerTab', playerView, 'progress');
    await checkTone();
    assert.ok(outputs().length > paused && releases() === 0, 'Audio stopped across tabs');
    // Stop keeps the last song. Move the Browse cursor to another
    // song without playing it and check that the player stays identical.
    await press('square');
    const stopped = await capture('stoppedTab', 'b291febb485b2566d6795b9936e8d5e0898cd7ec65cdcae55dd27c58ae6516a2');
    await press('circle');
    await press('down');
    const cursor = await capture('beforeIdle');
    // Stay idle past the five-second setting. After Stop the cursor
    // must stay put without a held button or a menu preventing the fade.
    await delay(5500);
    await capture('afterIdle', cursor);
    await openPlayerFromBrowse();
    await capture('lastSong', stopped);
    // The idle decoder has released its output but the order is still there.
    await press('rtrigger');
    await press('circle');
    await capture('stoppedQueue', '9eebb1d400e148dcf9513067f933283de09d033847387bddf42e1869258a4f77', true);
    // No first-run bookmark exists during playback, navigation or Stop.
    const save = process.argv[2] + '/store/session.ini';
    assert.ok(!existsSync(save));
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(releases(), 1);
    assert.equal(readFileSync(save, 'utf8'), '[session]\npath=ms0:/MUSIC/Album/Test tone.mp3\nseconds=0\n');
    console.log('PASS: Both VRAM pages replaced on demand, no copies on folder open or pause');
}

/**
 * Import an old five-minute bookmark and play the same song from zero.
 * Each launch sees the previous exit's real files. The silent visit
 * must preserve even the modification time of the INI on disk.
 * @returns {Promise<void>} Rejects on lost selection, sound or position.
 */
async function checkResume() {
    const save = process.argv[2] + '/store/session.ini';
    const old = process.argv[2] + '/store/session.bin';
    // The previous run paused in the middle of a real album. Let its
    // last song end with the shortcut open. Only SELECT may change disk.
    if (process.argv[3] === 'resume-end') {
        const saved = readFileSync(save);
        await press('rtrigger');
        await press('cross');
        await press('down');
        await press('cross');
        for (let i = 0; i < 80 && !releases(); ++i) await delay(50);
        assert.equal(releases(), 1);
        await capture('queueEnded', '1d4e132d5087d5c4014cd5861807256d419cde1dcaf3a7c1ca23ce80fd8b51a7');
        await press('ltrigger');
        await capture('cleared', emptyPlayer);
        assert.deepEqual(readFileSync(save), saved);
        await request('input.buttons.send', {buttons: {select: true}});
        for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
        assert.match(log(), /sceKernelExitGame\(/);
        assert.equal(readFileSync(save, 'utf8'), '[session]\n');
        console.log('PASS completed album cleared only at shutdown');
        return;
    }
    // The empty section must suppress any previous selection on relaunch.
    if (process.argv[3] === 'resume-empty') {
        await capture('stillEmpty', emptyPlayer);
        await press('rtrigger');
        await capture('stillNoShortcut', '1d4e132d5087d5c4014cd5861807256d419cde1dcaf3a7c1ca23ce80fd8b51a7');
        assert.equal(outputs().length, 0);
        console.log('PASS completed queue stayed empty on relaunch');
        return;
    }
    const importing = process.argv[3] === 'resume-import';
    const play = process.argv[3] === 'resume';
    const before = readFileSync(importing ? old : save);
    const prefix = '[session]\npath=ms0:/MUSIC/Album/Test tone.mp3\nseconds=';
    const stamp = importing ? null : statSync(save, {bigint: true}).mtimeNs;
    if (importing) {
        assert.equal(before.toString('ascii', 0, 4), 'PS1B');
        assert.ok(!existsSync(save));
    } else {
        assert.equal(before.toString(), prefix + '0\n');
        assert.ok(!existsSync(old));
    }
    await capture('restored', '3556f0427c0551c35d308b644a461875edd12cbc4689f1452f9c85f95656ccba');
    // A restored bookmark already has an order before the first press of Play.
    await press('rtrigger');
    await capture('restoredQueue', 'b56d0b0799ec661214c55ed2f2480cfed3c4fe347d65f8e000aabea9e0e560fc');
    await press('right');
    await capture('restoredQueueSong', 'cb31d97716d6035e8ddb75b78f6bf243690ada674fefe7e335fe3d4a1c83bfda');
    assert.equal(outputs().length, 0);
    await press('ltrigger');
    await press('circle');
    await capture('restoredRows', 'ef42645a3bc75647546637744a19879d064e43e757d04e57fff8645bfa9c0acb');
    assert.doesNotMatch(log(), /=sceMp3InitResource\(/);
    assert.equal(outputs().length, 0);
    // The first exit discards 05:00. The second leaves the file untouched.
    // On the third launch, Cross must start at 440 Hz, not 220 Hz at 05:00.
    if (play) {
        await press('cross');
        for (let i = 0; i < 80 && outputs().length < 20; ++i) await delay(50);
        await checkTone();
        await press('square');
        await capture('pausedRows', 'e5c6711a478e293b398ca022570296272352558a216f8758392c88781086f247', true);
    }
    assert.deepEqual(readFileSync(importing ? old : save), before);
    if (importing) assert.ok(!existsSync(save));
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    const after = readFileSync(save, 'utf8');
    assert.ok(!existsSync(old));
    // Keep the compatibility field at zero, including when quitting mid-song.
    assert.equal(after, prefix + '0\n');
    if (!play && !importing) assert.equal(statSync(save, {bigint: true}).mtimeNs, stamp);
    console.log('PASS', process.argv[3], 'silent restore, row and exit bookmark');
}

/**
 * Select all six rows and check the actual output block at each rate.
 * A title alone would still pass if the reader produced silence or played
 * a 48 kHz recording at 44.1 kHz. The album override uses real music,
 * so only the generated test tones have a known pitch.
 * @returns {Promise<void>} Rejects on bad samples, speed or atlas contents.
 */
async function checkFormats() {
    await capture('formatRows', '31256776c937197630f76d8190e1cd876bdab2457166206896b8357195a802de');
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
            await openPlayerFromBrowse();
            await capture(codec + hz, null, 'progress');
            const atlas = await request('memory.read', {address: pageB + 64 * 1024, size: 16384});
            assert.ok(Buffer.from(atlas.base64, 'base64').equals(readFileSync(theme + 'formats.rgba4444')));
            played++;
            console.log('Output', codec, hz, calls.length, 'blocks, peak', Math.max(...left));
            await press('circle');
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
    // Names arrive first, followed by one batch of rates. Circle at the music
    // root and Up on its first row must both leave the list untouched.
    const root = displayStats();
    assert.equal(root.frames, 2);
    // START has stayed down since launch. It must leave Browse untouched.
    await press('circle');
    await press('left');
    await press('up');
    assert.deepEqual(displayStats(), root, 'Blocked navigation redrew Browse');
    // Right enters a folder. The first song must wait for Cross.
    await press('right');
    await capture('album', albumView);
    const album = displayStats();
    // The first upload must be usable before rate badges arrive.
    // Two presentations bring the LCD back to the original buffer.
    assert.equal(album.frames, root.frames + 2);
    assert.equal(album.lists, root.lists + 2);
    assert.equal(album.address, root.address);
    await press('right');
    assert.deepEqual(displayStats(), album, 'Right activated a song');
    assert.equal(outputs().length, 0);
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
    // Right on a song cannot replace the tone. Left returns to the
    // parent while the queue continues to play the same recording.
    await press('right');
    await press('left');
    await capture('browsing', browsing, true);
    assert.equal(releases(), 1, 'Browse navigation interrupted the tone');
    // Only Now Playing may skip. A paused worker must wake for Next.
    await press('square');
    await openPlayerFromBrowse();
    await press('right');
    // Very short ends before the next tap. Now Playing must already
    // match a fresh launch and both skip directions must be harmless.
    const finalSong = await capture('lastTrack', emptyPlayer);
    const last = displayStats();
    await press('right');
    await capture('boundary', finalSong);
    assert.deepEqual(displayStats(), last, 'Blocked skip requested another frame');
    assert.equal(releases(), 3, 'Next at the end should not wrap');
    await press('circle');
    await capture('finished', files);
    // Browse still remembers the first song. Automatic advance moved
    // only playback. Choose the second song again from the album.
    await press('right');
    await press('down');
    await press('cross');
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
    // Leaving this album on song two stored that row. Opening the
    // folder restored it, so Down would select the one-second clip.
    await press('cross');
    await capture('recovered', null, true);
    await checkTone();
    // Stop must also wake a paused worker without starting a successor.
    await press('square');
    await press('triangle');
    await capture('stopped');
    // Highlight song three while song two remains the stopped selection.
    // Restoring the playback row here would hide a lost Browse cursor.
    await press('down');
    const stoppedAlbum = await capture('highlightedThird');
    await press('circle');
    // Stop keeps the queue for replay. The root now shows the L/R shortcut.
    await capture('parent', 'f43fcecaaf7df59f23fbf672f3ab39ec2933c939a7ae30ad702582452dfc342c');
    // No parent exists here. Keep the selection available for replay.
    const stoppedRoot = displayStats();
    await press('circle');
    assert.deepEqual(displayStats(), stoppedRoot, 'Circle left the music root');
    // Insert an earlier folder while inside Album. Left must find Album
    // at its new position. Right would open an empty list if it chose row 0.
    await press('right');
    await capture('beforeReorder', stoppedAlbum);
    const card = process.argv[2] + '/.ppsspp/';
    mkdirSync(card + (existsSync(card + 'MUSIC/Album') ? 'MUSIC' : 'PSP/MUSIC') + '/AAA');
    await press('left');
    await capture('afterReorder', 'c0212b467a1a45007a69a9494d0a3b0667caa6df52bbd04716c2b15e62c12c34');
    await press('right');
    await capture('sameAlbum', stoppedAlbum);
    assert.equal(releases(), 6, 'Expected six clean output releases');
    // Resume, Skip and Stop each wake one actual sleeping pause.
    // Audio waits for RUN or STOP (mask 3). File waits use a separate flag.
    assert.equal(log().match(/sceKernelWaitEventFlag\(\d+, 00000003, .*: wait/g)?.length, 3);
    checkDecoder(6);
    console.log('PASS: Folder order, MP3 PCM, pause, resume, browse, skip, stop, finish, invalid file, Circle to Browse');
}

/**
 * A song can sound fine for twelve seconds and still leave Browse showing
 * "Cannot play". Press Cross once, count what reached the speaker and check
 * the last label. The shell has already decoded the same file on the host.
 * @returns {Promise<void>} Rejects a wrong route, timing error or failed ending.
 */
async function checkFallbackFile() {
    const dir = process.argv[2]; // Each run gets a private card and reference files.
    const rate = Number(readFileSync(dir + '/rate.txt', 'utf8'));
    const expected = Number(readFileSync(dir + '/bytes.txt', 'utf8')) / 4;
    assert.ok(rate > 0 && expected > 0, 'Desktop decoder produced no reference audio');
    await press('cross');

    // The last short block may release and reopen the channel. Wait for
    // the module itself to unload. Give a stuck reader at most 15 seconds.
    for (let attempt = 0; attempt < 150; ++attempt) {
        const text = log();
        const module = text.match(/sceKernelStartModule\((\w+),.*YAPMPFFmpeg/);
        // The ID keeps unrelated module shutdowns from ending this wait.
        if (module && text.includes('sceKernelUnloadModule(' + module[1] + ')')) break;
        await delay(100);
    }
    // Save evidence even for an unsupported rate or a stuck worker.
    await delay(200);
    await capture('ending');
    const text = log();
    const module = text.match(/sceKernelStartModule\((\w+),.*YAPMPFFmpeg/);
    assert.ok(module, 'The file never reached the shared FFmpeg module');
    assert.ok(text.includes('sceKernelUnloadModule(' + module[1] + ')'), 'Module still loaded');
    assert.doesNotMatch(text, /Bad memory access/);
    const channels = [...text.matchAll(/00000000=sceAudioSRCChReserve\(\d+, (\d+), 2\)/g)];
    assert.ok(channels.length && releases() === channels.length, 'Unbalanced speaker reservations');
    // A shorter final request must still use the same clock as the song.
    for (const channel of channels) assert.equal(Number(channel[1]), rate);

    let pairs = 0;
    // The return value is hexadecimal. 00000400 counts 1,024 pairs.
    // Include the last partial block and require full volume on each call.
    for (const call of text.matchAll(/([0-9a-f]{8})=sceAudioSRCOutputBlocking\(([0-9a-f]+),/gi)) {
        const count = parseInt(call[1], 16);
        assert.ok(count > 0 && count <= 1024, 'Unexpected speaker result');
        assert.equal(parseInt(call[2], 16), 0x8000);
        pairs += count;
    }
    console.log('Speaker pairs', pairs, 'desktop pairs', expected, 'rate', rate);
    // Classic draws the word Ready in this fixed rectangle on Browse.
    // Ignore the track name, badges and changing clock outside it.
    const status = execFileSync('magick', [dir + '/ending.png', '-crop', '68x14+4+222',
        '+repage', '-depth', '8', 'rgb:-']);
    assert.equal(createHash('sha256').update(status).digest('hex'),
        '37cb93db46d3916029a1d06b46c3363029b2302443c08f40d7c85bee765094a3',
        'Browse did not return to Ready. See ending.png');
    // The two WMA v1 decoders disagree by one 2,048-pair frame. Allow
    // that much padding here. This checks length, not sample accuracy.
    assert.ok(pairs > 0 && Math.abs(pairs - expected) <= 2048, 'Unexpected playback length');
    console.log('PASS shared decoder, output clock, length, cleared queue and unload');
}

/**
 * Move from Browse to Now Playing with real shoulder taps. The first
 * tap opens Settings. Releasing and pressing again wraps to the player.
 * Keeping this sequence together makes codec tests follow the same path.
 * @returns {Promise<void>} Resolves after both taps and their releases.
 */
async function openPlayerFromBrowse() {
    await press('rtrigger', true);
    await press('rtrigger', true);
}

/**
 * Let the current tab go idle in turbo mode, then restore the held key.
 *
 * A screen change alone could be an abrupt cut. Wait for multiple fresh
 * presentations, including the final fully lit player. The caller then
 * compares the whole destination frame and checks the song or cursor.
 * @returns {Promise<void>} Rejects if the fade never presents enough frames.
 */
async function waitForIdleReturn() {
    const first = displayStats().frames;
    await request('input.buttons.send', {buttons: {right: false}});
    // Allow eight wall-clock seconds even at normal emulator speed.
    // At 60 Hz a 300 ms transition normally presents about 18 frames.
    for (let attempt = 0; attempt < 160; ++attempt) {
        await delay(50);
        if (displayStats().frames - first >= 10) break;
    }
    assert.ok(displayStats().frames - first >= 10, 'No idle fade');
    // Now Playing never times out. Leave the controls released so a
    // fresh START cannot open the queue menu over the expected picture.
    await delay(350);
}

/**
 * Use one private installation across three starts of the real player.
 * First cancel a preview, then turn automatic return off. Reopen, set
 * fifteen seconds and relaunch once more to check the stored choice.
 * @returns {Promise<void>} Rejects on a wrong row, early write or lost value.
 */
async function checkSettings() {
    const path = process.argv[2] + '/store/display.ini';
    const before = existsSync(path) ? readFileSync(path, 'utf8') : null;
    const initial = {settings: 5, 'settings-off': 0, 'settings-15': 15}[process.argv[3]];
    await press('ltrigger');
    // Check both the category summary and the Current mark at startup.
    const categories = {
        0: 'd869d3ddebcdfebeec2209ebd9a15a987bc7d94652a0b9d9b7ae4fd5245e15a7',
        5: '6635f79a9d88253f9e66479d3f34912ab2922fb95d605b8bccbd32fae17267df',
        15: '4e63021473b0cc40c42774b1ae0fd6d2dea74128a722aeabab570fe428dd7576',
    };
    const choices = {
        0: '38892e1f7754dee0806933aa4a78f06d37ad732e6778720c22819ee93bcb83de',
        5: '23d5defdb7982b1b3b017de3b7d6cf38e69955ce2a61283f79063a300392bcef',
        15: '5f60a5875de80853ecd253047899ba118879f29df2c7273c1fafd8daf8b3c595',
    };
    const category = await capture('categories' + initial, categories[initial]);
    await press('right');
    const list = await capture('current' + initial, choices[initial]);
    let chosen = initial;
    if (initial === 5) {
        assert.equal(before, null);
        await press('down');
        await capture('preview10', '194cf1f6075cc4dc0016f928ac02080825001eaf318220f233fb347ab8411a96');
        await press('circle');
        await capture('cancelled', category);
        await press('down');
        const playback = await capture('playbackCategory', 'ae249d19f6ca72ec65a21c08ae8b68444c053b7bdea50cddf1ab61de1d5684cf');
        assert.notEqual(playback, category);
        await press('cross');
        const playbackMenu = await capture('playbackModes', 'dc8d76e54432b36114b10cf6f103f176d4e8c9c9b8f21ad53ce2a29647f09093');
        assert.notEqual(playbackMenu, playback);
        await press('down');
        await press('circle');
        await capture('cancelPlayback', playback);
        await press('up');
        await press('cross');
        await capture('reopened', list);
        await press('up');
        await press('cross');
        chosen = 0;
    } else if (initial === 0) {
        // Off was restored. Move past 5 and 10 and confirm 15 with Right.
        for (let i = 0; i < 3; ++i) await press('down');
        await press('right');
        chosen = 15;
    } else {
        // The last launch keeps 15 even after previewing another value.
        await press('down');
        await press('left');
        await capture('kept15', category);
    }
    await capture('applied' + chosen, categories[chosen]);
    assert.equal(existsSync(path) ? readFileSync(path, 'utf8') : null, before);
    assert.equal(outputs().length, 0);
    await request('input.buttons.send', {buttons: {select: true}});
    // Wait for the actual exit. The file may still be buffered just after SELECT.
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(path, 'utf8'), '[display]\nreturn_seconds=' + chosen + '\n');
    console.log('PASS Settings', initial, 'to', chosen);
}


/**
 * Change only the language, then reopen the same installation in Spanish.
 *
 * Keep the earlier 15-second choice. The first launch tries Cancel
 * before applying Español. The second checks the stored language and
 * returns to System. Each exit must write just the confirmed choice.
 * @returns {Promise<void>} Rejects a wrong picture, early write or lost setting.
 */
async function checkLanguage() {
    const folder = process.argv[2] + '/store/';
    const path = folder + 'language.ini';
    const restored = process.argv[3] === 'settings-spanish';
    const before = restored ? '[language]\nchoice=es\n' : null;
    assert.equal(existsSync(path) ? readFileSync(path, 'utf8') : null, before);
    if (restored) {
        await capture('spanishStart', 'd126a697142d33a4fc651fe0b71c25cb5df28bb51c177b01471612ae65ad9a8e');
        await press('rtrigger');
        await capture('spanishPlaylist', '71993be5c162f16e53a597f92ea5f9a52d23a8944231cb6778303dea38363ac9');
        await press('rtrigger');
        await capture('spanishBrowse', '9ac8ca6c740ed3fbc6e12c0f4ada3eeba1bae20bbd6660f62db7a2d51538fff1');
        // The second track is a ten-minute tone. Confirm both the
        // translated controls and the unchanged ASCII song name.
        await press('right');
        await press('down');
        await press('cross');
        await checkTone();
        await openPlayerFromBrowse();
        await capture('spanishPlaying', 'a2aed51c81e171bf7ece019bf80bc3ed08e28a71fc062e48e3931af9c0134b06', 'progress');
        await press('cross');
        await capture('spanishPaused', 'f43750a3927dc885f3273f514ca71b57364d3dccedf07ccf26e079d5c92be471', 'progress');
        await press('ltrigger');
        await capture('spanishRoot', '7db9d104894cd3f915ce28b4c9b2d62b8587a8670eb76d4b05226e11efaec256');
        await press('right');
        await capture('spanishDelay', 'a28f6b5fbeb2157f346c7878fec5bf840d0261572927463dc5d0f9980b1e83b6');
        await press('circle');
        // Verify that the longer Spanish descriptions fit beside Actual.
        for (const key of ['down', 'right']) await press(key);
        await capture('spanishPlayback', '53edb83e51e2d0599e9fdc5646143c6936837ea72c4c40dd555a28552cc7b08f');
        for (const key of ['circle', 'up']) await press(key);
    } else {
        await press('ltrigger');
    }
    // Two steps from Display reach Language. The last row now opens HOLD.
    // Confirm a change in English and check that Spanish restores it.
    for (let i = 0; i < 2; ++i) await press('down');
    const row = await capture(restored ? 'idioma' : 'language', restored
        ? '203c0db6fc9f8d68a967d5f47167070449fb3108d110f64a95e31e095226da0e'
        : '2edd455461dc40aa09c99aa1452dee8b74a490ad0d93b105533a5edfa70951bf');
    await press('down');
    const last = await capture('holdCategory', restored
        ? 'ce1ea409b8988f6eaaff343eb38bb8f07a1dd777fa74e6387283b2211aa40d43'
        : 'b13eea9d867bc84020d93d036fb07a7813dbf6e879b0e96721f69a2578ab5ea1');
    await press('down');
    await capture('lastCategory', last);
    await press('right');
    const hold = await capture('holdChoices', restored
        ? 'c4255e316bc5b805d505ae048804b311ed1b8f3ee9c724810159b7d8912c859c'
        : '37524588c95e1b1dd63516033ca42bd177cf5960196181c09b9a2b64ab71f4d7');
    await press('right');
    await capture('powerChoices', restored
        ? 'c76d41ab387e7b82aafe17be015bd822d851694cf913f5b4d150c9e54db95667'
        : '90d264519c33aa9696ea90c69b88e0a710c92730f3cd6fba54ca99cff8b91fc4');
    await press('up');
    await press('left');
    await capture('powerCancelled', hold);
    for (const key of ['right', restored ? 'up' : 'down', 'cross', 'down', 'right']) await press(key);
    await capture('soundChoices', restored
        ? '3dd0562e87aa994c8222baddf6a857a7864da7924f44cb0fdf3ff7ea987a226d'
        : '7dfadd1565307718a19c26355e981881b69932e2ccf19bb358a711af7e9dbece');
    await press(restored ? 'up' : 'down');
    await press('right');
    await capture('newHold', restored
        ? '07b987ffe637ff5c109de894fb068fc1119917b06bf46a841e6437daa5fd996f'
        : '32923b8422c2cffcc17fddc550e1babf276f1fd33ca5c87514fdb36777808a28');
    const holdFile = folder + 'hold.ini';
    assert.equal(existsSync(holdFile) ? readFileSync(holdFile, 'utf8') : null,
        restored ? '[hold]\npower_ms=2000\nvolume_keys=ignore\n' : null);
    await press('circle');
    await capture('backToHold', last);
    await press('up');
    await capture('backToLanguage', row);
    await press('right');
    if (!restored) {
        await capture('systemDefault', '4ee54bf440b52b39dc8025cda0a99461de45b5e50b26d804c506f609905836d6');
        await press('down');
        await press('down');
        await capture('previewSpanish', '86141c2208ac9677446ee6c9dc939f107a6c401024992f912919ae3576e7879e');
        await press('left');
        await capture('cancelSpanish', row);
        await press('cross');
        await press('down');
        await press('down');
        await press('cross');
        await capture('appliedSpanish', '203c0db6fc9f8d68a967d5f47167070449fb3108d110f64a95e31e095226da0e');
    } else {
        await capture('currentSpanish', 'a857f748dfbb9140b15c3a74d6d350147760387a0c907f76191d291b8edf4558');
        await press('up');
        await press('right');
        await capture('explicitEnglish', 'eb797e9f595e78ee84f67d1761a181417ed015860f74cbc330cb3bebd2ddaf52');
        await press('right');
        await press('up');
        await press('cross');
        await capture('systemAgain', '2edd455461dc40aa09c99aa1452dee8b74a490ad0d93b105533a5edfa70951bf');
    }
    assert.equal(existsSync(path) ? readFileSync(path, 'utf8') : null, before);
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(holdFile, 'utf8'), restored
        ? '[hold]\npower_ms=1000\nvolume_keys=accept\n'
        : '[hold]\npower_ms=2000\nvolume_keys=ignore\n');
    assert.equal(readFileSync(path, 'utf8'), '[language]\nchoice=' + (restored ? 'system' : 'es') + '\n');
    assert.equal(readFileSync(folder + 'display.ini', 'utf8'), '[display]\nreturn_seconds=15\n');
    console.log('PASS', process.argv[3], 'applied on screen and saved on exit');
}


/**
 * Check mixed sections, thumbnails and a queue that crosses two albums.
 * The order starts with Live even though Album sorts first. Both songs
 * have the same name, so the changing cover is evidence of the parent.
 * Save the same row twice, reopen it, then check that nested and root
 * playlists preserve the old text when adding another song.
 * @returns {Promise<void>} Rejects if a list starts playback or loses a row.
 */
async function checkPlaylists() {
    await press('rtrigger');
    // Check the permanent overlay independently of Classic's solid colors.
    const menuPage = readFileSync(theme + 'menu_a.rgb565');
    const actual = await request('memory.read', {address: 0x040dc000, size: 128 * 1024});
    assert.ok(Buffer.from(actual.base64, 'base64').equals(menuPage));
    const mixed = await capture('mixed', '2d6faa7701df8cfb9f4e7ea488df77af44b94cc2ca08fccc676da1009959033a');
    await press('cross');
    await capture('mixSongs', '32474d47d4dc4d43c7ede0b45efeec637efb61589694fc70f2c7808f026d68d8');
    assert.equal(outputs().length, 0);
    await press('left');
    await capture('mixedAgain', mixed);
    await press('down');
    // Work.m3u now has its own selected badge below Walk.M3U8.
    await capture('shortExtension', '7da2019d9e736f5bd5b104677fc36078f839ca3d49a4a093f99f59adc9b67e27');
    await press('down');
    await capture('firstAlbum', '3ef74b31a63e900d5f7f7cdc9945b63faccb76919fe5b3e1009dece5b982b9b7');
    // START offers Add first, then Create. The shoulder press must stay
    // inside the modal. A second creation should propose number 02.
    const music = process.argv[2] + '/.ppsspp/MUSIC/';
    const created = music + 'Playlist 01.m3u8';
    await request('input.buttons.send', {buttons: {start: false}});
    await press('start');
    await press('ltrigger');
    await capture('albumOptions', 'f5ea9d13da003e710a759674c9bab247650a3b024a822a3292790045fa3b1026');
    await press('down');
    await press('cross');
    // The debugger sees the plain dark surface under the native
    // keyboard. Finish without typing to choose Playlist 01 directly.
    const keyboard = await capture('keyboard', 'cbb34fe07d029d0168aa50f3bf43f1dda56c236ca55b3587dc9e8c8ecf2fc58f');
    await press('start');
    const saved = await capture('created', 'b10d62798ebbb8179e3b8d944d7f338cf5f4684f385b2bfa7cccb9aa69ee35c1');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n');
    // A new mix has no rows. Opening it should never tell the
    // listener to add music to the card or to restart the player.
    await press('cross');
    await capture('emptyMix', 'c81c555096fb1f1e1c52414ec169c73cd06d07c9d7077db37a9b5f6e53c9ed64');
    assert.equal(outputs().length, 0);
    await press('circle');
    // Browse supplies the first entry. Cancelling must leave just the
    // header. Two deliberate confirmations must produce two full lines.
    for (const key of ['rtrigger', 'right', 'start']) await press(key);
    const actions = await capture('songActions', '0e0e84edba7e7def5d038c5c7c18ad919143681101546418d47bdb1574977655');
    await press('cross');
    await capture('picker', 'b52caaf123aa75d63b2fa6ba83a4d06e293324daa8d4db919256cab8b4d7ba54');
    await press('circle');
    await capture('songBack', actions);
    await press('circle');
    const entry = 'Album/First song.mp3\n';
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n');
    for (let copies = 1; copies <= 2; ++copies) {
        await press('start');
        await press('cross');
        await press('cross');
        assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + entry.repeat(copies));
    }
    // Reopen the result. The second row must use its real album path
    // even when copying from a playlist back into the same playlist.
    for (const key of ['ltrigger', 'cross', 'down']) await press(key);
    await capture('repeatRows', 'a569a43f67341edde8724f4513c55714d946bd1ca8efc28d14142fc484babe8c');
    await press('start');
    await press('cross');
    await press('cross');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + entry.repeat(3));
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('start');
    await capture('options', '9f5c4cabe3c03ee8a8b376e60e28695e3262fe4b6983123bc7bd9b57a637261d');
    await press('down');
    await press('cross');
    await capture('secondKeyboard', keyboard);
    // PPSSPP uses Circle as backspace inside its keyboard. Submit
    // another blank name, check the increment and remove the new mix.
    await press('start');
    const second = music + 'Playlist 02.m3u8';
    await delay(400);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n');
    for (const key of ['start', 'down', 'down', 'down', 'cross', 'down', 'cross', 'up']) await press(key);
    await capture('firstAgain', saved);
    assert.ok(!existsSync(second));
    // Cross defaults to Cancel. Only a deliberate second Down can
    // approve deletion, and the original two mixes must survive it.
    for (const confirm of [false, true]) {
        await press('start');
        await press('down');
        await press('down');
        await press('down'); // Pass Shuffle to reach Delete.
        await press('cross');
        await capture(confirm ? 'confirmAgain' : 'cancel', '4f09d16f4f43c5ed61c833f094b8f83881f57ec08cf7c44976247bc57ebe52f1');
        if (confirm) await press('down');
        await press('cross');
        await capture(confirm ? 'restoredMix' : 'kept', confirm ? mixed : saved);
        assert.equal(existsSync(created), !confirm);
    }
    assert.ok(existsSync(music + 'Mixes/Walk.M3U8') && existsSync(music + 'Work.m3u'));
    await press('down');
    await press('down');
    await press('right');
    await request('input.buttons.send', {buttons: {start: true}});
    await delay(100);
    await press('circle'); // Dismiss the destination list while START stays down.
    await capture('playlistTracks', '1ebbec9d17f1ab33d7a595edcc2fea7d3984ea660fe72086f939c5cbc0998410');
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('up');
    await press('up');
    await press('cross');
    await press('cross');
    await checkTone();
    await press('ltrigger');
    await capture('liveCover', '0f404acbf8d2a524329ebfb1c06ff8f14903d85cfb94d43c1984f0ced7fc4cfc', 'progress');
    await press('right');
    await checkTone();
    await capture('albumCover', 'fa8d5a69c3b7379dedccc9e4d6803ed60cd544b67b1d48aac1432864736400a2', 'progress');
    await press('right');
    await checkTone();
    await capture('repeatCover', '5db549dc64e5a33c472a451b1995782b067744d40ee0ed18f16333e2510c2042', 'progress');
    // The first and third lines are the same file. Opening the paused
    // shortcut should highlight the third without sending any new samples.
    await press('cross');
    const quiet = outputs().length;
    await press('rtrigger');
    await press('circle');
    await press('up');
    await capture('pinnedMix', 'f30b32eede06d5c086ff6956d75713ba364d61fd3f7eda688fe911c66f1bef6e', true);
    await press('cross');
    await capture('currentMixSong', 'a233a5909f17a5fa140f0689ed00043e5b206d71d9a4d3bb498a7b60bf1f4c9d', true);
    assert.equal(outputs().length, quiet);
    assert.equal(releases(), 2);
    // Work is a one-song mix. After the last note its regular row stays
    // available, while Now Playing and its shortcut both disappear.
    await press('circle');
    await press('down');
    await press('down');
    await press('cross');
    await press('cross');
    for (let i = 0; i < 100 && releases() < 4; ++i) await delay(50);
    assert.equal(releases(), 4);
    await press('circle');
    await capture('mixEnded', '7da2019d9e736f5bd5b104677fc36078f839ca3d49a4a093f99f59adc9b67e27');
    await press('ltrigger');
    await capture('emptyAfterMix', emptyPlayer);
    // The same selection in Browse can add to either file type.
    // Check the original BOM, comments and line endings byte for byte.
    await request('input.buttons.send', {buttons: {start: false}});
    await press('circle');
    const nested = music + 'Mixes/Walk.M3U8';
    const before = readFileSync(nested, 'utf8');
    for (const key of ['down', 'start', 'cross', 'cross']) await press(key);
    const next = 'Album/Test tone.mp3\n';
    assert.equal(readFileSync(nested, 'utf8'), before + '../' + next);
    for (const key of ['start', 'cross', 'down', 'cross']) await press(key);
    assert.equal(readFileSync(music + 'Work.m3u', 'utf8'), entry + next);
    // Creating from a song must include that song immediately.
    for (const key of ['start', 'cross', 'down', 'down', 'cross']) await press(key);
    await capture('createWithSong', keyboard);
    await press('start');
    await delay(400);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    // Start the single saved tone and keep Cross down until START
    // opens its menu. In turbo mode a gap can trigger an idle fade.
    for (const key of ['ltrigger', 'up', 'up', 'cross']) await press(key);
    await request('input.buttons.send', {buttons: {cross: true}});
    await delay(350);
    await checkTone();
    const beforeAdd = outputs().length;
    await request('input.buttons.send', {buttons: {start: true}});
    await delay(150);
    await request('input.buttons.send', {buttons: {cross: false}});
    // Let the game sample the release before confirming the destination.
    await delay(150);
    await press('cross');
    await press('cross');
    // Now Playing comes first. Its extra copy stays in memory.
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    assert.ok(outputs().length > beforeAdd && releases() === 4);
    // The source still shows one song. Only the shortcut has two.
    await press('square');
    const original = await capture('unchangedMix', null, true);
    for (const key of ['circle', 'up', 'cross']) await press(key);
    const extended = await capture('extendedShortcut', null, true);
    assert.notEqual(original, extended);
    // Export the private order as a new list with the default name.
    await request("input.buttons.send", {buttons: {start: false}});
    for (const key of ['circle', 'start', 'down', 'down', 'cross']) await press(key);
    await capture('copyKeyboard', keyboard);
    await press('start');
    await delay(400);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(2));
    // Return to the shortcut. Cancel protects the one-song file, then
    // a second visit deliberately replaces it with both copies.
    for (const key of ['up', 'up', 'start', 'down', 'down', 'down', 'cross', 'cross', 'cross']) await press(key);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next);
    for (const key of ['start', 'down', 'down', 'down', 'cross', 'cross', 'down', 'cross']) await press(key);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2));
    assert.equal(releases(), 4);
    // Album and Browse folder insert the same three direct songs.
    // The queue is paused throughout. An export preserves both repeats.
    const album = entry + next + 'Album/Very short.mp3\n';
    for (const key of ['down','down','down','down','down','start','cross','down','cross']) await press(key);
    await delay(250);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2) + album);
    for (const key of ['rtrigger','left','start','cross','down','cross']) await press(key);
    await delay(250);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(2) + album.repeat(2));
    // Append a whole saved list to the queue, then save it to a different file.
    for (const key of ['ltrigger','up','up','up','up','start','cross','cross']) await press(key);
    await delay(300);
    for (const key of ['up','start','down','down','down','cross','down','cross','down','cross']) await press(key);
    await delay(300);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(4) + album.repeat(2));
    assert.equal(releases(), 4);
    // Remove only occurrence 3 from the saved eight-song mix.
    for (const key of ['down','cross','down','down','start']) await press(key);
    await capture('removeActions', null, true);
    for (const key of ['down','cross']) await press(key);
    await delay(300);
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + next.repeat(3) + 'Album/Very short.mp3\n' + album);
    // Remove a different occurrence from the queue. The song remains paused.
    for (const key of ['circle','up','cross','down','start','down','cross']) await press(key);
    await capture('shorterQueue', null, true);
    assert.equal(releases(), 4);
    // Remove the current row. The next tone must actually play.
    for (const key of ['up','start','down','cross']) await press(key);
    await delay(350);
    await checkTone();
    await press('square');
    await capture('nextAfterRemoval', null, true);
    assert.equal(readFileSync(second, 'utf8'), '#EXTM3U\n' + next.repeat(4) + album.repeat(2));
    assert.doesNotMatch(log(), /Bad memory access/);
    console.log('PASS playlist order, mixed albums and repeated song');
}


/**
 * Open the same 01:58 bookmark under each playback preference.
 *
 * Restart the last song, open an empty queue and restart the whole list. A silent trip through Settings
 * must leave both the saved path and its clock intact.
 * @returns {Promise<void>} Rejects on a wrong screen or saved choice.
 */
async function checkStartup() {
    const mode = process.argv[3];
    const store = process.argv[2] + '/store/';
    const file = store + 'playback.ini';
    const before = readFileSync(store + 'session.ini', 'utf8');
    assert.match(before, /seconds=118/);
    const states = {
        'settings-begin': ['b291febb485b2566d6795b9936e8d5e0898cd7ec65cdcae55dd27c58ae6516a2', 'empty', ['down']],
        'settings-empty': [emptyPlayer, 'first', ['up', 'up']],
        'settings-first': ['3d5f0e405c0a47008f38c3506e7b207691d75a70ee75050f9edfbdbf6dd43dbf', 'beginning', ['down']],
    };
    const [expected, choice, steps] = states[mode];
    await capture(mode, expected);
    for (const key of ['ltrigger', 'down', 'cross', ...steps, 'cross']) await press(key);
    // After confirmation, the full phrase must also fit on the root row.
    const applied = {
        first: '20a73c7236da8a8c1b885c2c8324bf9ded75a6d55904ac7b7729d45dda0c6a98',
        beginning: '415477c5ccf96b4a237378b60ccbfe397600e1f24c540b4812520841364fbd2e',
        empty: '30ab659c20a01985e93c9987ff15003d3e7eaca978d5408a5fe555d29dfc9c3e',
    };
    await capture('applied-' + choice, applied[choice]);
    assert.equal(outputs().length, 0);
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(file, 'utf8'), '[playback]\nstartup=' + choice + '\n');
    assert.equal(readFileSync(store + 'session.ini', 'utf8'), before);
    console.log('PASS', mode, 'to', choice);
}

/**
 * Follow one private queue through a shuffle, an exit and a natural wrap.
 *
 * A and B are real disposable playlists. Changing both must leave the
 * playing tone alone. On relaunch, play the final short song and listen
 * for the first tone again. Select Repeat song through the shortcut. On
 * the third launch, skip once and check that row 2 survives two endings.
 * Turn repeat off in Spanish and check the new bookmark.
 * @returns {Promise<void>} Rejects on a restart, lost row, bad save or failed wrap.
 */
async function checkShuffle() {
    const root = process.argv[2];
    const bookmark = root + '/store/session.ini';
    const music = root + '/.ppsspp/MUSIC/';
    const before = readFileSync(bookmark, 'utf8');
    const single = process.argv[3] === 'shuffle-one';
    const restored = single || process.argv[3] === 'shuffle-restore';
    await request('input.buttons.send', {buttons: {start: false}});
    await delay(500);
    if (single) {
        assert.match(before, /^loop=one$/m);
        await capture('repeatOnePlayer', '4944287b05a826107a801086799bf38521c74acc981871538a18766549e91612');
        for (const key of ['start', 'down', 'cross']) await press(key);
        await capture('repeatSpanish', '7b099ad72f03f7ae97f417b7851256c441ab2f0af9b873511749c86df979cf2d');
        // Preview Off, then cancel back to the parent without applying it.
        for (const key of ['up', 'up', 'circle', 'start', 'cross', 'right']) await press(key);
        // Moving off the tone releases it once. Wait for two more clean
        // endings. With repeat disabled this would have reached row 4.
        for (let i = 0; i < 200 && releases() < 3; ++i) await delay(100);
        assert.ok(releases() >= 3, 'Repeat song failed to replay the short track');
        await press('square');
        for (const key of ['start', 'down', 'cross', 'up', 'up', 'cross']) await press(key);
        await capture('repeatOffPlayer', null);
    } else if (!restored) {
        const original = readFileSync(music + 'A.m3u8', 'utf8');
        await press('cross');
        await checkTone();
        const playing = outputs().length;
        for (const key of ['start', 'cross', 'start', 'down', 'cross', 'down', 'cross']) await press(key);
        assert.ok(outputs().length > playing && !releases(), 'Queue edits restarted playback');
        await press('cross');
        await capture('shuffledPlayer', null, 'progress');
        await press('rtrigger');
        await capture('loopHeading', null, true);
        assert.equal(readFileSync(music + 'A.m3u8', 'utf8'), original);
        for (const key of ['up', 'down', 'start', 'down', 'down', 'cross']) await press(key);
        await capture('shuffleConfirm', null);
        await press('cross');
        assert.equal(readFileSync(music + 'A.m3u8', 'utf8'), original);
        for (const file of ['A.m3u8', 'B.M3U']) {
            for (const key of ['start', 'down', 'down', 'cross', 'down', 'cross']) await press(key);
            const expected = file === 'A.m3u8'
                ? '\ufeff#EXTM3U\r\nAlbum/Test tone.mp3\r\n#keep\r\nmissing.mp3\r\n#EXTINF:1,Short\r\nSolo.mp3'
                : 'Album/Test tone.mp3\nSolo.mp3\n';
            assert.equal(readFileSync(music + file, 'utf8'), expected);
            await press('down');
        }
        assert.equal(readFileSync(bookmark, 'utf8'), before);
    } else {
        // The restored shortcut is first. Its final song lasts at most six seconds.
        await press('rtrigger');
        await capture('restoredLoop', 'abb5c8eeba6e1cdc7c16a726f1ffe6d4969f600be685ca4b901480c182abaebe');
        for (const key of ['up', 'cross', 'down', 'down', 'down', 'cross']) await press(key);
        for (let i = 0; i < 150 && !releases(); ++i) await delay(100);
        await delay(350);
        assert.equal(releases(), 1);
        await checkTone();
        for (const key of ['circle', 'start', 'down', 'cross']) await press(key);
        await capture('repeatPicker', null, true);
        await press('down');
        await press('cross');
        await capture('repeatOneHeading', null, true);
    }
    await request('input.buttons.send', {buttons: {select: true}});
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    const after = readFileSync(bookmark, 'utf8');
    assert.equal(after.match(/^loop=(.*)$/m)?.[1], single ? undefined : restored ? 'one' : '1');
    assert.ok(after.includes(single ? 'position=2\n' : 'position=1\n'));
    assert.match(after, /item001=ms0:\/MUSIC\/Album\/Test tone\.mp3/);
    const paths = text => text.split('\n').filter(line => line.startsWith('item')).map(line => line.slice(8));
    assert.deepEqual(paths(after).sort(), paths(before).sort());
    if (restored) assert.deepEqual(paths(before), paths(after));
    console.log('PASS', process.argv[3], 'queue order, playback and independent saves');
}

/**
 * Inspect a tagged mono MP3 in Browse and a stereo FLAC in a saved mix.
 * The fourth song starts later to prove that scrolling and cancelling
 * another file's details leave the original audio channel in use.
 * @returns {Promise<void>} Resolves after a missing file also leaves playback alone.
 */
async function checkDetails() {
    await request('input.buttons.send', {buttons: {start: false}});
    // On a fresh Spanish launch inspect the long CBR song from its album.
    // The private MP3 from the first run has already been removed.
    if (process.argv[3] === 'details-es') {
        for (const key of ['ltrigger', 'down', 'cross', 'down', 'down', 'start', 'down', 'cross']) await press(key);
        await capture('datos', '6c07b9ab2661319b24e9e91cdb507ec752c159206bafce984ecf1cc3ddf85b67');
        for (let row = 0; row < 6; ++row) await press('down', true);
        await capture('sonido', 'a5f0dd2176f6380e457587d00343933e12239663c9c2c836c219039825e37f65');
        assert.equal(outputs().length, 0);
        return;
    }
    for (const key of ['right', 'down', 'start', 'down', 'cross']) await press(key);
    const credits = await capture('credits', '009674c0ecda33d8798527659e4c8b2f16f6952f55e9f90679bd4d6dc5f8a22e');
    for (let row = 0; row < 11; ++row) await press('down', true);
    await capture('technical', 'ed69dec0c0829218eb356d1bffef8643d19d0312c4ef3554ddd3d76c43ab9395');
    for (let row = 0; row < 8; ++row) await press('down', true);
    await capture('filename', null);
    for (const key of ['circle', 'cross']) await press(key);
    await capture('sameCredits', credits);
    assert.equal(outputs().length, 0);
    // The fourth row is the long tone. The first mix contains only the
    // two inspected files. The playing queue adds a shortcut above it.
    for (const key of ['start', 'down', 'down', 'cross']) await press(key);
    const before = outputs().length;
    assert.ok(before > 0);
    for (const key of ['ltrigger', 'down', 'cross', 'start', 'down', 'down', 'cross']) await press(key);
    await capture('mixCredits', '12d718075b625cc211a2ce329afb4b42cb4f6e786066fad3f40d7ad988d7d22e', true);
    for (let row = 0; row < 6; ++row) await press('down', true);
    await capture('mixAudio', 'c2a060b477b7238948a40d866d1722e614735f6e03f4858cc2b9821b2da04f1c', true);
    // Close and request the next entry promptly. A previous read must
    // never provide its labels to a later selection.
    for (const key of ['start', 'start', 'down', 'down', 'cross', 'start',
                       'down', 'start', 'down', 'down', 'cross']) await press(key, true);
    await capture('nextCredits', '29878a8ee32bfaa863ecd6648455c9b76a71b91521d1a8020f34e0a0e0822bf7', true);
    await press('circle');
    unlinkSync(process.argv[2] + '/.ppsspp/MUSIC/Album/Info.mp3');
    await press('cross');
    await capture('missingInfo', '759265994ab39d95c184df57ed07136df2ba2747c11a09998e1938dc0ae3b617', true);
    assert.ok(outputs().length > before);
    assert.equal(releases(), 0);
}

/**
 * Reopen one private card across six launches. The second scan changes
 * names without changing counts. The third must avoid writing and the
 * oversized fourth must keep the previous list readable and playable.
 * @returns {Promise<void>} Resolves after checking both disk and screen.
 */
async function checkLibrary() {
    const root = process.argv[2], mode = process.argv[3];
    const cache = root + '/cache/library.dat';
    const original = mode === 'library';
    const repair = mode === 'library-repair';
    await press('rtrigger');
    const expected = original ? '075f8c16e3f355d95f383c7bb6cfe5fdcd177c63059c5548780c7cfa5ec61a8e'
        : repair ? '1f7499cf31ad2fe8785393cabc3fbbd17d4435b120d06f2205eecb87770c0fa8'
        : 'e50fe81291f067643423e2db4aee8a895e5d693a118c5472740fde2783c31c65';
    await capture(mode, expected);
    const index = JSON.parse(execFileSync('python3', ['-B', 'scripts/inspect-library.py', cache]));
    // FAT short names can come back in uppercase even when the host
    // uses lowercase. Require the new stem and extension either way.
    assert.deepEqual(index.playlists.map(name => name.toLowerCase()),
                     ['ms0:/music/' + (original ? 'a.m3u8' : 'b.m3u')]);
    const albums = ['ms0:/MUSIC/Eve'];
    if (!repair) albums.push('ms0:/MUSIC/' + (original ? 'Old' : 'New'));
    assert.deepEqual(index.albums, albums);
    if (mode === 'library-same' || mode === 'library-full') {
        const saved = Number(readFileSync(root + '/stamp', 'utf8'));
        assert.equal(Math.floor(statSync(cache).mtimeMs / 1000), saved);
    }
    if (mode === 'library-backup') assert.ok(!existsSync(root + '/cache/library.bak'));
    if (mode === 'library-full') {
        // A partial replacement would have inserted hundreds of empty mixes.
        // Open the first saved entry and play its song from the cached list.
        await press('cross');
        await capture('cachedSongs', 'c24ba08ee2d96d68a76f5c5a49801a69a22ccd2e92839c9aaef80027554282cb');
        await press('cross');
        assert.ok(outputs().length > 0);
    }
    console.log('PASS', mode, index.playlists, index.albums);
}

/**
 * Verify a missing controls file, Japanese confirm/back and a bad list
 * section beside a valid player swap. Each launch starts on a silent
 * bookmark so navigation must leave the audio channel unopened.
 * @returns {Promise<void>} Resolves after the mapped Play key starts audio.
 */
async function checkControls() {
    const mode = process.argv[3];
    const circle = mode === 'controls-circle';
    const confirm = circle ? 'circle' : 'cross';
    const back = circle ? 'cross' : 'circle';
    const file = process.argv[2] + '/store/controls.ini';
    const original = readFileSync(file);
    await capture(mode + 'Player', circle ? '28cb587d19367dba6dc841503608237e97584cc09ae2a197d923063a8b7534c3'
        : mode === 'controls-conflict' ? 'f2aa39d96f7afbdd84bbe41ae73142766a57a153f9b8ac7dd68e8a28fbbe6bb1'
        : '1da71e7391692d152f1e7dfb9aa790467cca50861b5dbb6386165dae19f6372c');
    await press(back);
    // A restored bookmark also reopens its album. Go to the parent
    // first so Confirm must open a folder before it can play a song.
    await press(back);
    await press(confirm);
    await capture(mode + 'Songs', circle ? 'dbc62da17883e408361c878fd0663a6d292637c17d9b9ff886bf8ac8918e0620'
        : '440e76befd5cb44ec68cfd2d457f7bd0e6688bf24da7697a0c71e89801359bc0');
    await press('start');
    await capture(mode + 'Menu', circle ? '3e7dde51b5d26c5d69a77a961f945a96697abb29d125ca0961e427fd49897cb8'
        : 'f269a6840316d7322fce5601f1e1518855fe47779b1a81f4d3d11b638c2c867b');
    await press(back);
    await press(back);
    await capture(mode + 'Root', circle ? '06e607a2ace4260e2fb8ae76c41f07c224f702a50d85ef847eeaab1be69523a3'
        : '87abe9dc65a974f7589804ee14e74c337f54be7f533e24d31fe70d8d469ff86d');
    await press('rtrigger');
    await press(confirm);
    await capture(mode + 'Settings', circle ? 'd213c52b53fa74bf4ba66182045bb6629ca3dc3d3dfc0e28dc0de6695c7d118e'
        : '38892e1f7754dee0806933aa4a78f06d37ad732e6778720c22819ee93bcb83de');
    await press(back);
    await press('rtrigger');
    assert.equal(outputs().length, 0);
    await press(mode === 'controls-conflict' ? 'square' : confirm);
    assert.ok(outputs().length > 0);
    assert.deepEqual(readFileSync(file), original);
    console.log('PASS', mode, 'navigation, prompts and playback');
}
