// Check native playback in PPSSPP using a piano recording, generated tones and a broken file.
// Update the screen references when the browser layout changes.
import {writeFileSync, copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, statSync, unlinkSync} from 'node:fs';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { on, once } from 'node:events';
import { setTimeout as delay } from 'node:timers/promises';

const socket = new WebSocket('ws://127.0.0.1:28701/debugger', 'debugger.ppsspp.org');
await once(socket, 'open');

// Some scenarios keep SELECT down to inhibit the idle fade. A tap
// must leave that key exactly as the scenario supplied it.
let selectHeld = false;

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
    const longRead = ['tabs', 'playlists', 'exit'].includes(process.argv[3]) || process.argv[3].startsWith('library') || process.argv[3].startsWith('controls')
        || process.argv[3].startsWith('settings') || process.argv[3].startsWith('resume');
    const timeout = longRead && event === 'memory.read' ? 45000 : 6500;
    const messages = on(socket, 'message', { signal: AbortSignal.timeout(timeout) });
    // Remember only explicit SELECT changes. Sending Up alone leaves it alone.
    if (event === 'input.buttons.send' && fields.buttons.select !== undefined)
        selectHeld = fields.buttons.select;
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
// A damaged install should use Classic for every sheet, even with
// a warm cache from a previously successful launch of the chosen theme.
const designRun = /^library-(dark|schwarzwalder|schwarzwalder-black)-(en|es|fallback)$/.exec(process.argv[3]);
const requestedTheme = designRun?.[1] === 'dark' ? 'dark_mode' : designRun?.[1].replace('-', '_');
const activeTheme = process.argv[3] === 'library-picker-reload' ? 'schwarzwalder_black' :
                    designRun && designRun[2] !== 'fallback' ? requestedTheme : 'classic';
const theme = process.argv[2] + '/themes/' + activeTheme + '/';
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
    // Turbo can turn a short host delay into seconds of PSP time. Pair
    // vertical taps with the unassigned SELECT to disarm auto-repeat.
    // A deliberate hold sends the direction alone outside this helper.
    const guard = (button === 'up' || button === 'down') && !selectHeld;
    const down = { [button]: true }, up = { [button]: false };
    if (guard) {
        down.select = true;
        up.select = false;
    }
    await request('input.buttons.send', { buttons: down });
    try {
        await delay(quick ? 65 : 130);
    } finally {
        await request('input.buttons.send', { buttons: up });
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
const albumView = 'af20a76359b779dda1c45b1f8b6a6670f1a5662fd4dde4fc452ba4bf0c896605';
const files = 'be8edb4d96e72ace7acab0ec5d099eff5daa4ae8497fe5ac53b7287ee8d2cb9f';
const browsing = '0f7b191372cf57e32134328713478faea0360f12d84b4ffea45e1113935dec7f';
const emptyPlayer = 'b8625a5bbd6441c9d6036ba4d78c1be8afdf1e8a08a7e109fe13496de6499353';
const replaced = 'f34e7d57ff2b44292bb0c530fc38181c15a3d72c2d266e6b65452196d3255064';
const unsupported = '63f44ac4ce06cf60e38ef06142f7114aab948cb43a6d7036f8ad84237f37721c';
const invalid = 'cb3f09ebcd54e0d98ec90aab6935211b70d53add3bf8d7785ba442728bdd0b7d';

/** @returns {number} Successful audio channel releases so far, or zero before the first. */
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
try {
    // The debugger socket can open before the CPU is ready on a cold boot.
    for (let attempt = 0; ; ++attempt) {
        try {
            await request('cpu.resume');
            break;
        } catch (error) {
            if (attempt >= 20 || error.cause?.message !== 'CPU not started') throw error;
            await delay(50);
        }
    }
    await delay(process.argv[3].startsWith("library") ? 950 : 350);
    // Turbo can advance five PSP seconds during a single debugger read.
    // Hold the unassigned SELECT on empty screens to keep the tab awake.
    // Restored queues test real inactivity and need no held button.
    // checkTabs releases the key to let the real PSP clock drive the fade.
    const restoredQueue = /^(controls|shuffle|resume|settings-(begin|time|first))/.test(process.argv[3]);
    if (!['demo', 'exit'].includes(process.argv[3]) && !restoredQueue && !process.argv[3].startsWith('library')) {
        await request('input.buttons.send', {buttons: {select: true}});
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
        await capture('fallbackRows', '194a601c9d459ec3416a904ead1e51bf7c7cba83adb6048bc2a2d51466c8a3b1');
        assert.doesNotMatch(log(), /codecs\/ffmpeg\.prx/);
        await press('cross');
        await openPlayerFromBrowse();
        // Now Playing uses the green symbol. Only the clock and bar move.
        await capture('fallbackPlaying', '2192e75b94cf226f4484bbd407c814bab17db51b91649aa95c3784dbc8f94a2d', 'progress');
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
    } else if (process.argv[3].startsWith('japanese')) {
        await checkJapanese();
    } else if (process.argv[3].startsWith('embedded-')) {
        await checkEmbedded();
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
        await capture('monoRows', '9483c5fa0639c7bf3be93669b72f85e24e8071f1d3a7c55ebed8640e03bc0cd0');
        const expected = [
            '1f37f15229709c95ec79d02450e35453dde02b13c214dc5d491a2e6712bfce80',
            '919dbbe5c76317b593e881b2b94b486d2603eda3378c32c153ed145aaba672bf',
            '06ebe592511eb50e7c1b4cf5b9c69dbfcbd3cafb3880b5f1c3eef2c150a6db32',
            'b6f4e85a1a4f9f936ce0d526bad154cacae8835990bc570f0cc91caf77a8a1df',
        ];
        for (const row of [1, 2, 3, 4]) {
            if (row > 1) await press('down');
            const start = log().length;
            await press('cross');
            await press('cross');
            await openPlayerFromBrowse();
            await capture('monoTrack' + row, expected[row - 1], 'progress');
            // The normal screenshot comparison masks the moving bar.
            // Check the fixed 03:00 total separately on the saved image.
            const total = execFileSync('magick', [process.argv[2] + '/monoTrack' + row + '.png',
                '-crop', '35x8+423+231', '+repage', '-depth', '8', 'rgb:-']);
            assert.equal(createHash('sha256').update(total).digest('hex'),
                         '8684b5100a4248310f3f3b69781812890c8c7ebc854d2839b7e79e383d7d1f3e',
                         'Missing 03:00 on row ' + row);
            assert.match(log().slice(start), /sceAudioSRCOutputBlocking/);
            await press('square');
            // Stop returns the two MP3 buffers. Match the same module
            // ID so another codec unloading cannot make the test pass.
            const part = log().slice(start);
            if (row <= 2) {
                const id = part.match(/sceKernelStartModule\(([0-9a-f]+),.*'YAPMP_MP3'/)?.[1];
                assert.ok(id && part.includes('0=sceMp3InitResource('));
                const closed = part.indexOf('0=sceMp3TermResource(');
                assert.ok(closed >= 0 && part.indexOf(id + '=sceKernelUnloadModule(' + id + ')') > closed);
            } else {
                // Mono Opus should never pay for an idle MP3 module.
                assert.doesNotMatch(part, /YAPMP_MP3|codecs\/mp3\.prx/);
            }
            await press('circle');
        }
        console.log('PASS mono and stereo MP3, mono Opus in Ogg and Matroska');
    } else if (process.argv[3] === 'opus') {
        // Rows 2 and 4 carry a 44.1 kHz Opus source. Check that label
        // on both screens while still requiring a 48 kHz audio channel.
        await capture('opusRows', '92fa33b189c8f09d69dd4881fbf1f5c3d68370dd3c77682d29fe5493485592da');
        const expected = [
            '6f49a08ce3654ab949c9e6d191469cc2cf5f422b766c461ee7d2e8b7c620a160',
            'd40630621f4cc5c637f639f530af6076a8511c8f21b4876b4d41a5c3027702b4',
            'b1edbb1370cdd734a7f8a9f00090a623a0206f48e7d53f4eec90e91f8cc65266',
            'f4b12d47e4dc87bbe91362cda5ddea1b2be48da5807dc295f1053de1e9527b30',
            'd20f2911512b12b9864d77409b5ea43853f21f77a853ba74e5430176eb137d67',
            'dd1c9e182e555f5a09d193baee0bb292affe141f57c6408c6356f3e7a1a8caf8',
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
        await capture('atracRows', '670012597c37a4fa8752e67083be727a9f8c6ddd1eb61ea52f8aec53dd22e355');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/at[13]\.prx/);
        // Each container has one of each generation, with identical packets.
        for (const [index, pairs] of [1024, 2048, 1024, 2048, 512, 512].entries()) {
            const start = log().length;
            await press('cross');
            await openPlayerFromBrowse();
            await capture('atrac' + index, index === 5
                ? '0c1605dcf7ec5136758c973d774fc737daf6779afa1cf16dbb3913efe813c3b6' : null, 'progress');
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
    } else if (['aac-main', 'aac-ltp'].includes(process.argv[3])) {
        // Browse must identify Main or LTP from the file without loading FAAD2.
        await capture('mainRows');
        assert.doesNotMatch(log(), /main_decode|YAPMP_Main/);
        for (const [row, hz] of [44100, 48000, 44100, 48000].entries()) {
            const before = log().length;
            await press('cross');
            await press('cross');
            await openPlayerFromBrowse();
            if (!row) await capture('mainStereo');
            const part = log().slice(before);
            assert.match(part, /sceKernelLoadModule\(.*codecs\/aac_main\.prx/);
            assert.doesNotMatch(part, /PSPlayerAAC|YAPMP_HE2|YAPMPFFmpeg/);
            assert.ok(part.includes('00000000=sceAudioSRCChReserve(1024, ' + hz + ', 2)'));
            const worker = part.match(/(\d+)=sceKernelCreateThread\(main_decode, [^,]+, [^,]+, 65536,/);
            assert.ok(worker);
            const calls = [...part.matchAll(/00000400=sceAudioSRCOutputBlocking\(00008000, (\w+)\)/g)];
            assert.ok(calls.length > 10);
            const address = parseInt(calls.at(-1)[1], 16);
            const data = await request('memory.read', {address, size: 4096});
            const pcm = Buffer.from(data.base64, 'base64');
            // Each pair holds a signed left value then a signed right one.
            for (const ear of [0, 1]) {
                const values = Array.from({length: 1024}, (_, j) => pcm.readInt16LE(j * 4 + ear * 2));
                const cycles = values.filter((v, j) => v > 0 && values[j - 1] <= 0).length;
                const expected = ear && row < 2 ? 41 : 21;
                assert.ok(Math.abs(cycles - expected) <= 2 && Math.max(...values) > 1000);
                if (row >= 2) assert.ok(values.every((v, j) => v === pcm.readInt16LE(j * 4)));
            }
            await press('square');
            await press('circle');
            assert.ok(log().slice(before).includes('0=sceKernelDeleteThread(' + worker[1] + ')'));
            console.log('PASS', process.argv[3], row + 1, hz, calls.length, 'blocks, pitch, channels and unload');
            await press('down');
        }
        const before = log().length;
        await press('cross');
        assert.doesNotMatch(log().slice(before), /sceAudioSRCOutputBlocking|main_decode|PSPlayerAAC/);
        await press('down');
        await press('cross');
        assert.match(log().slice(before), /PSPlayerAAC/);
        assert.match(log().slice(before), /00000400=sceAudioSRCOutputBlocking/);
        await press('square');
    } else if (process.argv[3] === 'he-aac') {
        await capture('heRows', 'c40797aba3557639412209e3253839e973d5750c14bdadb3d8b44452551b37dd');
        // Every HE packet gives two ordinary AAC blocks. Counting the
        // crossings of a known tone checks the clock independently of the UI.
        for (const [i, hz] of [44100, 44100, 48000, 48000, 44100, 48000, 48000].entries()) {
            const start = log().length;
            await press('cross');
            // Pause before changing tabs. At emulator speed the music
            // could otherwise advance to the next row during capture.
            await press('cross');
            await openPlayerFromBrowse();
            if (i === 1) await capture('heStereo', 'cbb34deaa1c41df7e3f0e8ef1503f464b623da47948db2488c21b584222f0031', 'progress');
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
            // Verify stereo v2 with a different pitch in each ear. Simply
            // copying the mono core into both slots must fail this check.
            if (i === 1 || i === 3) {
                const right = Array.from({length: 2048}, (_, j) => pcm.readInt16LE(j * 4 + 2));
                const high = right.filter((v, j) => v > 0 && right[j - 1] <= 0).length;
                console.log('HE stereo', hz, 'right cycles', high, 'peak', Math.max(...right));
                assert.ok(Math.abs(high - 880 * 2048 / hz) < 3 && Math.max(...right) > 1000);
                assert.match(part, /sceKernelLoadModule\(.*codecs\/he2\.prx/);
            } else {
                assert.doesNotMatch(part, /sceKernelLoadModule\(.*codecs\/he2\.prx/);
            }
            // Rows 5 and 6 have one recorded channel. The
            // speaker must get the same non-silent samples in both ears.
            if (i === 4 || i === 5) assert.ok(left.every((v, j) => v === pcm.readInt16LE(j * 4 + 2)));
            console.log('HE row', i + 1, hz, 'cycles', cycles, 'peak', Math.max(...left));
            assert.ok(Math.abs(cycles - 440 * 2048 / hz) < 2 && Math.max(...left) > 1000);
            await press('square');
            // Follow the exact thread ID through Stop. A second opening
            // must not inherit the first song's larger stack or event.
            const lifetime = log().slice(start);
            assert.match(lifetime, /sceKernelCreateThread\(psplayer_audio, [^,]+, [^,]+, 32768,/);
            const privateStack = lifetime.match(/(\d+)=sceKernelCreateThread\(he2_decode, [^,]+, [^,]+, 65536,/);
            if (i === 1 || i === 3) {
                const event = lifetime.match(/(\d+)=sceKernelCreateEventFlag\(he2_packets,/);
                assert.ok(privateStack && event);
                assert.ok(lifetime.includes('0=sceKernelDeleteThread(' + privateStack[1] + ')'));
                assert.ok(lifetime.includes('0=sceKernelDeleteEventFlag(' + event[1] + ')'));
            } else {
                assert.doesNotMatch(lifetime, /he2_decode|he2_packets/);
            }
            await press('circle');
            await press('down');
        }
        // Reject genuine 22.05 kHz LC without SBR. Recovery still needs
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
        if (vorbis) await capture('oggRows', '7913e522cf8eab8dc9903997212a2a9f88780dfeeb6a65097700d0733f0970ec');
        else await capture('aacRows', mono
            ? '25ad8195540bb975522478e50a280cb236cf39107bc9ee021eed0037ed6e9a23'
            : 'dad726c1cd62b50615539eb8455ab22b73a307520cf0b9da579c748ed0f3dd77');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/(?:aac|ogg)\.prx/);
        for (const hz of [44100, 48000]) {
            const start = log().length;
            await press('cross');
            await openPlayerFromBrowse();
            if (vorbis) await capture('ogg' + hz, hz === 44100
                ? 'e7fb0a9b89d959ddbd8aa355f822aa9f0a2cb44c67297dce093d1b7a1519efd0'
                : '7d0bc8a9fd320893e1d052364f52f6fbab8dc5b48c03a3ac9529865daeec4160', 'progress');
            else {
                // Both rates show AAC-LC. The mono references also
                // contain MONO. The untagged ADTS row uses its filename.
                const pictures = mono ? [
                    'b6740a4054f566e18d9b9e7714a0c8d14fb23712dbbe53531432e945e3d497fb',
                    '91db866efa3f61a5a3bd4960ca18caa5b985dc81a27160eede6983d5ba129562',
                    'bd6d8e3b30a4583798b4539ffb2b8418684fc76c688ed184b68a088bd97c858a',
                ] : [
                    'bff5aca72c9c668d4a96f4d30a46415407b10801cb885e107f0ca42ea8226b08',
                    'd651ccde2b676d0a6a63caf93a3b5069b0c95fb7328656757615fb2bc1cd93ff',
                    '9748133a273c966eefa82217c5679c5a101830105be490ef3aca8b0553efc084',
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
        // Model a file removed after a complete launch. AAC must never
        // receive the lossless packets even when FFmpeg cannot load.
        if (!vorbis) unlinkSync(process.argv[2] + '/codecs/ffmpeg.prx');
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
        await capture('wmaRows', 'a554867e720b3dab0bdb516ee4247e0a498c857226592e5cf050f22372614bc1');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/wma\.prx/);
        // A missing native service must leave each selected song in place.
        for (const rate of [44100, 48000]) {
            await press('cross');
            await openPlayerFromBrowse();
            await capture('wma' + rate, rate === 44100
                ? '6aecd583f7662d9cdc6f604863ebf687176bf4eafb603c21e25efd177743c993'
                : '79f38f5384452f1523078723275d90cc729819a4452204e240b69eee281f48dd');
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
        // Surround and 96 kHz must still be blocked. Float WAV and
        // unsigned WAV use the shared reader. FLAC keeps its own limits.
        const wav = process.argv[3] === 'wav';
        if (wav) await capture('wavLayouts', 'ea809b6c3e3dc38e3cf953b487cb298299f8f864b172f3f4fc65c129518cd4f0');
        else await capture('flacLayouts', '0e3149d1253ef1b2f6fc430d4f440fd53f0f52734f998fe8fc43398635a23ee8');
        assert.doesNotMatch(log(), /sceKernelLoadModule\(.*codecs\/flac\.prx/);
        const layouts = [
            [44100, 8192, -16384], [48000, -16384, -16384], [44100, 8192, 8192],
            null, wav ? [44100, 8192, -16384] : null, null, [48000, 8192, -16384],
        ];
        // The stored unsigned byte 160 becomes (160 - 128) × 256 in both ears.
        if (wav) layouts.push([48000, 8192, 8192]);
        // Direct WAV should still work after rejecting the unsupported clock.
        for (const [i, layout] of layouts.entries()) {
            if (i) await press('down');
            const start = log().length;
            await press('cross');
            const part = log().slice(start);
            // Only the two WAV variants need to load FFmpeg. A failed
            // header check must never send a broken file to the fallback.
            if (wav) assert.equal(/sceKernelLoadModule\(.*codecs\/ffmpeg\.prx/.test(part), i === 4 || i === 7);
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
        console.log('PASS', process.argv[3], wav ? 'direct and FFmpeg PCM' : '16 and 24 bits', 'stereo, mono, rejected layouts and recovery');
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
    } else if (['controls-remap', 'controls-reload'].includes(process.argv[3])) {
        await checkRemap();
    } else if (process.argv[3].startsWith('controls')) {
        await checkControls();
    } else if (process.argv[3].startsWith('library-picker')) {
        await checkThemePicker();
    } else if (designRun) {
        await checkDarkMode();
    } else if (/^library-(no|restored)/.test(process.argv[3])) {
        await checkRequired();
    } else if (process.argv[3] === 'library-integrity') {
        await checkInstallation();
    } else if (['library-cold', 'library-rebuild', 'library-warm', 'library-delta', 'library-repair-page', 'library-failure'].includes(process.argv[3])) {
        await checkCache();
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
    // Folder visits include badges, covers and track details. Two extra
    // silent selections add two reads. The same worker also checks the
    // cache in pieces, so verify every pair including those extra jobs.
    const folders = process.argv[3] === 'folders';
    const jobs = Math.floor(signals.length / 2);
    if (!folders) assert.ok(jobs >= 5, 'Missing startup work');
    if (folders) assert.ok(jobs >= 3 + 2 + 10 * 2 + 9 + 2, 'Missing folder work');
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
 * Open START and move to the final command, even on the six-row queue.
 * Up wraps to Exit from the first row. Send the last press without a
 * release because the debugger closes when the player exits.
 * @param {string} confirm Navigation binding in this test's controls.ini.
 * @returns {Promise<void>} Resolves when the final button reaches PPSSPP.
 */
async function exitFromMenu(confirm = 'cross') {
    await press('start', true);
    await press("up", true);
    await press(confirm, true);
    await request('input.buttons.send', {buttons: {[confirm]: true}});
}

/**
 * Try SELECT, hold Confirm on Exit, cancel and finally quit during a song.
 * @returns {Promise<void>} Resolves after the kernel logs application exit.
 */
async function checkExit() {
    // Give the background cover a chance to replace the placeholder before comparing.
    await delay(950);
    const ready = await capture('ready', 'd6232e4d2b196dfb290a1ee35b67548b050bc3a82c75712074c35950f8e32c05');
    await press('select');
    await capture('stillReady', ready);
    for (const key of ['start', 'down', 'down']) await press(key);
    const menu = await capture('lastCommand', 'af0529b00443575db2c416cecd0b3ae788fe30d5d889aa4976bff890b6a0f1d3');
    await request('input.buttons.send', {buttons: {cross: true}});
    await delay(450);
    const confirm = await capture('confirmExit', '873439742655647e3ed52d2fbece689f4cf3b3a6bf92590085831248d80712dc');
    assert.notEqual(confirm, menu);
    await request('input.buttons.send', {buttons: {cross: false}});
    await delay(150);
    await press('circle');
    await capture('backToExit', menu);
    await press('cross');
    await press('left');
    await capture('leftToExit', menu);
    await press('start');
    await capture('dismissed', ready);
    await press('cross');
    assert.ok(outputs().length > 10 && !releases(), 'Expected active playback');
    const before = outputs().length;
    await press('select', true);
    assert.ok(outputs().length > before && !releases(), 'SELECT interrupted playback');
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    const text = log();
    assert.match(text, /sceKernelExitGame\(/);
    const audio = text.match(/(\d+)=sceKernelCreateEventFlag\(psplayer_audio,/);
    assert.ok(audio && text.includes('=sceKernelSetEventFlag(' + audio[1] + ', 00000002)'));
    const cleanup = text.indexOf('=sceKernelDeleteEventFlag(');
    assert.ok(cleanup >= 0 && cleanup < text.indexOf('sceKernelExitGame('));
    checkDecoder(1);
    console.log('PASS SELECT idle, separate Exit presses, both Back keys and audio cleanup');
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
    // Once the queue ends, even a full volume bar disappears. Pause
    // while the title is visible to check the third simulated reading.
    const meter = process.env.YAPMP_TEST_METER === '1';
    if (meter) {
        await press('cross');
        await capture('paused');
        await press('cross');
    }
    for (let i = 0; i < 150 && !releases(); ++i) await delay(100);
    await capture('finished', emptyPlayer);
    // Each full 1,152-frame block advances the clock at 44.1 kHz. Allow
    // one frame per pause/resume press and one per simulated meter change.
    const blocks = outputs().length;
    const seconds = Math.floor(blocks * 1152 / 44100);
    const end = displayStats();
    // A frozen timer would pass an upper bound alone. Require the clock
    // updates plus at least the initial and final screens.
    assert.ok(end.frames - ready.frames >= seconds + 1 && end.frames - ready.frames <= seconds + 5 + (meter ? 4 : 0),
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
    const playerView = 'b53f05869370caa389b1c02a7a07d190498060bf74e603ce5fdca2904805de52';
    const playingList = 'aa73e90bc07cbcc51edf8cf7131cbccb537733a041b0d379d4f5d88c5f59018d';
    // Before any input the first screen must be the empty player.
    // No playback action can invent a song or start an audio worker.
    // The initial scan publishes one replacement per sheet. Wait for
    // the final palette and its redraw before measuring idle button presses.
    const paletteKey = process.argv[2] + '/cache/themes/classic/colors.rgba8888.key';
    for (let i = 0; i < 250 && !existsSync(paletteKey); ++i) await delay(50);
    assert.ok(existsSync(paletteKey), 'Startup theme conversion did not finish');
    await delay(350);
    const emptyScreen = await capture('empty', emptyPlayer);
    const empty = displayStats();
    for (const button of ['cross', 'right', 'left', 'square']) await press(button);
    assert.deepEqual(displayStats(), empty);
    assert.equal(outputs().length, 0);
    // Both directions wrap. Face buttons and arrows on Playlist
    // must leave the hidden Browse cursor and playback alone.
    await press('ltrigger');
    const settings = await capture('settings', '48a7f2d41c169fe928aa9335bd18dc0b218483783934d4bacfd333dab59f1256');
    await press('rtrigger');
    await capture('wrapToPlayer', emptyScreen);
    await press('rtrigger');
    const playlist = await capture('playlist', 'feb4f6ca922241ff57dba450c60924f76ce51a0d79d2840a34e3783095ec48f9');
    await press('cross');
    await press('right');
    const songList = await capture('albumSongs', '351d9af7b162094adf3fbe19f9fd8474a20eab76058093426061dd39e5fb2378');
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
    // Browse leaves columns 480 and 481 free on row zero. Player A
    // uses them for its empty tile, so switching tabs must replace the mark.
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
    await capture('browsePaused', 'bd16f26b51ae7536fa3e60ae060fbf0ee119a0c06aaab79040bd88823bcd56d7', true);
    assert.equal(outputs().length, browsePaused);
    await press('cross');
    assert.ok(outputs().length > browsePaused && !releases(), 'Browse restarted the song');
    // Playlist and Settings navigation must leave the current song alone.
    await press('ltrigger');
    // The first item opens the playing song, even with a different Browse cursor.
    const pinned = await capture('pinnedAlbum', 'd87d0b9d89cb5ec37430bfe0caeba82ae541e42d8954b45e0be93c7119b62789', true);
    // Neither root may time out during playback. At 44.1 kHz, 230
    // blocks of 1152 samples span six seconds, past the five-second delay.
    await request('input.buttons.send', {buttons: {select: false}});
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
    await capture('playlistDuringPlayback', '859eae520736f308177ed9d6837b714dd53d3da8a3d6a138b81256aee1c3523f', true);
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
    const stopped = await capture('stoppedTab', 'a8adfbc87d7caf022deccf384787e1604483becc007998b912a0da26307f0896');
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
    await capture('stoppedQueue', 'e9fc0bc8e6f85cc7427950153c3b34b17ad5db2eb6f74f912a6c6fad0ff11e2b', true);
    // No first-run bookmark exists during playback, navigation or Stop.
    const save = process.argv[2] + '/store/session.ini';
    assert.ok(!existsSync(save));
    await exitFromMenu();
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
    // last song end with the shortcut open. Only normal exit may change disk.
    if (process.argv[3] === 'resume-end') {
        const saved = readFileSync(save);
        await press('rtrigger');
        await press('cross');
        await press('down');
        await press('cross');
        for (let i = 0; i < 80 && !releases(); ++i) await delay(50);
        assert.equal(releases(), 1);
        await capture('queueEnded', 'feb4f6ca922241ff57dba450c60924f76ce51a0d79d2840a34e3783095ec48f9');
        await press('ltrigger');
        await capture('cleared', emptyPlayer);
        assert.deepEqual(readFileSync(save), saved);
        await exitFromMenu();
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
        await capture('stillNoShortcut', 'feb4f6ca922241ff57dba450c60924f76ce51a0d79d2840a34e3783095ec48f9');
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
    await capture('restored', '960f4315ca42a00d75dd22bb3501d0d9a4b0d86d37227e09c10237aa273fa558');
    // A restored bookmark already has an order before the first press of Play.
    await press('rtrigger');
    await capture('restoredQueue', '15dc9dfa4f4dc072aeb29bc0498c702dfff0cd737f8d283c3d6c0291b11bad5b');
    await press('right');
    await capture('restoredQueueSong', '392e754eeae3b3080587682e3e1edb5c62e2b4e3b907fc3c0ec9b63770112331');
    assert.equal(outputs().length, 0);
    await press('ltrigger');
    await press('circle');
    await capture('restoredRows', '0184fe782f4fd15374c9fa5070c4128b0106aef19052e9daec60ccd562c72186');
    assert.doesNotMatch(log(), /=sceMp3InitResource\(/);
    assert.equal(outputs().length, 0);
    // The first exit discards 05:00. The second leaves the file untouched.
    // On the third launch, Cross must start at 440 Hz, not 220 Hz at 05:00.
    if (play) {
        await press('cross');
        for (let i = 0; i < 80 && outputs().length < 20; ++i) await delay(50);
        await checkTone();
        await press('square');
        await capture('pausedRows', '14aa0074106b36a6dc34f045b025eba6cc729ce271b07ec652d63929a77d6bf0', true);
    }
    assert.deepEqual(readFileSync(importing ? old : save), before);
    if (importing) assert.ok(!existsSync(save));
    await exitFromMenu();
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
    await capture('formatRows', 'a30148c4dd1f06a066cc5c9e4d7c76c7806f194afa5525962e716a97db7f2a04');
    // Merely reading both FLAC headers must leave the decoder on disk.
    const missing = process.argv[3] === 'missing-flac';
    // Startup requires the complete package. Loss after launch still
    // needs to fail gracefully when the selected decoder is requested.
    if (missing) unlinkSync(process.argv[2] + '/codecs/flac.prx');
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
                assert.doesNotMatch(part, /sceKernelLoadModule\(.*codecs\/flac\.prx/);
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
    // Let the background index publish the last footer update before
    // measuring whether navigation alone requested another frame.
    await delay(700);
    await capture('files', files);
    // This copy of the player started in an empty application folder.
    // By the first frame, it should have written exactly two lines and
    // left the C string's terminating zero out of the editable file.
    assert.equal(readFileSync(process.argv[2] + '/store/settings.ini', 'utf8'),
                 '[theme]\nactive=classic\n');
    // Names arrive first, followed by one batch of rates. Circle at the music
    // root and Left must both leave the list untouched.
    const initial = displayStats();
    // The initial cache scan can repaint the footer. Count changes
    // from the settled root instead of assuming a fixed boot length.
    assert.ok(initial.frames >= 2);
    // Both Back and Left have nowhere to go at the top of MUSIC.
    await press('circle');
    await press('left');
    assert.deepEqual(displayStats(), initial, 'Blocked navigation redrew Browse');
    // Up now wraps to the last song. Down must bring the folder and
    // its START prompt back before we count frames for opening it.
    await press('up');
    assert.equal(displayStats().frames, initial.frames + 1);
    await press('down');
    await capture('wrappedRoot', files);
    const root = displayStats();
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
    // Paused on the tone, Right should release its channel and select
    // Very short silently. The next two taps start from Ready.
    await press('square');
    await openPlayerFromBrowse();
    const quiet = outputs().length;
    await press('right');
    const third = await capture('quietThird', '6671de3802268e7618f45f1dc36950e4c9218158bc4dae168a20d594bc71b1de');
    assert.equal(releases(), 2, 'Paused track still owns the audio channel');
    await press('left');
    await capture('quietSecond', 'a8adfbc87d7caf022deccf384787e1604483becc007998b912a0da26307f0896');
    await press('right');
    await capture('quietReturn', third);
    assert.equal(outputs().length, quiet, 'A silent skip submitted audio');
    // Only Cross starts the last row. An accidental resume of the
    // previous tone would still be playing at the next capture.
    await press('cross');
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
    await capture('parent', 'be8edb4d96e72ace7acab0ec5d099eff5daa4ae8497fe5ac53b7287ee8d2cb9f');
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
    await capture('afterReorder', 'd45bf74b453ade83401671e17c499512589d1a8e42fad0a807cd21be74786b53');
    await press('right');
    await capture('sameAlbum', stoppedAlbum);
    assert.equal(releases(), 6, 'Expected six clean output releases');
    // Resume, Skip and Stop each wake one actual sleeping pause.
    // The audio wait includes RUN (1), STOP (2) and SLEEP (32).
    // The log prints their sum, 35, in hexadecimal as 00000023.
    assert.equal(log().match(/sceKernelWaitEventFlag\(\d+, 00000023, .*: wait/g)?.length, 3);
    checkDecoder(6);
    // Browse still points at song three, but Stop kept song two in the
    // queue. Left selects song one silently. Normal exit must save it.
    await openPlayerFromBrowse();
    const stopped = outputs().length;
    await press('left');
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(outputs().length, stopped);
    const saved = readFileSync(process.argv[2] + '/store/session.ini', 'utf8');
    assert.match(saved, /^path=ms0:\/(?:PSP\/)?MUSIC\/Album\/First song\.mp3$/m);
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
        0: '41f00c1a7e60ae3f37405ce6724eb56a878fdc1470fd10d6aa43f4e2344f5656',
        5: '48a7f2d41c169fe928aa9335bd18dc0b218483783934d4bacfd333dab59f1256',
        15: '6ec4b87149c99b1cf8e1b5d488bdaed60caefa2587acd912dcf47994afa7d06c',
    };
    const choices = {
        0: 'f08e241cbc677b2b4d2438b64d31555bd216e9ad18c7f9ec75cdb90dad447f53',
        5: 'b1634bbd902a15ed58eac73c2332f744f44812f8890b4e484e84e52779d8b4d6',
        15: '3dd0810880563fea178cad779856dfcd9804826fc324a7f35f6408c778580c24',
    };
    const category = await capture('categories' + initial, categories[initial]);
    await press('right');
    const list = await capture('current' + initial, choices[initial]);
    let chosen = initial;
    if (initial === 5) {
        assert.equal(before, null);
        await press('down');
        await capture('preview10', 'e00f9a2b7a5b2514cc8de741a7a2a8020ad22af3841764b266793cae71bdcbc6');
        await press('circle');
        await capture('cancelled', category);
        await press('down');
        const playback = await capture('playbackCategory', '5ed0b797559529f8c5e228bf19c477321bfa27ed65057ce64e41c34bdd4a2667');
        assert.notEqual(playback, category);
        await press('cross');
        const playbackMenu = await capture('playbackModes', '88a055311f1a827945a50faf839ff576135e6be3b115254cf577f2e73b327c38');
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
    // With a real change the footer confirms it. Cancelling keeps the old hint.
    const applied = {
        0: 'a2d7000d45766e44c2566d5d3218e22393358f46d348428643a0d12f6737ee3c',
        15: '98755b587f551c45e0c797ef5d0044e9b4d3b6c39b3c1ae2c98efa78a50cf225',
    };
    await capture('applied' + chosen, initial === chosen ? categories[chosen] : applied[chosen]);
    assert.equal(existsSync(path) ? readFileSync(path, 'utf8') : null, before);
    assert.equal(outputs().length, 0);
    // Settings has its own last row. Right opens it, but another
    // Right cannot approve the confirmation. Left returns to Exit.
    for (let i = 0; i < 7; ++i) await press('down', true);
    const last = await capture('settingsExit');
    await press('right');
    const dialog = await capture('settingsConfirm');
    assert.notEqual(dialog, last);
    await press('right');
    await capture('rightIgnored', dialog);
    await press('left');
    await capture('backToSettings', last);
    await press('cross');
    await request('input.buttons.send', {buttons: {cross: true}});
    // Wait for the actual exit. The file may still be buffered just after confirmation.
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
        await capture('spanishPlaylist', 'fd173b8c08e9748936c6eb8c0fe03624c044204c7b07a4d6a2511eac3734f1b0');
        await press('rtrigger');
        await capture('spanishBrowse', 'ecc0d38c84a34e7ae9dda6a6a2262cff4103d602d67590c94d4e4373014459e3');
        // The second track is a ten-minute tone. Confirm both the
        // translated controls and the unchanged ASCII song name.
        await press('right');
        await press('down');
        await press('cross');
        await checkTone();
        await openPlayerFromBrowse();
        await capture('spanishPlaying', '14d92e69a0c91acd19d3aa748d2d4019e10a7d505be8a4eebe36ef1ae0e547f2', 'progress');
        await press('cross');
        await capture('spanishPaused', 'a3e73f32140d4275ceb724da621c6f150c6478bb277aa35f240d66c2a715ab40', 'progress');
        await press('ltrigger');
        await capture('spanishRoot', 'ebd90a03a9ef5742295d62c8e02b44571e65bfbf19cdced2f156c2db5336a9be');
        await press('right');
        await capture('spanishDelay', '4ff79bd4a89614c664afe2759f23b1ed056e3ed95f18c38dffc342d77878b618');
        await press('circle');
        // Verify that the longer Spanish descriptions fit beside Actual.
        for (const key of ['down', 'right']) await press(key);
        await capture('spanishPlayback', 'ea8c7054fc525cdb103ada6f59600ca4bedc6935e93f076bb95623bff82a6003');
        for (const key of ['circle', 'up']) await press(key);
    } else {
        await press('ltrigger');
    }
    // Two steps from Display reach Language. HOLD and Controls follow.
    // Confirm a change in English and check that Spanish restores it.
    for (let i = 0; i < 2; ++i) await press('down');
    const row = await capture(restored ? 'idioma' : 'language', restored
        ? 'b1afcd2b789aa8ecc6355f8d6d63798dbc28832df7f3c82ecea519a85db148e5'
        : 'fbaf05609957c3673828c38e4e74c9b8af14aa57034ab2bdb213ca90b598f5c5');
    await press('down');
    const last = await capture('holdCategory', restored
        ? '67e1a909e43a3dc8009cacfcb880cdf881ea94e88552b1a43c0cb7d51b88ffbe'
        : '0e12a1451a94e922af593002c03d8a3e798af7ab250f08992bac5920fee07966');
    await press('down');
    const controls = await capture('controlsCategory', restored
        ? 'aef529a98eff410a59af19adc6ca83165ba89aba6e0202ccc11c46ba849a306a'
        : 'fa9cf7ad06ee0478eeb002bdd86ff5056438a1a2727e400f34a086d4a56b69f5');
    assert.notEqual(controls, last);
    await press('down');
    // Classic alone leaves Exit directly below Rebuild. Cancel the
    // exit in each language before checking the cache confirmation.
    const cache = await capture(restored ? 'cacheES' : 'cacheEN', restored
        ? 'c2382e2c72b63459531a57a9c373134eb5d7f37b26c29ef5a7331e114179a5c0'
        : 'fe7e458a75628d46e467d0b09296f249f94ccebd96f63d94412547486599181c');
    assert.notEqual(controls, cache);
    await press('down');
    const exit = await capture(restored ? 'salir' : 'englishExit', restored
        ? 'a132f517ce1178b711a6f4a7b98eed707117f0044cb7f1295bc9c54292966f25'
        : '6e137ec694a67b29b827ecdd5ab7850053ae9cc13855730786d9dbb434573322');
    assert.notEqual(exit, cache);
    await press('down');
    await capture('lastCategory', exit);
    await press('cross');
    const question = await capture(restored ? 'confirmarSalida' : 'englishConfirm', restored
        ? '210054c0ef73823dbc4e74f1ff754426586ac26d713369259dde3d36b07eed99'
        : '54368f292e112131ffbe63ef5d260b5a236c18e84aa9e3b111e71686872123bc');
    assert.notEqual(question, exit);
    await press('circle');
    await capture('cancelExit', exit);
    await press('up');
    await press('right');
    await capture(restored ? 'confirmES' : 'confirmEN', restored
        ? '6e2d8de96794392b9f1500b55bd27eac7270aa37935edf5cd7d44a296cce4ef8'
        : '1033c52b52342b0722ddd1fd3d7a96f24a3296f8b84066f859a866b273a8a5ac');
    await press('cross');
    await capture('cancelRebuild', cache);
    await press('up');
    await press('up');
    await capture('holdAgain', last);
    await press('right');
    const hold = await capture('holdChoices', restored
        ? '6f9a2c789ba6150f5c5107aebec4b41d2b292d8045f38976cba707f91e4b1ecc'
        : '810dfc7f66a75f5aba308faeffeb0e71d9bf05c84bb1ca4a5359f3a655241491');
    await press('right');
    await capture('powerChoices', restored
        ? '313c37348a412d629d277a7f606f545d8f06c1776733f9866700364862b2e2f9'
        : '8e50268811e20e7bec00c61cf57d1c738aea63a9859eabb8a31119ecd6d3888d');
    await press('up');
    await press('left');
    await capture('powerCancelled', hold);
    for (const key of ['right', restored ? 'up' : 'down', 'cross', 'down', 'right']) await press(key);
    await capture('soundChoices', restored
        ? 'a6518c7a43738e6d0d066b66c672c4b9bc2b1b6ff349b176f3b1ecfa24a8fca2'
        : '5441ac48645abc780abccfa75540991f962cf9a2b5f3454a63e2fb2dae43441c');
    await press(restored ? 'up' : 'down');
    await press('right');
    await capture('newHold', restored
        ? '3c8b6572d305edf8cfc98b29cc186b9bf1c86b5791a8894f7dedffef718375a0'
        : 'd9cc4905952d8b7f8647bd7c3967c5d8b6210188b36d3e1ad7f3f89377641a41');
    const holdFile = folder + 'hold.ini';
    assert.equal(existsSync(holdFile) ? readFileSync(holdFile, 'utf8') : null,
        restored ? '[hold]\npower_ms=2000\nvolume_keys=ignore\n' : null);
    await press('circle');
    await capture('backToHold', last);
    await press('up');
    await capture('backToLanguage', row);
    await press('right');
    if (!restored) {
        await capture('systemDefault', '0984d2fc30693a5b1ee838baaf7eb0c6a0f4e5b787dc03aa2132a30277f2912a');
        await press('down');
        await press('down');
        await capture('previewSpanish', '25798085f8ad81b8f4b91247cba9355b4fa9481750824a60dc8dd470a6a07cbb');
        await press('left');
        await capture('cancelSpanish', row);
        await press('cross');
        await press('down');
        await press('down');
        await press('cross');
        await capture('appliedSpanish', 'b2669f94961da9d223c6a20e39c903c80fd61f8296c4f40687312d3877e6b4d0');
    } else {
        await capture('currentSpanish', 'e7f1c520e2f1153fcb7abcaea2c68c5c70d270a30bbedd266229353950235c47');
        await press('up');
        await press('right');
        await capture('explicitEnglish', '1782b55039a7ea313e241b16eba1386940ae0094d3801062f78662c16889b823');
        await press('right');
        await press('up');
        await press('cross');
        await capture('systemAgain', '59896a143c9be338f724a9c26f3c459701bf914e72161a6e8da584dd1c4b0135');
    }
    assert.equal(existsSync(path) ? readFileSync(path, 'utf8') : null, before);
    await exitFromMenu();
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
    const mixed = await capture('mixed', 'dbb8dbd19788539097f5161ebd3b3ea8ef5f16288ed7d95bb607f6868df452b8');
    await press('cross');
    await capture('mixSongs', '8522263a20877be197d08da857e8293ad236ca271c78d8d02aa95d479a00867a');
    assert.equal(outputs().length, 0);
    await press('left');
    await capture('mixedAgain', mixed);
    await press('down');
    // Work.m3u now has its own selected badge below Walk.M3U8.
    await capture('shortExtension', 'ab1e44009ddf77d206a952e464a0892320af1ed260295bc446b01af5f59d5a52');
    await press('down');
    await capture('firstAlbum', '6edc1eced528cd6a312099da8575ba9b353364c2980eadc01ad0a1f071d05353');
    // START offers Add first, then Create. The shoulder press must stay
    // inside the modal. A second creation should propose number 02.
    const music = process.argv[2] + '/.ppsspp/MUSIC/';
    const created = music + 'Playlist 01.m3u8';
    await request('input.buttons.send', {buttons: {select: false}});
    await press('start');
    await press('ltrigger');
    await capture('albumOptions', 'ff3f12af398805b106eec8b240de0b582bc59336530ce368d178cb022118d90b');
    await press('down');
    await press('cross');
    // The debugger sees the plain dark surface under the native
    // keyboard. Finish without typing to choose Playlist 01 directly.
    const keyboard = await capture('keyboard', 'cbb34fe07d029d0168aa50f3bf43f1dda56c236ca55b3587dc9e8c8ecf2fc58f');
    await press('start');
    const saved = await capture('created', 'd8439d8b676db47229c76a2b240c57599656337df9967ec33b68a99ebf3262f7');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n');
    // A new mix has no rows. Opening it should never tell the
    // listener to add music to the card or to restart the player.
    await press('cross');
    await capture('emptyMix', '593846512945257c85f209d74bb9c9e9b985d91740b0bc9b56e01a9dc7f85368');
    assert.equal(outputs().length, 0);
    await press('circle');
    // Browse supplies the first entry. Cancelling must leave just the
    // header. Two deliberate confirmations must produce two full lines.
    for (const key of ['rtrigger', 'right', 'start']) await press(key);
    const actions = await capture('songActions', '4439cb53297a65b91cf7905f718cf779eb169025bbef3aa744dc484d0fc959b1');
    await press('cross');
    await capture('picker', '966ffee6419c33e581a8a98f5147884f2c2a57e5d8b096adf29876eba7a0723e');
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
    await capture('repeatRows', '828b8f6aa060950a901c1878d400d8d562db2352d5dd5da6fd40f7e3e92a6eb9');
    await press('start');
    await press('cross');
    await press('cross');
    assert.equal(readFileSync(created, 'utf8'), '#EXTM3U\n' + entry.repeat(3));
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('start');
    await capture('options', '0d16c70d06e24247d475aacffc019c0972ab45225dced4f864eec9f82064b183');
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
        await capture(confirm ? 'confirmAgain' : 'cancel', '3314a61c0ca283a7d4e0ac8b38b3bbabc5e253d100c11e63c600daed107c0964');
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
    await capture('playlistTracks', '351d9af7b162094adf3fbe19f9fd8474a20eab76058093426061dd39e5fb2378');
    assert.equal(outputs().length, 0);
    await press('circle');
    await press('up');
    await press('up');
    await press('cross');
    await press('cross');
    await checkTone();
    await press('ltrigger');
    await capture('liveCover', 'ed5e779a335cc298a903e4c6a3fa7a344e73ba020016bb31bd1abbdde8d1f124', 'progress');
    await press('right');
    await checkTone();
    await capture('albumCover', 'f5b28669c5d6ae9f50d187ef6cc320affafd70d4497ad8fe462441d389359bb2', 'progress');
    await press('right');
    await checkTone();
    await capture('repeatCover', 'f11280f0f8908d47c4f1d40d7bafc6ad1333275d7b1a3e78638680cecb401bd5', 'progress');
    // The first and third lines are the same file. Opening the paused
    // shortcut should highlight the third without sending any new samples.
    await press('cross');
    const quiet = outputs().length;
    await press('rtrigger');
    await press('circle');
    await press('up');
    await capture('pinnedMix', '693e71a5e3f1c79a2803311bcf2312aab3943b59c68be6d934dca6ab6bbb2cdb', true);
    await press('cross');
    await capture('currentMixSong', '66b5a5655a40c47f8ba548bf890d85f71504a56ab597506f76ca05651fec09eb', true);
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
    await capture('mixEnded', 'ab1e44009ddf77d206a952e464a0892320af1ed260295bc446b01af5f59d5a52');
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
        'settings-begin': ['a8adfbc87d7caf022deccf384787e1604483becc007998b912a0da26307f0896', 'empty', ['down']],
        'settings-empty': [emptyPlayer, 'first', ['up', 'up']],
        'settings-first': ['4b0b234fa8012d38dae023a33840173409095710c923004faedfc2326a91f2d9', 'beginning', ['down']],
    };
    const [expected, choice, steps] = states[mode];
    await capture(mode, expected);
    for (const key of ['ltrigger', 'down', 'cross', ...steps, 'cross']) await press(key);
    // After confirmation, the full phrase must also fit on the root row.
    const applied = {
        first: 'a196e965693ef36ccb069acb849deb0c5f15bf11d613deca23584dcdb0b29c7d',
        beginning: '4f5f03b1394d93955419cabcc65724b3e38b168f5268b8497c56ad288bfa057e',
        empty: '19ffefd180ddd047f00c43be39de992f30d7375f6ddc82c4a6750683f6a785ad',
    };
    await capture('applied-' + choice, applied[choice]);
    assert.equal(outputs().length, 0);
    await exitFromMenu();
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
        await capture('repeatOnePlayer', '53ce45299bd8335bd58f10bedb492f5d06b273305f4e3584197843a470cb43b5');
        for (const key of ['start', 'down', 'cross']) await press(key);
        await capture('repeatSpanish', 'a3a49b91b24448c4e30bfd67cd29bc62f8b23e5c182da349d5af43bffa448a23');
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
        await capture('restoredLoop', '351190fb07b69427c086a30430cde3d580938386cbc00ac93e89c0dbe87649b1');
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
    await exitFromMenu();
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
    await request('input.buttons.send', {buttons: {select: false}});
    // On a fresh Spanish launch inspect the long CBR song from its album.
    // The private MP3 from the first run has already been removed.
    if (process.argv[3] === 'details-es') {
        for (const key of ['ltrigger', 'down', 'cross', 'down', 'down', 'start', 'down', 'cross']) await press(key);
        await capture('datos', '9e6a373eb279e7eb3bb53a27e8d4d5ecd9ee1a6947ba0a01ed656d11de371b11');
        for (let row = 0; row < 6; ++row) await press('down', true);
        await capture('sonido', '3aae475c19b6844985b8d7115d19aa248cefd66ad307db662af7f031703a3dcf');
        assert.equal(outputs().length, 0);
        return;
    }
    for (const key of ['right', 'down', 'start', 'down', 'cross']) await press(key);
    const credits = await capture('credits', '8779ed297190c3bf777036b12feed38bbfe997aa28ef9ea1f321f0c29c49f6cb');
    for (let row = 0; row < 11; ++row) await press('down', true);
    await capture('technical', '2b7a7dad934afce904efcd7ad3ad1b9e6fcd2972b8cddddeab4ec9b82697ddd1');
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
    await capture('mixCredits', '6f446e02085e16ada2340bcb67a6c6b45cd3309d049c52568d4ef926ea8467f4', true);
    for (let row = 0; row < 6; ++row) await press('down', true);
    await capture('mixAudio', '6f14421e1c6a221132460342aa99e3730ce88645b5d38e5799a1610f641d06b8', true);
    // Close and request the next entry promptly. A previous read must
    // never provide its labels to a later selection.
    for (const key of ['start', 'start', 'down', 'down', 'cross', 'start',
                       'down', 'start', 'down', 'down', 'cross']) await press(key, true);
    await capture('nextCredits', '646925d9667d4ba82f03d53f122382833cdd1532bf98199f6269184b13a4a1ef', true);
    await press('circle');
    unlinkSync(process.argv[2] + '/.ppsspp/MUSIC/Album/Info.mp3');
    await press('cross');
    await capture('missingInfo', 'e49a5cfc10379b2267eff2b0fa5e96ae1ededaf68fc737eea87e4611f9990a9c', true);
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
    const expected = original ? 'ba8c518705628c0117ddd02aa6737548710898c68623e154ddf52bf1f274d8d5'
        : repair ? '57ade4b8a9993a59f8e57a01934df6aaa0edf6c37e358ee90c5e28350789ff7d'
        : 'd73b5d30fb26e4d0cdb57647bceecfbee1b89eeba3ec3869147e620db443bd1b';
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
        await capture('cachedSongs', '46c49e81b370ffe4a30abbc2ef2cab6ee20994bf1318e81b69743a29f43b0642');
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
    await capture(mode + 'Player', circle ? 'f2b834557a910cda6ae1c571591f5cbc9ceb025f366993dffb5251d3e1a45885'
        : mode === 'controls-conflict' ? '54981258d378c706c600ffa8f7902645adb7cadd06ba903da7d26d27e965c7cd'
        : '160e2603ec6d75bb008cdf4d4f2536c1d764742eabdd443baf082e58f164ff62');
    await press(back);
    // A restored bookmark also reopens its album. Go to the parent
    // first so Confirm must open a folder before it can play a song.
    await press(back);
    await press(confirm);
    await capture(mode + 'Songs', circle ? 'fc6b4c1980bff1438c7c6388c1110c605bdfa79a8c42136dc5bf5aa3e720677e'
        : 'bed25028708f9ac84055a42cc2ff9ec1a573351fd49e6c76028abc45d2dcc54c');
    await press('start');
    await capture(mode + 'Menu', circle ? 'e36ec647cc0a4c3dfc2e0261b61a98c83d63dd9c05aaae633f60f529e209f738'
        : 'fbff5d34e44d339cbe05b1ebca153a7b9c27be5f0f44c6a3953504f34b38708c');
    await press(back);
    await press(back);
    await capture(mode + 'Root', circle ? '2fad5cd46890f8584e5a78fd0294d145046f3dde8fe6e01c0b04598fc05f0766'
        : '667f50347438e8f11d6f5735309f9e302e94576bcb9cf20775b3ca59443deed0');
    await press('rtrigger');
    await press(confirm);
    await capture(mode + 'Settings', circle ? 'a3d9d15959c8866c5932f2e95b52ec689bb8d73b9b726f04728114b1eb876919'
        : 'f08e241cbc677b2b4d2438b64d31555bd216e9ad18c7f9ec75cdb90dad447f53');
    await press(back);
    await press('rtrigger');
    assert.equal(outputs().length, 0);
    await press(mode === 'controls-conflict' ? 'square' : confirm);
    assert.ok(outputs().length > 0);
    assert.deepEqual(readFileSync(file), original);
    console.log('PASS', mode, 'navigation, prompts and playback');
}


/**
 * Check the displayed picture for four songs in the same folder.
 * A warm run must reuse both pictures without loading the converter.
 * @returns {Promise<void>} Rejects on incorrect colors, caching or sound output.
 */
async function checkEmbedded() {
    const folder = process.argv[3] === 'embedded-folder';
    const cold = process.argv[3] === 'embedded-tracks';
    const warm = process.argv[3] === 'embedded-cache';
    const base = process.argv[2];
    // All four songs share green at first. Without that image we want
    // the JPEG, PNG, and placeholders for back-only and truncated pictures.
    const colors = folder ? Array(4).fill('00FF00') : ['FF0000', '0000FF', 'DEE7EF', 'DEE7EF'];
    // From Browse, L shows the only album. Its miniature occupies
    // x=12..27 and y=53..68. Either song can come first in a directory.
    await delay(650);
    await press('ltrigger');
    await delay(300);
    const tile = process.argv[3] + '-tile';
    await capture(tile, null, 'progress');
    const center = execFileSync('magick', [base + '/' + tile + '.png',
        '-format', '%[hex:p{20,61}]', 'info:']).toString().slice(0, 6);
    assert.ok(colors.slice(0, 2).includes(center), 'Album miniature: ' + center);
    await press('rtrigger');
    await press('right');
    await press('cross');
    await openPlayerFromBrowse();
    for (let i = 0; i < colors.length; ++i) {
        // Change tracks without leaving Now Playing. Allow time for the
        // metadata reply before sampling a point inside the image.
        if (i) await press('right');
        await delay(250);
        const name = process.argv[3] + '-' + i;
        await capture(name, null, 'progress');
        const pixel = execFileSync('magick', [base + '/' + name + '.png',
            '-format', '%[hex:p{45,75}]', 'info:']).toString().slice(0, 6);
        assert.equal(pixel, colors[i], name);
    }
    // The former folder entry remains cached. A back cover adds no file.
    const names = readdirSync(base + '/cache/artwork');
    assert.equal(names.length, folder ? 1 : 3);
    assert.ok(outputs().length > 10);
    const loads = log().match(/sceKernelStartModule\(.*PSPlayerArt/g) ?? [];
    // The damaged JPEG can only be rejected by the decoder. Count
    // that failed attempt separately from hits on the two valid songs.
    assert.equal(loads.length, folder ? 1 : cold ? 3 : warm ? 1 : 2, 'Unexpected artwork conversions');
    console.log('PASS', process.argv[3], colors, loads.length, 'converter starts');
}

/**
 * Compare the actual GPU pixels with the packed Japanese font. The same
 * drawing must work on a highlighted filename and on a UTF-16 title.
 * A large box or two identical placeholder symbols would fail this check.
 * @returns {Promise<void>} Resolves after both silent songs produce audio.
 */
async function checkJapanese() {
    await request('input.buttons.send', {buttons: {select: false}});
    await press('right');
    const base = process.argv[2];
    const mode = process.argv[3];
    const file = base + '/language/fonts/shinonome14.bin';
    const initial = mode === 'japanese';
    const late = mode === 'japanese-tags';
    if (initial) {
        await capture('jpBrowse', null);
        for (const key of ['start', 'down', 'cross']) await press(key);
        await capture('jpInfo', null);
        await press('start');
    } else if (late) {
        // At this point even the song rows are Latin. A premature font
        // request would already have failed and cannot retry this launch.
        assert.ok(!existsSync(file));
        copyFileSync(base + '/late.bin', file);
    }
    await press('cross');
    await openPlayerFromBrowse();
    const title = mode + '-title';
    await capture(title, null, 'progress');
    const first = outputs().length;
    assert.ok(first > 10);
    if (!initial && !late) {
        // Missing and damaged files give the same two ordinary question
        // marks. The title must differ from the valid Japanese picture.
        const fallback = execFileSync('magick', [base + '/' + title + '.png',
            '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
        const good = execFileSync('magick', [base + '/japanese-tags-title.png',
            '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
        assert.ok(!fallback.equals(good));
        if (mode === 'japanese-broken') {
            const missing = execFileSync('magick', [base + '/japanese-missing-title.png',
                '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
            assert.ok(fallback.equals(missing));
        }
        console.log('PASS', mode, 'fallback while playing');
        return;
    }
    // Keep the in-memory table available when switching to another song.
    if (late) unlinkSync(file);
    await press('right');
    await delay(450);
    const next = mode + '-next';
    await capture(next, null, 'progress');
    assert.ok(outputs().length > first);
    const font = readFileSync(new URL('../src/fonts/shinonome14.bin', import.meta.url));
    // Derive expected masks from the actual 14 rows, independent of color.
    for (const [screen, x, y, label] of [
        ['jpBrowse', 95, 54, '勇者'], ['jpBrowse', 95, 74, 'アイドル'],
        ['jpInfo', 209, 81, '勇者'], ['jpInfo', 209, 105, '歌手'],
        [title, 208, 69, '勇者'], [title, 208, 92, '歌手'],
        [title, 208, 111, '音楽'], [next, 208, 69, 'アイドル']
    ]) {
        if (!initial && screen.startsWith('jp')) continue;
        const image = execFileSync('magick', [base + '/' + screen + '.png',
            '-depth', '8', 'rgb:-']);
        const paper = image.readUIntBE((y * 480 + x - 1) * 3, 3);
        for (let i = 0; i < label.length; ++i) {
            let pos = 6879 * 4;
            while (font.readUInt16LE(pos) !== label.charCodeAt(i)) pos += 30;
            for (let row = 0; row < 14; ++row) {
                const dots = font.readUInt16LE(pos + 2 + row * 2);
                for (let col = 0; col < 14; ++col) {
                    const pixel = ((y + row) * 480 + x + 14 * i + col) * 3;
                    assert.equal(image.readUIntBE(pixel, 3) !== paper, !!(dots & (0x8000 >> col)),
                        screen + ' ' + label[i] + ' at ' + col + ',' + row);
                }
            }
        }
    }
    console.log('PASS Japanese titles, artist, album and filenames while playing both tag versions');
}


/**
 * Try the listener's Circle and Square exchange in a private installation.
 *
 * The original Circle is also Confirm. An assignment cannot leak into the
 * player or restart a song. Capture the two bold names, cancel with the
 * new key, undo and redo. After exit, test the same controls in Spanish.
 * @returns {Promise<void>} Rejects if a key, picture or saved map disagrees.
 */
async function checkRemap() {
    const reload = process.argv[3] === 'controls-reload';
    const file = process.argv[2] + '/store/controls.ini';
    const before = readFileSync(file, 'utf8');
    assert.match(before, /confirm=CIRCLE\nback=CROSS/);
    for (const key of ['ltrigger', 'down', 'down', 'down', 'down', 'right', 'right']) await press(key);
    await capture(reload ? 'navES' : 'navEN', reload
        ? 'b98269c56157c158142bebcbb0232f154a09cbd2b518b3d100f309a4592d3206'
        : '8f040025399a2164790551444d72b7b7f4d3b70f5d82e741709cbb71a975195e');
    if (!reload) {
        // Enter and leave use the same bindings as the folder arrows.
        for (const key of ['down', 'down', 'down', 'down', 'circle', 'left']) await press(key);
        await capture('swappedArrows', '8ee265af9cd24d07573dc93cc8320d38bb4e4e3003fa8ef7013582a73e733656');
        await press('right');
        await press('left');
        await capture('navAgain', 'e5212d11b05d8f8c9b9b246e2a4d7da7681fcbfcc4db35301adf8c388639bb47');
        // Return the arrows to their original assignments for the next launch.
        for (const key of ['down', 'down', 'down', 'down', 'circle', 'right']) await press(key);
        // From row 5 it takes exactly six taps to reach Context menu.
        // A seventh wraps to Confirm and would reassign START to it.
        for (let i = 0; i < 6; ++i) await press('down');
        const last = await capture('contextBinding', 'bbee2ee31ca9deabc6bebf75ab778d6da3400ad74195e7f0eddb0266ffdb23dd');
        await press('circle');
        await press('start');
        await capture('contextCancelled', last);
    }
    for (const key of ['left', 'down', 'right']) await press(key);
    const initial = await capture(reload ? 'playerES' : 'playerEN', reload
        ? 'e1eb44b58d6b7250ebd69d089fe02c7badbcfd3c6f1d8968209f209be22ca3db'
        : '52e89e98d7b257c9b94af755b4438b46aca200dc8d69a3ccb35faeb6ac9f629d');
    await press('circle');
    await capture(reload ? 'promptES' : 'promptEN', reload
        ? '246fc2b6866893d6c01f61aca9b8333bafdc0caae5f330d1183aceb01d79d627'
        : '5c68cc327d425b3b189c5f1e8abf0d8288c5cff0acabeeed9453d81f7e98a458');
    if (reload) {
        assert.match(before, /\[now_playing\]\nplay_pause=SQUARE\nback=CROSS\nstop=CIRCLE/);
        await press('square');
        await capture('unchangedES', initial);
        await press('rtrigger');
        await press('square');
        assert.ok(outputs().length > 0);
        await press('circle');
        assert.ok(releases() > 0);
        console.log('PASS saved Spanish button prompts and exchanged Play and Stop');
        return;
    }
    await press('square');
    const swapped = await capture('swappedKeys', '0849106f2cc527f932d25f803395ca9da17812b6663bfcf64236cd93aa8fe755');
    assert.notEqual(swapped, initial);
    await press('down');
    await capture('boldStop', '6762bc1367ccf29bb0d5c8425b4af4af58beb87cc6d2b5fcaf702a907c73a43d');
    for (const key of ['up', 'circle', 'circle']) await press(key);
    await capture('revertedKeys', 'b69ef85160e4c361f826b040d1d17b5aa837a63ce1823d5d51692d4db1072570');
    for (const key of ['circle', 'square']) await press(key);
    await capture('redone', swapped);
    await press('left');
    await press('right');
    await capture('cleanVisit', '205bb6d76b13784739b07890be773c338310a116ca15378d2aae82f187b71591');
    assert.equal(readFileSync(file, 'utf8'), before);
    assert.equal(outputs().length, 0);
    await exitFromMenu('circle');
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(file, 'utf8'), before.replace('play_pause=CIRCLE', 'play_pause=SQUARE')
        .replace('stop=SQUARE', 'stop=CIRCLE'));
    console.log('PASS automatic exchange, cancellation, undo and save on exit');
}

/**
 * Start with red and blue album covers. Confirm a rebuild during playback,
 * then reopen without changes and replace only the second picture. A
 * blocked temporary file must keep both previous covers and warn the user.
 * @returns {Promise<void>} Resolves after checking disk, decoder calls and UI.
 */
async function checkCache() {
    const dir = process.argv[2], mode = process.argv[3];
    const library = dir + '/cache/library.dat', art = dir + '/cache/artwork/';
    const cold = mode === 'library-cold', delta = mode === 'library-delta';
    const failure = mode === 'library-failure';
    const stamp = cold ? 0 : Number(readFileSync(dir + '/stamp', 'utf8'));
    // Two valid entries must exist before we inspect their source identities.
    for (let i = 0; i < 100 && (!existsSync(art) ||
        readdirSync(art).filter(name => name.endsWith('.art')).length < 2); ++i) await delay(50);
    const names = readdirSync(art).filter(name => name.endsWith('.art'));
    assert.equal(names.length, 2);
    const files = [library, ...names.map(name => art + name)];
    const native = dir + '/cache/themes/classic/';
    const pages = readdirSync(theme).filter(name => /\.(?:rgba4444|rgb565|rgba8888)$/.test(name));
    const repair = mode === 'library-repair-page';
    const converter = /sceKernelStartModule\(.*YAPMPTheme/g;
    assert.equal(pages.length, 8);
    for (const page of pages) {
        const expected = readFileSync(theme + page);
        // A selected image replaces the normal one for just two launches.
        // Menu rows 76..99 are copied onto rows 52..75, 1024 bytes each.
        if (page === 'menu_a.rgb565' && (delta || repair))
            expected.copy(expected, 52 * 1024, 76 * 1024, 100 * 1024);
        assert.deepEqual(readFileSync(native + page), expected, page);
        // Inspect the actual GPU menu region. The first launch must
        // install the edit live, the second must load it from disk.
        if (page === 'menu_a.rgb565' && (delta || repair)) {
            const visible = await request('memory.read', {address: 0x040dc000, size: expected.length});
            assert.ok(Buffer.from(visible.base64, 'base64').equals(expected), 'Menu in VRAM');
        }
        const changed = cold || (repair && page === 'symbols.rgba4444') ||
                        ((delta || failure) && page === 'menu_a.rgb565');
        assert.equal(Math.floor(statSync(native + page).mtimeMs / 1000) !== stamp, changed, page);
    }
    assert.equal((log().match(converter) ?? []).length, cold ? 7 : delta || repair || failure ? 1 : 0);
    for (const file of files) {
        const bytes = readFileSync(file);
        const album = bytes.toString('utf8', 0, bytes.indexOf(0));
        const rewritten = Math.floor(statSync(file).mtimeMs / 1000) !== stamp;
        assert.equal(rewritten, cold || (delta && album.endsWith('/Old')), file);
    }
    // The second launch reuses the fixed files even with editable PNGs.
    const packageKey = dir + '/cache/package.key';
    assert.equal(Math.floor(statSync(packageKey).mtimeMs / 1000) !== stamp, cold);
    // Check actual module starts. Reading a valid cache never needs a PNG decoder.
    const pattern = /sceKernelStartModule\(.*PSPlayerArt/g;
    assert.equal((log().match(pattern) ?? []).length, cold ? 2 : delta ? 1 : 0);
    if (mode === 'library-rebuild' || failure) {
        // Play the tone from the saved mix. Turn left twice to Settings.
        for (const key of ['rtrigger', 'cross', 'cross', 'ltrigger', 'ltrigger',
                           'down', 'down', 'down', 'down', 'down', 'cross']) await press(key);
        const prior = log().length;
        assert.ok(outputs().length > 0);
        // Confirming the initial Cancel and backing out of Rebuild must both be safe.
        for (const key of ['cross', 'right', 'down', 'left']) await press(key);
        for (const file of files) assert.equal(Math.floor(statSync(file).mtimeMs / 1000), stamp);
        for (const key of ['right', 'down', 'cross']) await press(key);
        for (let i = 0; i < 100 && (log().match(pattern) ?? []).length < 2; ++i) await delay(50);
        await delay(300);
        await capture(failure ? 'cacheFailure' : 'cacheDone', failure
            ? '4cc971b74b9e05363fd57c9afbf9956cc30c92dd53fa135c900d5938ca8b2124'
            : 'f74407a4d7f1641225a1ca88045b869b560d57328af401ba97a8c3b0de0bf7a9');
        assert.equal((log().match(pattern) ?? []).length, 2);
        for (const file of files)
            assert.equal(Math.floor(statSync(file).mtimeMs / 1000) !== stamp, !failure || file === library);
        assert.notEqual(Math.floor(statSync(packageKey).mtimeMs / 1000), stamp);
        const during = log().slice(prior);
        assert.equal((during.match(converter) ?? []).length, 7);
        for (const page of pages) {
            assert.notEqual(Math.floor(statSync(native + page).mtimeMs / 1000), stamp);
            assert.deepEqual(readFileSync(native + page), readFileSync(theme + page), page);
        }
        assert.match(during.slice(during.indexOf('YAPMPTheme')), /=sceAudioSRCOutputBlocking/);
        assert.equal(releases(), 0);
    }
    console.log('PASS', mode, 'index, artwork and source checks');
}


/**
 * Inspect the Settings footer after each damaged file and a final repair.
 *
 * The private installation starts with an incomplete Spanish translation.
 * After each warning restore the original and damage just one other input.
 * Simulated X must remain Confirm even when the saved controls conflict.
 * @returns {Promise<void>} Reject on a wrong filename or changed good image.
 */
async function checkInstallation() {
    const root = process.argv[2] + '/';
    const cache = root + 'cache/themes/classic/buttons.rgba4444';
    const stamp = root + 'cache/package.key';
    for (let i = 0; i < 200 && !existsSync(stamp); ++i) await delay(50);
    assert.ok(existsSync(root + 'cache/font.key'));
    assert.equal(statSync(stamp).size, 30 * 8);
    for (const key of ['ltrigger', 'down', 'down', 'down', 'down', 'down']) await press(key);
    await capture('missingES', 'd3604014fb43978a19d44f465641d49c205c6e9806c6f2a44af10d50064da968');
    copyFileSync('src/languages/es.ini', root + 'language/dictionary/es.ini');
    const original = readFileSync(theme + 'buttons.rgba4444');
    const icon = 'themes/classic/icons/circle.png';
    const font = 'language/fonts/shinonome14.bin';
    const badFont = readFileSync(root + font);
    badFont[80] ^= 1;
    // A flipped bit leaves both the length and the executable header intact.
    // A checksum failure must prevent even an attempted PSP loader call.
    const module = 'codecs/theme.prx';
    const badModule = readFileSync(root + module);
    badModule[badModule.length - 1] ^= 1;
    const tests = [
        ['wideEN', 'language/dictionary/en.ini', readFileSync(root + 'language/dictionary/en.ini', 'utf8')
            .replace('settings=Settings', 'settings=This text cannot fit the tab'), 'da6b9801efb07876fe796f8f39b358dec6253e03a8c10ef812ca11bfccf55262'],
        // Repeat a valid key. This catches malformed edits even when
        // every line has a supported character set and width.
        ['duplicateEN', 'language/dictionary/en.ini', readFileSync(root + 'language/dictionary/en.ini', 'utf8')
            + '\nsettings=Settings\n', 'da6b9801efb07876fe796f8f39b358dec6253e03a8c10ef812ca11bfccf55262'],
        ['keyConflict', 'store/controls.ini', '[navigation]\nconfirm=CIRCLE\nback=CIRCLE\n', '517fd81fe0395a5aa12cf0a833ba6113c547033a46fd729e6f029f2a951f415d'],
        ['invalidDelay', 'store/display.ini', '[display]\nreturn_seconds=5x\n', '9c1c5b63d28ff6d39919c744fe0d52086589c952adcb6a9eeee1dfbe62147146'],
        ['damagedFont', font, badFont, '6d0d14859447c9ae991b1d1c9bcc22aed0757e22efaf14252e6c5d22a11c9d4b'],
        ['invalidColors', 'themes/classic/theme.ini', '[colors]\nbrowse_ink=ZZZZZZ\n', 'c6f6908adce272dbde7b939dc30f3d045b78c863504ea8d23e28cc0394c16898'],
        ['invalidOpacity', 'themes/classic/theme.ini', '[colors]\nmenu_shadow=1234567\n', 'c6f6908adce272dbde7b939dc30f3d045b78c863504ea8d23e28cc0394c16898'],
        ['missingKey', icon, null, '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['wrongSize', icon, readFileSync(theme + 'icons/song.png'), '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['wrongType', icon, 'this is not a PNG', '0ed97d860028aae884299a2f25e53b547c4c2eac27a6c702d4a9888d66b5f052'],
        ['badModule', module, badModule, '780fea48425a87bc3b028ece6a73b521436a72d5f39af3d3da6baf462b4c3479'],
        ['shortModule', 'codecs/ffmpeg.prx', 'partial', '9caecffbdcfaf9f9dea11ee67b24da4ffc9c631c049f343e430e304a98947d60'],
        ['missingNotice', 'licenses/libogg.txt', null, '401e0f9a66e752dff7a5ad80f389b31f7d98870a8da9bc6a53f3bdd9b375f320'],
        ['badFallback', 'themes/classic/colors.rgba8888', Buffer.alloc(56), '46fad259030c11696999c1acbd840b70caa9ee0fbbe5bc9b6c9287afebcaadd4'],
        ['validAgain', null, null, 'f74407a4d7f1641225a1ca88045b869b560d57328af401ba97a8c3b0de0bf7a9']
    ];
    for (const [name, file, data, expected] of tests) {
        const prior = log().length;
        const previous = statSync(stamp).mtimeMs;
        const before = file && readFileSync(root + file);
        if (file && data === null) unlinkSync(root + file);
        else if (file) writeFileSync(root + file, data);
        for (const key of ['right', 'down', 'cross']) await press(key);
        // A rebuild reads every package file before the PNG converter.
        // Wait for that pass, then let the spinner settle before capture.
        for (let i = 0; i < 200 && statSync(stamp).mtimeMs === previous; ++i) await delay(50);
        assert.notEqual(statSync(stamp).mtimeMs, previous, name);
        await delay(1400);
        await capture(name, expected);
        const attempts = log().slice(prior);
        if (name === 'badModule')
            assert.doesNotMatch(attempts, /sceKernelLoadModule\(.*theme\.prx/);
        if (name === 'validAgain')
            assert.match(attempts, /sceKernelStartModule\(.*YAPMPTheme/);
        assert.deepEqual(readFileSync(cache), original);
        if (file) writeFileSync(root + file, before);
    }
    console.log('PASS installation checks and recovery without restarting');
}

/**
 * Check the same incomplete installation across five repairs. Even a
 * missing theme must leave an exit prompt. A tab or play command cannot
 * reach the player until the next healthy launch.
 * @returns {Promise<void>} Rejects on a wrong filename, bypass or failed exit.
 */
async function checkRequired() {
    const name = process.argv[3].slice('library-'.length);
    const expected = {
        noEnglish: '411fa0837ea3b321749d8ffb92ec5bf7d99ce1ba76cc6009fcab165b4f48a8a9',
        noClassic: '2b6286919f3fac18f024583ad758992bc14b056ce51f184f3f49d8fc726604b1',
        noHeader: '670365e4a3b3ab0ddcd858aa315cecd0a6f36ee9af8ad9c06dc9df79565f543f',
        noFlac: 'e96deb073dd7a6b4e0148c4907c2f32502af5a560b48c79ab9ba2bb083afdefd',
        noGuard: 'b91bda0f5069d4e8af08bb678f9ab852332883c6e9650ce63cb9c78d97d8b376',
    };
    if (name === 'restored') {
        // Removing only folder_selected.png makes rows 220..239 a copy
        // of 200..219. Wait for conversion, then check the actual margin.
        const cache = process.argv[2] + '/cache/themes/classic/';
        for (let i = 0; i < 200 && !existsSync(cache + 'menu_a.rgb565.key'); ++i) await delay(50);
        sheets[1].copy(sheets[1], 220 * 64, 200 * 64, 220 * 64);
        assert.deepEqual(readFileSync(cache + 'symbols.rgba4444'), sheets[1]);
        await capture(name, emptyPlayer);
        assert.match(log(), /sceKernelCreateThread\(psplayer_files,/);
        assert.equal(readFileSync(process.argv[2] + '/store/settings.ini', 'utf8'),
                     '[theme]\nactive=classic\n');
        return;
    }
    const image = await capture(name, expected[name]);
    for (const button of ['select', 'rtrigger', 'start']) await press(button);
    assert.equal(await capture(name + 'Locked', image), image);
    assert.doesNotMatch(log(), /sceKernelCreateThread\(psplayer_(files|audio),/);
    await request('input.buttons.send', { buttons: { cross: true } });
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    console.log('PASS exit-only repair', name);
}


/**
 * Check a cold Dark Mode or Schwarzwalder install, a Spanish restart and a missing drawing.
 * Each run restores the same song. Only the selected theme may supply
 * foreground colors, menu strips and the two hidden icon margins.
 * @returns {Promise<void>} Rejects if the player mixes or rewrites sheets.
 */
async function checkDarkMode() {
    const root = process.argv[2] + '/';
    const mode = designRun[2];
    const cache = root + 'cache/themes/' + activeTheme + '/';
    const pages = readdirSync(theme).filter(name => /\.(rgb565|rgba4444|rgba8888)$/.test(name));
    assert.equal(pages.length, 8);
    for (let i = 0; i < 250 && !existsSync(cache + 'colors.rgba8888.key'); ++i) await delay(50);
    for (const page of pages) {
        assert.deepEqual(readFileSync(cache + page), readFileSync(theme + page), page);
        if (mode === 'es') assert.ok(statSync(cache + page + '.key').mtimeMs < Date.UTC(2002, 0));
    }
    await delay(350);
    // Check all visible pixels too. Correct hidden icon rows alone
    // cannot tell us whether white text appeared on the wrong background.
    // Both cherry designs share the same layout but have different
    // pixels. A missing note must restore the very same Classic frame.
    const references = {
        dark_mode: {
            enPlayer: 'e9caddca22d8b514d87d40337973a3ea44a87667dfe334c2af08566e88780db0',
            enPlaylist: '7e1edf8276fa87f70fce611f2fb9fa26369b5a668ca406c5a0e51f05cc13287d',
            enBrowse: '9d9730267c603694ebc43d187aef02f6819506650e221bb9f5d0e585712ed142',
            enMenu: '60f0649586a62b767614c7aaaa671a2fa1d8b228dbaed45d44e05672151b3c57',
            enSettings: '7411d57835ecb9ac4d8b2674149d12a1e49e159ebb0511afcb81bc876fbe6122',
            esPlayer: '5ba6478aff8218c9e98564efe38974ef48385556f102de82a97d82c97f4d4a78',
            esPlaylist: '7afbfec3aa776cd6c6bdf5444fc12ead9f15ecfc42670078385799519f5c6ef7',
            esBrowse: 'a2078cf93d85528d9e8cbae846d72263a33844591e7d366150ecbf5aee538e93',
            esMenu: '6356e02fb4ccf23139d4744d6bbff276a3d0e4ec71d362f9e462a22886f049a6',
            esSettings: 'dbc85c6c3acd87256d035ac39917d0437c49d76b64615d0467172d26b11f4ebf',
        },
        schwarzwalder: {
            enPlayer: 'd275f906f48e1bba8c4015150c25ec0b5265e92d639371ee65dea06567b3f15b',
            enPlaylist: '39496e9c214ae4539a4970f7d3135501df283d700b20e4e2e6805eae9557866c',
            enBrowse: '49e06156762fb2c08bcf5bdeebba7f43cea05f841ca57de6bae4e2f0171601d8',
            enMenu: '35404994daf519e743296ce5961cdcb49f1e421d1d8ff3ad5afcacfd84d6c56a',
            enSettings: '3b2d17d8eb83a8938b056002dd68520864a702a360956d5fcf97741dd3a22cf7',
            esPlayer: '1177adb3a0dfcac38e31ffeb047abbbf7f760c0fed6c48542c88b3af14032852',
            esPlaylist: 'baaaea30d1ade6a1ad28e069c15cef5acb7a09cbfc6eb92f4bb8df18c3dd4175',
            esBrowse: 'c4cb4856d94d5dd1fd4ddc5b12a31dbe7fd369d367f8ce85f93d615d978a37e8',
            esMenu: 'fe3aae2f81cb13d490523b8c29b502636240f3884bbc77ca931bd24cf198d26c',
            esSettings: '072c46829ad648014c7173bb171d9276e6ee40f9506864de4adf81d608f6224b',
        },
        schwarzwalder_black: {
            enPlayer: '7b3eb92f0f42f128f39802c94942368b4716e4e89a8c41084933f1f5b717ee87',
            enPlaylist: '95db6758682f815430afec441387f8072888f2ef58afc33129cdabc927c00e12',
            enBrowse: '8cbf75a865b28d812b79cc67833ff6884ef0fe8a6f86284313bf39050f77a798',
            enMenu: '988bd7a98fa5133b964999c06aa869aac6ed79f291475e79c626744358fc2441',
            enSettings: '62633e298cdd61a4699e3140c1ef375334f96c63454d80e68676e7865d71381e',
            esPlayer: 'f83274fbf09797f5c9925b845efc88140af67119e9c086a799bbc17ac751bcfb',
            esPlaylist: '9bdab54ff6a3a20fb596fd669d23b7248b249b80670be15f3d8e42f0036e897e',
            esBrowse: '27b453aa7b38de6d6bbca03d94d3078707b41450171a18c16f0c200bd68f457c',
            esMenu: 'fa497e199c23bcd137f3689acdaf025061b23c80a084587f2f520d3e791a5049',
            esSettings: '7454029f6d9b13a53745f7dca42003ba477ad655e73a0be02c1a559e8fc28cbb',
        },
    };
    const frames = mode === 'fallback' ? {
        fallbackPlayer: 'bb2e4a61af2b25bf6730502f7c31128d4d88cbae3f2af3b098e8d35c705e3d98',
    } : references[requestedTheme];
    await capture(mode + 'Player', frames[mode + 'Player']);
    if (mode !== 'fallback') {
        assert.ok(!existsSync(root + 'cache/themes/classic/'));
        await press('rtrigger');
        await capture(mode + 'Playlist', frames[mode + 'Playlist']);
        await press('rtrigger');
        await capture(mode + 'Browse', frames[mode + 'Browse']);
        await press('start');
        await capture(mode + 'Menu', frames[mode + 'Menu']);
        await press('circle');
        await press('rtrigger');
        await capture(mode + 'Settings', frames[mode + 'Settings']);
    }
    assert.equal(readFileSync(root + 'store/settings.ini', 'utf8'), '[theme]\nactive=' + requestedTheme + '\n');
    console.log('PASS', requestedTheme, mode);
}


/**
 * Compare the menu, both button margins and continuing audio across live
 * changes. A broken candidate must leave the current frame usable. Save
 * only on a normal exit and reopen the same selection in Spanish.
 * @returns {Promise<void>} Rejects on a mixed theme, lost sound or wrong save.
 */
async function checkThemePicker() {
    const root = process.argv[2] + '/';
    const ini = root + 'store/settings.ini';
    const reload = process.argv[3] === 'library-picker-reload';
    // Compare the visible marker and notification as well as the GPU
    // pages. A failed switch must leave Current on Dark Mode.
    const screens = {
        'themeRoot': '19d65ee0e8873342e94d4449bd82313f80ebada6616e5f8218afee96d08d2737',
        'classicCurrent': 'bd9cacfa8a9aa265f5507d77587bfaeb14cbeb2b97724f162a809133e249bc7b',
        'live-dark_mode': '1bf14935a23a48e3f7a96151db6c6388fb5c6f7874c3052d6aaad7cd9c931893',
        'themeFailure': 'e8abd78bafb47e71e625a09de1f3e2ee9ac8f8612b9ce2f88ba22e2e01c0860c',
        'live-schwarzwalder': 'c5d10af75d26aa46565d29a5fa783200de5585785efac06f3c869da2277d3191',
        'live-schwarzwalder_black': '9b5f51eaae736b75075e6de52512d7e5c2ad6c7d7b6ef23951ba499e5be96a1c',
        'themeApplied': '77fe16c74b5e23ee3e32102182db4b08c5b06e6ce10d4ae370162c759d64001b',
        'spanishRoot': '5a59bb6289d592b28f13c64ca8be41f701496301a3ed8079c7c4bab38a9529fb',
        // Tema and Actual are Spanish. Classic and Dark Mode still
        // come from the same folder names used by the English picker.
        'spanishCurrent': 'eaef87f09594eb25e9e6de7d7c8904776c9008ca645e6d26bab476e54646a0c3',
    };
    const cache = root + 'cache/themes/' + activeTheme + '/colors.rgba8888.key';
    for (let i = 0; i < 300 && !existsSync(cache); ++i) await delay(50);
    assert.ok(existsSync(cache));
    await delay(400);
    if (!reload) await press('cross');
    await press('ltrigger');
    for (let row = 0; row < 6; ++row) await press('down', true);
    const rootView = reload ? 'spanishRoot' : 'themeRoot';
    const settings = await capture(rootView, screens[rootView]);
    await press('right');
    if (reload) {
        await capture('spanishCurrent', screens.spanishCurrent);
        assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=schwarzwalder_black\n');
        console.log('PASS theme reload in Spanish');
        return;
    }
    await press('down');
    await press('circle');
    await capture('themeCancel', settings);
    await press('cross');
    await capture('classicCurrent', screens.classicCurrent);
    // Confirm one name at a time. A missing normal icon in the next
    // folder must never overwrite either of the current button sheets.
    const song = root + 'themes/schwarzwalder/icons/song.png';
    const original = readFileSync(song);
    for (const folder of ['dark_mode', 'schwarzwalder', 'schwarzwalder_black']) {
        await press('down');
        if (folder === 'schwarzwalder') {
            unlinkSync(song);
            await press('cross');
            await delay(350);
            await capture('themeFailure', screens.themeFailure);
            writeFileSync(song, original);
        }
        const before = outputs().length;
        assert.ok(before > 0);
        await press('cross');
        const dir = root + 'themes/' + folder + '/';
        const key = root + 'cache/themes/' + folder + '/colors.rgba8888.key';
        for (let i = 0; i < 300 && !existsSync(key); ++i) await delay(50);
        assert.ok(existsSync(key), folder);
        await delay(300);
        sheets[0] = readFileSync(dir + 'buttons.rgba4444');
        sheets[1] = readFileSync(dir + 'symbols.rgba4444');
        await capture('live-' + folder, screens['live-' + folder]);
        for (let page = 0; page < 2; ++page) {
            const reply = await request('memory.read', {address: 0x04000000 + page * size, size});
            const bytes = Buffer.from(reply.base64, 'base64');
            for (let y = 0; y < 256; ++y) {
                const offset = 1024 * y + 960;
                assert.ok(bytes.subarray(offset, offset + 64).equals(sheets[page].subarray(y * 64, y * 64 + 64)));
            }
        }
        assert.ok(outputs().length > before, folder);
        assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=classic\n');
    }
    await press('left');
    await capture('themeApplied', screens.themeApplied);
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=schwarzwalder_black\n');
    console.log('PASS live picker, cancellation, failed switch, audio and save');
}
