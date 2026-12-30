# Checking playback in PPSSPP and on the PSP-3000

The mono test now compares the exact 03:00 total outside the usual
moving-clock mask. Both a constant-rate mono MP3 with Info and a
variable-rate stereo MP3 with Xing must match the two Opus controls.
A separate local check exercised 22 inputs on both metadata paths, including
missing and impossible counts, VBRI and explicit tag precedence.

Run `bash scripts/ppsspp-test.sh --mono` to follow [MP3 module ownership](mp3-module.md) across Stop and a change to Opus.

Run `bash scripts/ppsspp-test.sh --aac-main` with `AAC_MAIN_FFMPEG` pointing to an encoder with `-aac_pred`. Check channel separation, mono duplication and thread cleanup before trying [rows 57–60](aac-main.md) on the PSP.

The [launcher](../scripts/ppsspp-test.sh) creates a private Memory Stick,
starts PPSSPP Headless and runs the [test client](../tests/ppsspp-navigation.mjs)
over a debugger connection isolated on loopback. The client reads memory
and sends button presses. Each run saves screenshots and a filtered log
under `tmp/ppsspp-tests/run.*/`. These local results are ignored by Git.

See [the six format and rate checks](007-formats.md#technical-checks)
for PPSSPP results and the separate listening verdict.

## Startup library

Run `bash scripts/ppsspp-test.sh --library` for the
[six-launch library check](library-refresh.md#checklibrary). The disposable
card outlives each emulator process so the next launch can read the previous
index. Run `bash scripts/ppsspp-test.sh --artwork` separately for the
picture conversion and playback checks.

## Shuffle and loop

Run `bash scripts/ppsspp-test.sh --shuffle` for the [three-launch check](playlist-menu.md#checkshuffle).
The first launch exercises both saved file types and the independent queue.
The second checks restoration, automatic wrap and selecting Repeat song.
The third checks the Spanish picker, cancelling an edit, manual skip,
repeating a short track twice on the same row and then turning repeat off.
Use `bash scripts/ppsspp-test.sh --playlists` for the normal end with loop off.

## Settings across launches

When a saved queue opens, START opens the queue menu. The navigation
test leaves that button up on restored launches so its first picture
shows what a listener sees before touching any button. See the
[v0.1 Settings checks](functions/settings.md#v01-on-the-psp).

Run `bash scripts/ppsspp-test.sh --settings`. The [menu check](#checksettings)
uses the first three launches of the same isolated application. It compares the default
row, a cancelled preview, the four playback options, Off and 15 seconds with
the Classic screenshots. Only a confirmed exit may change the saved delay.

The next two launches [check the language picker](#checklanguage).
First preview Español and cancel, then apply it. Check that no file
appears before exit. On the next launch, compare the four Spanish
tabs, the playing and paused controls, and the applied timer. Choose
English, then System. Confirm the saved code and unchanged display file.

The last three launches [test startup playback choices](functions/settings.md#checkstartup)
with song 2 at 01:58. Check the default at 00:00, an empty queue,
and song 1 at 00:00. Compare each screenshot, check
that the audio output stayed silent and compare the unchanged queue file
after every exit. Only the selected startup preference should change.

**Earlier language checks.** The original five launches passed after intermittent
PPSSPP debugger timeouts while reading screenshots. The tab test, all
29 host tests and the clean package check passed. A separate host probe
compared all 103 labels in both languages, simulated Spanish and unsupported
PSP settings and tested broken overrides. In a silent PSPLink run, System
opened in English. Choosing Español showed Ajustes and Reproductor with
track 9 still at 00:35. Returning to System before SELECT left no language
file and kept the saved 15-second delay.

**Language on the PSP-3000, listener review.** The listener approved the
layout on the LCD using the player with physical controls and the volume
reader. Normal shutdown wrote `choice=es`. The final display preference
was 5 seconds, down from 15 before the hands-on test. The bookmark still
named track 9 at 00:35. This run used PSPLink. The installed player was
tested in PPSSPP only.

**PSP-3000 feedback.** The listener chose 15 seconds and requested
removing the Categories heading. The live value was 15 before shutdown.
The normal exit path wrote `return_seconds=15` in `store/display.ini`.

**Revised layout, automated checks.** The packaged player passed the
three launches in PPSSPP after retrying a debugger memory read timeout.
On the PSP-3000, USB button presses opened the revised Settings tab.
Screenshots showed Display directly below the tabs and Current beside
15 seconds. Browse still showed row 8 of 10 at ten seconds. The capture
after sixteen seconds showed Now Playing on that same song at 01:58.

**Revised layout, listener review.** The listener approved the layout
in the physical-controls build with the volume reader. After normal
shutdown the delay file still held 15. The USB bridge was closed.

## Idle return in the emulator

PPSSPP Headless runs in turbo mode. Five seconds of PSP time can pass
while the debugger reads a single image. During scripted browsing the
client holds START from Now Playing. Holding it through a tab change
cannot open the menu because only a new press counts. The [tabs test](#checktabs)
releases it for both roots during playback. Neither may fade. It then
holds Right to enter the folder and [releases Right inside the queue](#waitforidlereturn)
to check the fade. A fresh START would open a menu on this folder.
The stopped Browse screen must match after 5.5 seconds. The controller test uses explicit
microsecond readings to check the exact deadline, a clock wrap, a press
during the fade, a pause at half shade, every silent playback state and the exemption for Settings.

**PSP-3000 feedback.** The listener confirmed the idle return worked on
the revised four-tab build and asked to make the waiting time adjustable
in Settings before working on playlist generation.

## Mono across formats

The mono test now compares the exact 03:00 total outside the usual
moving-clock mask. Both a constant-rate mono MP3 with Info and a
variable-rate stereo MP3 with Xing must match the two Opus controls.
A separate local check exercised 22 inputs on both metadata paths, including
missing and impossible counts, VBRI and explicit tag precedence.

Run `bash scripts/ppsspp-test.sh --mono`. Two MP3 files contain the
same tone. The first has one channel and the second has two identical
channels. Only the first earns MONO. A long mono Opus name leaves
room for both the chip and MONO. The same recording in MKA retains
both badges. Compare Browse and all four paused Now Playing screens.

## HE-AAC

Run `bash scripts/ppsspp-test.sh --he-aac` with an FFmpeg build that
includes libfdk_aac. The launcher writes two M4A files naming v1 and
v2 at the start of their descriptions, then two audio MP4 files
with the extension after the core. Rows 5 and 6 add mono v1, one at
each rate. The test compares the 2,048 left and right samples in the last
output block. Row 7 has no explicit extension. Check that it stays silent
and the next MP3 can play. See the [measured treble and test songs](aac-playback.md#mono-he-aac-v1).

The client pauses before switching tabs so turbo playback cannot
change the selected track during capture. It checks two alternating
8 KiB rows and counts rising zero crossings. At 48 kHz, a 440 Hz
tone completes 440 × 2,048 / 48,000 or about 19 cycles per block.
The two v2 rows also need about 38 cycles on the right at 48 kHz
for the 880 Hz signal. Each creates a 64 KiB thread and deletes it at
Stop. All six cases retain the same 32 KiB player thread. See the
[dedicated stereo test](he-aac-stereo.md), the original
[console comparison](he-aac.md) to verify separation and
[the music album](aac-playback.md#he-aac-music) to check transitions.

The six HE rows passed the two-bank, rate and pitch checks. Browse
and paused HE-AAC2 matched the reviewed pictures. The unsupported
file stayed silent and the recovery MP3 acquired the speaker. All six
AAC-LC checks passed too, covering both channel counts for M4A,
music-only MP4 and ADTS.

## WAV layouts

Run `bash scripts/ppsspp-test.sh --wav`. The script creates eight synthetic
recordings in the emulator. Rows 1, 2, 3 and 7 play directly. Row 5 uses
float stereo. Row 8 stores 160 for each unsigned mono sample. Only 5 and
8 may load ffmpeg.prx. Surround on 4 and 96 kHz on 6 show Unsupported
and must never reserve audio. PPSSPP matched the eight-row reference
and every pair in a 1,024-pair bank for each of the six playable rows.
Row 5 produced 8,192 on the left and −16,384 on the right. Row 8 produced
8,192 on both sides. The separate [music checks](ffmpeg-08.md#wav-fallback)
use the numbering in Format Battery.

For a separate music run, restore [Yoku](007-formats.md#wav-recordings)
at 00:05 and play through all four 42-second files. PPSSPP reported
37 × 44,100 + 42 × (48,000 + 44,100 + 48,000) = 7,515,900 pairs.
The first song ended with 468 pairs after its full blocks of 1,024.
Without the bookmark that last block holds 808 pairs. Use the exact
filename returned by the directory listing when seeding a test save.
The short name `1.wav` appeared as `1.WAV` in PPSSPP. Only the latter
matched the saved row. The longer album filenames restored correctly.

## FLAC layouts

Run `bash scripts/ppsspp-test.sh --flac`. The [launcher](../scripts/ppsspp-test.sh)
generates constant sample values in the emulator's private music folder.
The [test client](../tests/ppsspp-navigation.mjs) compares the seven rows
against a reference picture and checks 1,024 stereo pairs per valid file.
It uses × to pause before reading memory and Triangle to stop in Browse.

| Input | Left and right 16-bit values expected in memory |
| --- | --- |
| 24-bit stereo at 44.1 kHz | 8,192 and −16,384 |
| 24-bit mono at 48 kHz | −16,384 and −16,384 |
| 16-bit mono at 44.1 kHz | 8,192 and 8,192 |
| Six channels, 8,192-sample blocks or 96 kHz | No badges or audio channel for these three files |
| 16-bit stereo at 48 kHz after the failures | 8,192 and −16,384 |

The two 24-bit values have identical low bytes. A simple cast would
lose the difference between the ears. The test checks the sign and
magnitude of each result. It passed, along with `--formats` and
`--missing-flac`. Those two runs allow the known 48 kHz MP3 rejection
in this emulator. A separate run played the [four local music excerpts](007-formats.md#flac-recordings)
through their automatic transitions and reached Finished. The log counted
2 × 42 × (44,100 + 48,000) = 7,736,400 output pairs.

## Opus

Use `opusenc` from opus-tools to prepare the 44.1 kHz source. On Nix,
run `nix shell nixpkgs#opus-tools -c bash scripts/ppsspp-test.sh --opus`.
Rows 2 and 4 must show 44.1k in both tabs while using a 48 kHz output
channel. Rows 1, 5 and 6 must show 48k. The test checks [five Opus files](opus-playback.md#checks),
a switch to Vorbis with the same extension, damaged input and MP3 recovery.

## Ogg Vorbis

Run `bash scripts/ppsspp-test.sh --vorbis`. The test reuses the AAC
tone checks with the Vorbis module and checks two output banks, the
screen hashes and the 440 Hz pitch at 44.1 and 48 kHz. Pause and resume
must stop and restart 1,024-pair output. Ogg FLAC and a video-only WebM must
produce no audio. The next MP3 must play. Switch directly from FLAC to Vorbis and
verify the old module unloads before the new one starts.
Repeat with `--ogg` for OGA and OGV, `--matroska` for MKA and MKV,
and `--webm` for Ogg followed by WebM. The same visual and sound checks
apply to all four runs. See the [Matroska tests](matroska.md#limits-and-checks).
See the [reader review and listening test](vorbis-playback.md#checks).

## YAPMP name check

The PSP menu gets **Yet Another PSP Media Player** from the TITLE field in
the EBOOT package. The [clean build check](../tests/check-build.py) compares
the packaged metadata with the generated PARAM.SFO and checks the title
text. A PSPLink launch skips the menu, so use the standalone build for this
check.

**Automated results.** The build check passed. In PPSSPP, [switching
tabs](#checktabs) and [restoring a song](#checkresume) showed the new
[YAPMP label](003-now-playing.md#draw_cover) on a track without artwork.
The AAC, ADTS and WMA checks passed with their original cover images.
All 17 files copied to `ms0:/PSP/GAME/TOOLS/YAPMP` matched on readback.

**PSP-3000 feedback.** The listener reported a missing volume bar in the
standalone test. The [volume reader](003-device-status.md) was linked only
in the PSPLink volume build. The menu title fit and the missing-art label
have not been confirmed by the listener.

## AAC in Browse

For [music-only MP4](aac-playback.md#music-only-mp4), run
`bash scripts/ppsspp-test.sh --mp4` and
`bash scripts/ppsspp-test.sh --mp4-mono`. FFmpeg writes actual MP4
files with a single sound track. Both runs passed at 44.1 and 48 kHz.
The reference screens match M4A, including the title, cover and AAC
badge. The tests check pitch, pause and resume, then handle a missing FFmpeg module for Apple
Lossless MP4 before the listener selects a working MP3.

For [mono AAC](aac-playback.md#mono-aac), run both commands after building.

```sh
bash scripts/ppsspp-test.sh --aac-mono
bash scripts/ppsspp-test.sh --adts-mono
```

The launcher encodes one channel at 96 kbps. The test client expects
AAC-LC with MONO and the same timing as stereo, then compares all 1,024 left
and right samples in one output bank at each rate. A silent bank
would also give equal samples, so check the 440 Hz tone and peak
level as well. Pause must stop output and resume must produce a new
block. Both mono runs and both stereo runs below passed in PPSSPP.

Use `bash scripts/ppsspp-test.sh --adts` for [standalone AAC](aac-playback.md#standalone-aac-with-adts-headers).
The first file has ID3 credits. The second uses the filename and shows
an unknown total duration. The same decoder handles both.

Run `bash scripts/ppsspp-test.sh --aac` after building. Check the 44.1
and 48 kHz labels and both AAC-LC badge states. An Apple Lossless file
shares the extension and gets an ALAC label. The AAC test omits
ffmpeg.prx to confirm that a missing module produces no sound. Run
`bash scripts/ppsspp-test.sh --ffmpeg` to hear the same format with
the [shared reader](ffmpeg-08.md) present. A manually
selected MP3 must still play. The two tones exercise both positions
of the metadata box, before or after the music. See the [reader and
listening check](aac-playback.md#verification).

## WMA in Browse

Run `bash scripts/ppsspp-test.sh --wma`. FFmpeg on the PC makes two
ten-second test tones with credits at 44.1 and 48 kHz. Compare both
rows and the two Now Playing captures with the expected screens. Each
rate should keep the same folder JPEG even after playback fails.
The temporary installation omits the WMA module. Neither selection
should emit samples or skip ahead. Choose the MP3 manually and check
that the audio channel starts. Use the [hardware check](wma-playback.md)
to hear WMA through Sony's actual decoder.

## Early MP3 ends

**Listener report on the six-format build.** Selecting an original
44.1 kHz Kaizin MP3 sometimes gave Cannot play. After FLAC, MP3 could
give a short burst on each row and advance to the last one. The finished
player still showed 14/14 with no live audio worker. The old build had
discarded the specific decoder result by then.

**PSP-3000 diagnosis.** A separate USB-input build used zero output gain
and recorded call results in RAM. In one run the first MP3 stopped with
61 submissions and a 62nd decode in flight. In another the next track
reached MP3 module loading but never completed pool initialization. Both
workers waited on SceMediaEngineRpcWait. The second had received Stop
and had no waiter on its application event. A forced thread deletion
could free a buffer still in use. Reset PSPLink for a confirmed stuck
firmware call. These runs included debugger captures, so they do not
establish the trigger for a failure during ordinary listening.

With the debugger left alone apart from test button input, the same
hardware submitted samples at both rates for each format. Skipping through
the original 14 songs produced samples for every row. A separate full run
submitted 2,255 MP3 blocks for Kaizin and then reached Kaikai Kitan.
Returned cleanup calls did not report errors. This trace cannot tell us
why the original user run failed.

**PPSSPP reproduction.** Two disposable copies of the player used a
three-song folder. The test replaced the fourth MP3 decode result with
zero, and on the next attempt with 0x80671402. Each replacement happened
after three real blocks of sound, with most of the file still unread.
The old player created three workers and reached Finished 3/3. With the
[guard](playback-review.md#why-an-mp3-can-stop-without-finishing), one
worker made two attempts, submitted six blocks, released both channels
and reported Cannot play 1/3. Injecting only the first error allowed the
second attempt to complete and advance normally. The injected results
are deliberately absent from the distributed application.

The ordinary PPSSPP run still sent 3,609 blocks from the piano demo.
The folder, resume and six-format checks retained their previous results,
including the emulator's native MP3 limitation at 48 kHz.

**Guarded PSP-3000 retest.** With the volume set to zero in the diagnostic
build, all six combinations submitted audio. The original Kaizin MP3
delivered 2,255 blocks before moving to Kaikai Kitan. In a separate run
at normal gain with physical controls, the listener reported playback
was working. The original trigger for the stalled firmware calls remains
unknown.

## Shared tabs and exit bookmarks

**Automated checks.** The [tabs test](#checktabs) presses Cross on the playing
Browse row, verifies the Resume hint and checks that submissions stop.
One more press restarts output without releasing the channel. It also compares the empty
screen, ignores transport keys there and verifies that a stopped song
survives moving the Browse cursor. On a first run no bookmark exists
until normal exit. The file then names the stopped song at zero.

Run `bash scripts/ppsspp-test.sh --resume`. The [resume test](#checkresume)
starts five times in the same folder. First it opens a `PS1B` bookmark
in Now Playing, finds the song in its new row and converts the save to
`store/session.ini` at exit. Next it restores the song from the INI at
00:00 and exits without changing the modification time. The third launch checks
for 440 Hz audio on Cross and verifies that exit still writes zero.
The fourth opens the shortcut, chooses the last song and checks both
tabs after it ends. The file must keep its previous contents until exit.
The fifth confirms that the cleared selection survives a restart.
All five runs passed. The tabs test passed on retry. The first capture
of the player after Settings showed the end of the last track already.
The separate three-launch Settings test also passed.

**INI conversion on PSP-3000, automated.** The USB control build imported
track 8 of THE BOOK 3 at 01:58. The original filename bytes and the value
`seconds=118` survived conversion. A second launch from the INI produced
an identical screen, including the existing question marks for Japanese
glyphs. SELECT without playback left the new file's timestamp and the
15-second Display preference unchanged. These checks used the PSPLink
store on the host. An installed copy has its own save folder.

**INI conversion, listener review.** With physical controls and the
system volume bar, the listener confirmed track 8 resumed at the saved
time and reported a noticeable wait. We did not time the individual
loading steps. After the player exited, the new INI named track 9 at
00:35. Display still read 15 seconds.

The tabs test also walks through Playlist and Settings in both directions
and verifies playback continues when transport buttons are pressed there.

**PSP-3000 feedback on the first four-tab build.** The listener confirmed
the tabs work and found the pair of shoulder icons on the right unbalanced.
They asked for notifications to stay at the bottom of the screen.

**PSP-3000 follow-up.** The listener liked the split shoulder icons and
the footer notification during the 80-album trial. The first through last
cache writes spanned 28.58 seconds. Cleanup removed the test folder and
80 generated entries. The four original albums remained and all four
original cached images matched their earlier checksums.

**Earlier two-tab build.** A separate launch using its actual save reopened
Browse at song 3 of 4 and showed 05:39 on Now Playing before Cross.
A removed MP3, a cut file and a path containing a parent directory all
returned to Browse. A shorter replacement displayed 00:00 of 01:34.
The folder regression passed on retry after a debugger memory read timed out.
The clean build, tags, volume previews and incomplete theme checks passed.

**Recovery check in PPSSPP.** In a disposable build I forced
[decoder_open](playback-review.md#decoder_open) to take its cleanup
path when asked for a nonzero start. The same five-minute test passed.
This exercises [the silent retry](playback-review.md#recover_position).
The normal build also passed the resume and tab tests. The queue test
kept 25 seconds across a request and cleared it on a successful skip.

**PSP-3000.** The listener approved the new tabs. A clean exit saved
a 52-byte file under the development host's `tmp/store/` for Now Playing,
Kaizin track 1 at 00:25. On the second run the listener reported
“Cannot play” and then playback from the beginning. The first build
cleared the time on request. The revised player keeps it until confirmed
output and tries a silent decode from zero if the mid-song open fails.
The first failure did not identify a particular firmware call.
For the retry we restored the original 00:25 file. The listener confirmed
playback. SELECT left both modules unloaded, and the 52-byte bookmark
now named the same song at 00:36 on Now Playing. The bridge was closed.
This confirms playback and a later saved clock on hardware. The precise
audible starting point and which decoder path succeeded were not measured
on the PSP. Direct writes from an installed game remain a separate check.

## MP3 resume delay

**Historical offset test.** The checks now verify startup at zero with
the tones reversed. Previously the variable and constant bitrate runs passed
all five launches with the regular EBOOT. The first 290 seconds play a
220 Hz tone. Resuming at 05:00 must produce 440 Hz. A separate run of
Avant at 03:14 submitted 389 blocks of 1,152 pairs at 44,100 Hz, about
10.16 seconds, then showed the empty player.

**Muted PSP-3000 test.** A temporary build read the PSP clock in the
audio worker. The start was just before decoder_open and the end was the
first successful output call returning. Both runs used the same Memory
Stick file, private 03:14 bookmark and starting byte 7,903,365. These
figures exclude controller input time and speaker latency.

| Avant | Original | Updated |
| --- | ---: | ---: |
| Find the starting packet | 1,036 ms | 5.6 ms |
| Set up the decoder through sceMp3Init | 50.6 ms | 50.6 ms |
| Decode from zero after a failed jump | 15,338 ms | Skipped |
| Total through first output, including warm-up | 16,437 ms | 87 ms |

The original first silent packet returned `0x80671402` before the end of
input. One run stalled during recovery. The table uses the completed
retry with no intervening debugger commands. Repairing the missing
history alone took the total to 1,118 ms. The verified Info jump brought
it to 87 ms. The final empty screen matched the earlier one.

**Small packets.** The variable-rate tone used a private USB host folder,
so its 141 ms total cannot predict Memory Stick speed. The first experiment
lost the earlier bytes at the ninth packet. Keeping each available
backward distance let all ten silent packets decode without recovery.
After pausing, the screen and the exit save both showed 05:02.

**Listener check.** The listener confirmed the 03:14 Avant retry worked
on the PSP-3000 with physical controls and the volume meter. Normal exit
left only `[session]` in the private test file. The regular bookmark
remained at 00:14.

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

### [`checkDecoder`](../tests/ppsspp-navigation.mjs#L879)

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

### [`checkFileWorker`](../tests/ppsspp-navigation.mjs#L910)

The file event and thread IDs differ from the audio worker IDs. One
startup probe, a library scan, saving the new index, the cover check and
cleanup make five jobs in the demo. For five jobs the trace must contain
exactly five pairs of 1 (request) and 2 (result). The folder scenario uses the same probe, discovery
and cleanup, two cover checks, ten scans, ten badge groups and eleven
track requests including the two extra silent moves. Cache checks add
more work in small pieces. Check every pair and require at least 36 jobs. Circle at the music root keeps the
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
    // Folder visits include badges, covers and track details. Two extra
    // silent selections add two reads. The same worker also checks the
    // cache in pieces, so verify every pair including those extra jobs.
    const folders = process.argv[3] === 'folders';
    const jobs = Math.floor(signals.length / 2);
    if (!folders) assert.ok(jobs >= 5, 'Missing startup work');
    if (folders) assert.ok(jobs >= 3 + 2 + 10 * 2 + 9 + 2, 'Missing folder work');
    assert.deepEqual(signals, Array(jobs).fill([1, 2]).flat(), 'File handoff out of order');
}
```

</details>

### [`checkWorker`](../tests/ppsspp-navigation.mjs#L943)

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

### [`checkExit`](../tests/ppsspp-navigation.mjs#L991)

Run `bash scripts/ppsspp-test.sh --exit` to hold Cross at Exit, back out twice and then quit while audio is playing. The test compares the returned menu to its earlier pixels and checks that SELECT leaves playback running. The test follows
the log through teardown because process exit
closes the debugger connection. It checks the channel, worker and flag
before the final return to the system.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkAlbum`](../tests/ppsspp-navigation.mjs#L1035)

Ready may appear before the cover. Wait for the reader to unload, then
check that the idle display settles. Count clock updates from that point.
The client verifies silence at startup by counting logged calls, presses Cross and samples one output buffer. A channel release alone cannot establish audible sound or an exact duration.
The clock test counts full 1,152-frame stereo blocks at 44.1 kHz. The
presentation count must cover the whole seconds and the initial and final
screens. The upper bound also allows Loading, Playing and the two extra
device changes in the indicator preview. The meter test pauses to show
HOLD and full volume, then resumes. Each press can redraw the controls once and the next
device reading can redraw the bar once. This allows up to four extra
frames for the two presses in the meter test. List and presentation counts
after Ready must advance together for this scene. The final frame must match the empty player.

<details>
<summary>Read the full function</summary>

```js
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

### Browse song artwork

The [build test](../tests/check-build.py) compares every packed pixel
of the four new pictures with its source. It removes both selected
images and checks the copied pixels within A and across A and B.
Placing the second note at column 15 or 17 fails before installation.

In [checkTabs](#checktabs), the album reference highlights the first
song and the returning Browse reference highlights the second. Both
notes and badges must change. The existing Now Playing hashes stay
unchanged. A separate emulator directory included `Album.mp3` as a
folder, `Live.2026.MP3`, `Demo.Mp3` and an overlong stem. The folder
kept its arrow. Both suffixes became badges and the long name left
the badge clear. No audio started while moving the cursor.

The clean build, tab and resume checks passed. One folder run ended
with an unsettled debugger request after the recovery frame. The
isolated rerun passed the same reference checks and all nine workers.

**PSP-3000.** The listener approved the Browse artwork on the LCD.
PSPLink confirmed that the player and volume reader had unloaded
afterward. The host bridge was closed. This was a visual verdict.
Playback in this increment was checked separately in PPSSPP.

### Earlier checks of the physical buttons

The disposable [build test](../tests/check-build.py) compares Cross and
Play with the first slot of each sheet, replaces Play with a red BMP and
checks that the first sheet and a locally edited installation stay intact.
The [capture check](#capture) compares the physical margins with the
corresponding packed files before checking the visible pixels. The two margins can
contain different data even when two screenshots look identical.

PPSSPP passed the folder run, the six device status frames, the UTF-16
tag case, and playback and exit with a missing or truncated theme file.
The debugger timed out reading a late folder frame once. Repeating the
same run with unchanged images passed. The [hardware indicators](003-device-status.md)
in the preview use simulated values.

The user tried the original 32-bit Classic on the PSP-3000, approved the appearance and
asked to keep it. They did not report separate results for HOLD or
headphones during this icon test.

### Shared background pages

**Automated checks.** The three packed files matched every used row of
the previous Classic atlas, including padding. A disposable build passed
the size, color, replacement and rebuild tests. In PPSSPP,
[`--tabs`](#checktabs) passed with the tone playing, a pause and a
return to the same player image. The folder run timed out once during
a debugger memory read and passed unchanged on retry. The six device
status frames, UTF-16 tags and playback exit passed. With a short
`now_playing_b.rgb565`, the fallback produced the same Ready frame as
the complete Classic tab and playback still worked.

**PSP-3000.** The listener approved the shared pages visually. They
requested a common tab bar and access to Now Playing before selecting
a song. They gave no separate timing measurement or audio verdict.

### Classic backgrounds and selectable icons

**Automated checks.** The clean build installed identical output in
the release and PSPLink directories. Omitting the selected PNG repeated
the normal cell exactly. Replacing only the selected drawing with a
red square changed only that slot. Changing the text color left the
folder pixels alone. The edge styles, BMP replacement, highlight change
and preservation of locally edited files passed.

In PPSSPP, a test theme used dark normal rows, a pale selection,
a purple tab strip and a magenta square as the selected folder.
Down revealed the blue folder. Up restored the original frame hash.
A truncated background file gave the same Classic Ready frame as a
complete file. Earlier independent removal of each icon file kept
the other sheet available.

The folder, playback, six device status, UTF-16 and 17 cover cases
passed. Several debugger memory reads timed out during development.
The repeated checks passed with the same timeouts. On the three changed
reference frames the 134 pixels of the normal folder shifted from
`#1071DE` to `#1075DE` after going through RGBA4444. All other pixels
outside the clock mask matched. The selected white folder matched too.

**PSP-3000.** The listener approved the revised crisp outlines on the
first build and requested editable backgrounds and independent selected
artwork. They approved the appearance of the expanded Classic build on
the next hands-on run. The contrasting test artwork was checked only
in PPSSPP. The listener did not report a separate audio verdict.

### RGB565 screen and RGBA4444 icons

**Automated checks.** The fresh build decoded the packed Cross and Play
pixels into four channels and compared each with the top four bits of
its source. The red BMP replacement produced `0f f0` per pixel. PPSSPP
passed the folder run, all six device status captures, UTF-16 tags,
17 cover cases and playback with missing and truncated sheets. Both
the normal and preview demo reached 01:34 with 3,609 output blocks.
The [memory map](functions/framebuffer.md#where-circle-lives) explains
why both addresses and the expected screen hashes changed.

**PSP-3000.** The first hands-on run showed “Cannot play” for track
1 of 14, `01 - Kaizin.mp3`. The requested capture identified buffer
B at `0x04044000`, stride 512 and pixel format 0 (RGB565). The
Browse footer showed the physical buttons from sheet A. The capture
alone cannot identify the playback failure.
After playback recovered, the listener liked the rest of the display
and requested sharper button edges under theme author control.

### Sharp Classic outlines

At this stage the [packer](functions/asset-tools.md#texture) gave the original
21 icons hard silhouettes. The disposable build switched from sharp to smooth
and back, checked that RGB stayed unchanged in all 16,384 pixels and
verified that the original sharp file returned. A separate comparison
confirmed that omitting the setting reproduced the previous smooth
sheets byte for byte. A misspelled style failed before installation.
One folder reference capture timed out on a debugger memory read.
The replay completed without changes. The player binaries matched
the smooth test byte for byte.

**PSP-3000.** The listener confirmed playback and approved the sharp
appearance. They saw the center caption flash from Pause to Play and
back during a song change.

**After retiring the Home assets.** The clean build and PPSSPP folder
test passed. The EBOOT, volume player, reader and both installed copies
of the Classic icon sheets matched the pre-cleanup checksums. Only
Classic remained in the active source and output theme directories.

The first hardware launch lost USB before the player was confirmed.
After reconnecting, PSPLink still had the volume reader loaded. The
player launched on retry and the listener confirmed playback. They
found some icon edges choppy and suggested separate backgrounds for
regions of each tab. The artwork was unchanged during this cleanup.

### Keeping the center button still

The regular screenshot check waits for a stable picture, so a short
flash can escape it. A host probe called the real
[now_playing_render](003-now-playing.md#now_playing_render) with
Playing, Loading twice and Playing again. It recorded the Cross key
center and the x coordinate of the text drawn at y = 170. Before the
fix these went from (313, 329) to (316, 332) during Loading, then
back. The corrected renderer drew Pause at (313, 329) on all four
calls. Ready and Error still gave Play. Paused gave Resume, and the
end of the album gave Replay.

**PPSSPP.** The folder playback, status indicator and metadata checks
passed with the sharp theme references unchanged.

**PSP-3000.** The listener accepted the fix after checking the center
button during skips. After SELECT, the PSP reconnected and the module
list confirmed the player and reader had unloaded. The project bridge
was closed.

### Kaizin startup wait

The listener reported “Cannot play” on track 1 before any screenshot.
After the requested capture, track 2 stayed on “Opening”. The two
observations have different amounts of evidence. The first worker had
already exited and the player keeps no detailed record of its error.

For the second attempt the audio thread still existed. Three thread
readings showed 9,449 run clocks and 93 releases. Its wait ID belonged
to `SceMediaEngineRpcWait`, with one waiter. The player's own audio
event had RUN set and no waiter, so Pause could not explain the wait.

In this particular volume build, PSPLink reported a text base of
`0x08804000`. The matching ELF put the decoder's `stage` variable at
offset `0x000b64c0`. Reading their sum, `0x088ba4c0`, gave 3.
Derive both addresses again for a new build. In
[decoder_open](playback-review.md#decoder_open), stage 3 means both
modules have loaded. The next step is `sceMp3InitResource()`. The
worker had yet to report success for that call, reserve a handle or
supply the first compressed bytes. A stage value alone cannot prove
the exact instruction, since cleanup also keeps the stage until it ends.

The reset command timed out while USB reconnected. A fresh PSPLink
prompt and module list confirmed both the old player and reader had
unloaded before we launched the same two binaries again.

**Listening result.** With the debugger idle the listener confirmed
that both tracks now played. After SELECT the player and volume reader
were absent from the module list. The project bridge was stopped.
Keep the intermittent wait open. A successful retry rules out a
permanent inability to play either file, but does not explain why
the first attempt failed or prove that a screenshot caused the second.

**If it recurs.** Check which message the listener saw. A completed
failure needs the original SDK result, which this build does not retain.
For a confirmed stall, inspect the worker and its wait object only once
the listening test has ended. A pending Media Engine call still owns
its resources. Avoid forcing that thread to exit or starting a second
decoder alongside it. A fresh PSPLink session recovered both tracks here.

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
| Same album after relaunch with artwork.prx removed | Same red, original cache timestamp unchanged |
| One damaged color in the saved rows | Red after a new decoder start and unload |
| Cache file shortened to 4,096 bytes | Red after a new decoder start and unload |
| Only a 512 × 512 blue PNG | Blue `0000FF` |
| Broken JPEG and a half-opaque red PNG | Pink `FF7D7B` |
| Broken JPEG and a grayscale PNG | Gray `848284` |
| Broken JPEG and a half-opaque black grayscale PNG | Gray `7B7D7B` |
| Broken JPEG and a 513 × 2 PNG | Placeholder `DEE7EF` |
| Both files broken | Placeholder `DEE7EF` |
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

All 20 cases passed in PPSSPP. On relaunch the test removes the reader
from the temporary installation. It also checks that the cache file keeps
its timestamp and that the log shows no attempt to load the reader. The
damaged and shortened file cases check the module ID through unload.
Run `bash tests/check-folder-art.sh --large-jpeg` for the five large JPEG
cases. The two 1200-pixel JPEGs and both PNG crop tests compare every
pixel of the 168 × 168 region at Ready, Playing and Finished. Each run
checks the file names and contents of the temporary album before and
after playback, including any hidden files.
The [device measurements](004-mvp-alignment.md#step-6-evidence) cover
decoder allocations and time with the image bytes already in memory.

In the separate `--formats` test, a fresh album has a single cover.
Startup can prepare that cover before the first FLAC starts. The player
unloads FLAC on the switch to WAV. One 87,136-byte entry remained. The
emulator produced samples for both FLAC and WAV rates and 44.1 kHz MP3.
Native MP3 at 48 kHz still returns the firmware sample-rate error in
this emulator. Output checks verify sample data. They cannot tell us how
continuous playback sounds on a PSP.

### Startup artwork during playback

Run `bash scripts/ppsspp-test.sh --artwork` against the ordinary release.
Twenty-four nested albums share the same image bytes. This leaves time
to open Browse with Circle before the last conversion finishes. An extra Photos folder
has no song. Browse enters album 01 during startup and starts the piano.
The test requires audio blocks before a later reader start, 24 cache
files with the correct folder keys and a red picture in Now Playing. It
removes only album 02's entry in the private test directory, plays 02 and
checks that the reader stays unloaded and the entry stays absent.

For a low-memory check, change the main heap in a disposable source copy
from 4096 to 12288 KiB. Build that copy and run
`YAPMP_TEST_LOW_MEMORY=1 bash scripts/ppsspp-test.sh --artwork path/to/EBOOT.PBP`.
The extra 8 MiB keeps the reader out of the available budget. The test
requires audio output and no reader load or cache directory.

Both checks passed in PPSSPP. The 20 folder image cases also passed,
including corrupt rows and a relaunch without the reader. The earlier
hardware observations below predate the startup walk.

### PSP-3000 startup timing

The listener missed the spinner on the first run. All 13 Kaizin Formats
test covers regenerated byte for byte. The gap from the first save to
the last was 6.308 seconds, averaging 526 ms between completions.

A separate silent timing run used the PSP-3000 on external power with
PSPLink reporting 333 MHz before launch. Each of 80 temporary subfolders
on the Memory Stick held a one-second silent stereo MP3 at 44.1 kHz and
one JPEG. The first forty used the demo image (24,506 bytes). The next
forty used the Kaizin cover (305,368 bytes). Each group repeated one
image to measure variation on identical input. Different pictures of the
same size can take different amounts of time.

The disposable timing build took five microsecond readings per album on
the file worker. Subtract consecutive readings at the start of make_cover,
either side of the call to the reader, the return from make_cover and
the return from save_cover. The worker held the readings in RAM and wrote
a single report when the walk closed. The ordinary player has no recorder.
The reader and cache used the PC through USB, so these are PSPLink times.

| Mean time per thumbnail | 250 × 250 | 1200 × 1200 |
| --- | ---: | ---: |
| Check RAM, load and start reader | 63.33 ms | 62.55 ms |
| Read JPEG from card, decode and sample colors | 73.97 ms | 373.74 ms |
| Stop and unload reader | 3.39 ms | 3.39 ms |
| Checksum and cache write | 17.68 ms | 17.33 ms |
| Total work per image | 158.37 ms | 457.00 ms |
| Gap between completed files including other work | 217.3 ms | 523.3 ms |

From the first conversion to the last save the batch took 29.56 seconds.
This also includes directory checks and turns given back to the main loop.
The indicator lights only during conversion work. The time between two
saved files includes turns where the indicator can disappear.

### PSP-3000 listening check with FLAC

The regular player opened Browse with Bouto selected, a 42-second
24-bit stereo FLAC at 44.1 kHz. The listener tried the spinner and
playback together and reported that it worked. The debugger stayed idle.

All 80 temporary covers were present after the run. Host timestamps
spanned 45.20 seconds from first save to last, compared with 29.40 seconds
during the silent timing run. The median gaps were 234 ms and 598 ms
for the two sizes. The longest gap was 6.77 seconds. This includes any
navigation and song changes. It measures progress on the cache and cannot
establish CPU utilization or how long FLAC played during the run.

After exit the temporary tree and all 80 matching entries were removed.
All 22 pre-test cache filenames remained. The 13 backed-up thumbnails
still matched their originals byte for byte.

### PSP-3000 artwork check

The listener tried the build and replied “ok, is this OK?” after exiting.
The PSPLink run left two files under the host application's
`tmp/cache/artwork/`. The FLAC 44100 and WAV 44100 folders under Kaizin
Formats each had a valid path hash, 87,136 bytes and matching pixel
checksum. Their RGB565 rows were identical. Each folder is an independent
album, so replacing one source can leave the other untouched. PSPLink
confirmed the player had unloaded. This verifies creation through the
USB bridge. The restart without a decoder was checked in PPSSPP. A
standalone Memory Stick relaunch and a comparison of different album
pictures remain unverified on hardware.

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

### [`checkTabs`](../tests/ppsspp-navigation.mjs#L1098)

Run `bash scripts/ppsspp-test.sh --tabs`. Wait for the last theme cache
key and the redraw that follows it. Otherwise a perfectly idle button
press can appear to cause a redraw while the worker finishes conversion.
On the Browse sheet, the first row has 64 unused bytes. Mark four of
them just after column 479. The empty player tile occupies those same
columns on player sheet A. Only mark that sheet with a song selected,
when the renderer leaves the empty tile hidden.
The mark survives opening a folder. The first R moves to Settings,
which reuses the Browse page. The second R reaches Now Playing. Check
that the old mark is gone. Mark both player pages, then pause. Both
marks must survive. Circle returns to Browse and replaces only A.
Leave each top-level list untouched for at least 230 audio blocks.
Multiplying 230 by 1,152 and dividing by 44,100 gives just over six
seconds. The list must stay put past the default five seconds. Now
open the queue and wait. The player must fade in with the same song. Try Square in Settings too.
The [mixed list check](playlist.md#checkplaylists) adds cross-album skips.
The original song must still be playing on the way back. These probes touch only the private emulator test.
The tone has no artwork. Its playing and stopped pictures both check
the centered YAPMP label. The empty tab must still show “No song selected”.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkResume`](../tests/ppsspp-navigation.mjs#L1255)

Import an old five-minute bookmark. The first part of the recording plays at 440 Hz and the part after 04:50 plays at 220 Hz. Checking the actual samples catches a stale seek even if the clock shows zero. Also check that a silent visit preserves the INI and that finishing the queue clears the shortcut.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkFormats`](../tests/ppsspp-navigation.mjs#L1341)

Run `bash scripts/ppsspp-test.sh --formats` for one FLAC module start
across both sample rates and an unload before WAV. Repeat with
`--missing-flac` to verify two failed FLAC requests leave the other
formats playable. Check the samples delivered to the output channel as
well as the rate requested. Count upward crossings of a 440 Hz test tone.
A firmware rejection in the emulator is reported separately from sound.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkFolders`](../tests/ppsspp-navigation.mjs#L1421)

At the root, Left and Circle have nowhere to go. Up can wrap. Down should restore exactly the original screen, including the START picture.

Pause the tone, then press Right, Left and Right. Compare the Ready
screens for songs three and two and count the samples sent to the PSP.
The old channel must close and the output count must stay fixed until
Cross. The test disables the idle fade on its private card so the emulator
cannot switch tabs while it captures the Browse pause.

Each test folder fits one group of badges. Expect two frames per folder,
first the names and then the rates. Circle and Left at the root, Up at
the first row and a blocked skip must leave the picture alone. Right on
the first song leaves the output count at zero until Cross. At the end,
insert an empty folder named AAA before Album and verify the selection
follows Album to its new row. Leave song two stopped and highlight
song three. Reopening the album must show the exact earlier picture,
including the highlight on song three. No decoder should start.
Now open Now Playing, move left from song two and exit. Read the INI
to verify it saved song one, even though the browser still showed three.

Follow the cursor as Left leaves the original album. Next still uses the playing order. The last song ends on the empty player. Reopening the album finds the first highlighted song again. Down now selects song two.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkTone`](../tests/ppsspp-navigation.mjs#L241)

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

### [`request`](../tests/ppsspp-navigation.mjs#L24)

Remember whether a test already holds SELECT. The vertical tap helper
must release only keys it pressed, or the idle fade can interrupt a
later screenshot.

Install the listener before sending the request. Ignore unrelated notifications and identify the request that timed out. Reading a complete frame on a quiet tab can take longer in turbo mode, so the tab check shares the longer screenshot timeout used by Playlist.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`displayStats`](../tests/ppsspp-navigation.mjs#L76)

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

### [`capture`](../tests/ppsspp-navigation.mjs#L96)

Use the most recent display selection to read a single VRAM buffer. The
other can legitimately contain a different screen. Compare each hidden row
to the corresponding physical sheet before masking the margin. This catches
a clear that damages a key even if the current screen never draws that key.
Expect zero bits in the last 16 rows of each margin. A missing or short
file leaves its own margin black. On first use and during the [tab test](#checktabs), compare the
installed rows with page A at `0x04088000` and page B at `0x040c8000`.
The shorter Browse upload leaves the tail of A and all of B alone.
Compare the leftmost pixel of each highlight row on the LCD (51–70,
or 71–90 on return) with rows 0–19 in Browse A. For Now Playing
compare the first 31 rows with player B. Skip the page comparison
for a tab with incomplete files. Compare two visible samples after masking the
changing clock or progress area. The raw hash uses two bytes per
pixel. To save a PNG, read the unmasked buffer and expand the five,
six and five color bits to eight bits each. For example, the red value
in `0x001f` is five ones. Repeat the top three ones to get eight ones,
or 255, in the PNG. A missing display selection fails the check instead of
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
```

</details>

### [`press`](../tests/ppsspp-navigation.mjs#L200)

Turbo can turn a desktop tap into seconds of PSP time. A second
game key prevents repetition. The unused SELECT supplies that key in
the navigation tests. To test a real hold, release SELECT first and
send only the direction through the debugger.

A tap includes both the press and the release. The `finally` block
releases the button even when the wait is interrupted. Two quick R taps
take the same 280 ms as one regular tap. This keeps a fast emulator
from reaching the next song before we measure the first one's pitch.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`log`](../tests/ppsspp-navigation.mjs#L198)

Read the current filtered log from the test directory passed on the command line.

<details>
<summary>Read the full function</summary>

```js
const log = () => readFileSync(process.argv[2] + '/ppsspp.log', 'utf8');
```

</details>

### [`outputs`](../tests/ppsspp-navigation.mjs#L226)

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

### [`releases`](../tests/ppsspp-navigation.mjs#L243)

Count successful channel releases. A failed call or SDK import line must not count as a completed release.

<details>
<summary>Read the full function</summary>

```js
const releases = () => log().match(/00000000=sceAudioSRCChRelease/g)?.length ?? 0;
```

</details>

### [`openPlayerFromBrowse`](../tests/ppsspp-navigation.mjs#L1652)

Press R while a song is playing in Browse. The first tap opens Settings.
The controller must see a release before the second tap can wrap around
to Now Playing. Each call to [press](#press) sends both halves of a tap.
If a tap is lost, the next screen comparison catches the wrong tab.

<details>
<summary>Read the full function</summary>

```js
async function openPlayerFromBrowse() {
    await press('rtrigger', true);
    await press('rtrigger', true);
}
```

</details>

### [`waitForIdleReturn`](../tests/ppsspp-navigation.mjs#L1665)

While checking a row, the debugger holds Right to keep the view still.
Releasing it makes the simulated PSP idle. An instant switch would only
present one frame. The check waits for several, then the caller compares
the player and checks that the song or cursor survived.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkSettings`](../tests/ppsspp-navigation.mjs#L1686)

Three launches share the same private application folder. Choose Off
on the first, 15 on the second and cancel a preview on the third. The
reader sees the previous value until normal exit. Comparing the actual
screens checks the cursor and Current label in addition to the file.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`checkLanguage`](../tests/ppsspp-navigation.mjs#L1775)

Press Down twice from Display. The third row is Language in either
dictionary. One more Down must leave the same pixels on screen.
Keep the 15-second delay from the previous test. Cancel a highlighted
Español row and compare the original English menu. Confirm it, exit and
restart. Spanish should appear before the first button press and stay
visible through play and pause. Returning to System must survive exit
without changing the delay.

<details>
<summary>Read the full function</summary>

```js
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
```

</details>

### [`exitFromMenu`](../tests/ppsspp-navigation.mjs#L980)

Up from the first command reaches Exit in one tap even when all six actions are present. Cross on the next panel ends the process, so waiting to release that last button would talk to a closed debugger.

<details>
<summary>Read the full function</summary>

```js
async function exitFromMenu(confirm = 'cross') {
    await press('start', true);
    await press("up", true);
    await press(confirm, true);
    await request('input.buttons.send', {buttons: {[confirm]: true}});
}
```

</details>
