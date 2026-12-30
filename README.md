# Yet Another PSP Media Player (YAPMP)

Look for **Yet Another PSP Media Player** in the PSP Game menu. On the
smaller Now Playing cover panel, **YAPMP** appears when artwork is missing.
The development tools still use `psplayer` for the module and build filenames.

See the [audio format and decoder table](specs/decoder-compatibility.md)
for hardware support, software libraries, FFmpeg limitations and
[individual Format Battery results](specs/decoder-compatibility.md#format-battery-by-track).

A PSP music player written in C. Browse folders and play MP3, FLAC, WAV
and [AAC-LC in .m4a, music-only .mp4 and .aac files](specs/aac-playback.md) in order. Include
`codecs/aac.prx` for hardware AAC playback in mono or stereo at 44.1 and 48 kHz. An M4A
file containing Apple Lossless uses the [shared FFmpeg fallback](specs/ffmpeg-08.md).
Keep `codecs/ffmpeg.prx` and its licenses with the player. Use trusted local
files only with this historical library. Check the
[FFmpeg compatibility table](specs/ffmpeg-08.md#ffmpeg-fallback-compatibility)
for known limitations. **Avoid APE files** because the current decoder
can produce loud noise.
[Explicit HE-AAC](specs/aac-playback.md#he-aac-music) also plays from M4A
and music-only MP4 at those rates. The PSP decodes v1 mono and stereo in hardware.
[HE-AAC v2 stereo](specs/he-aac-stereo.md) loads `codecs/he2.prx` on
demand. Keep the bundled FDK AAC source archive and notice in `licenses/`
with the player. Both tabs mark CPU decoding with the chip.

[AAC Scalable](specs/aac-scalable.md) uses the PSP hardware decoder after a packet conversion in `codecs/scalable.prx`. Only independent base layers with the supported coding tools play.
[ER AAC-LC](specs/er-aac-lc.md) uses the same hardware via its own on-demand module, `codecs/er_lc.prx`. Both ordinary and section-resilient layouts are experimental.
[AAC-LD](specs/aac-ld.md) and [AAC-ELD](specs/aac-eld.md) play 480- and 512-sample packets through the same on-demand FDK decoder as HE-AAC v2. ELD includes [single-rate treble reconstruction](specs/aac-eld.md#eld-with-sbr).
[ER AAC-LTP](specs/er-aac-ltp.md) uses FAAD2 in `codecs/aac_main.prx` for predicted sound with ordinary or VCB11 sections in single-track M4A and MP4 files.

[AAC Main](specs/aac-main.md) and [AAC-LTP](specs/aac-ltp.md) in M4A and audio MP4 share the on-demand
`codecs/aac_main.prx` with FAAD2. **Before sharing builds**, review the
[GPL and FDK distribution questions](specs/aac-main.md#distribution-review-required).
Private testing does not resolve them.

[Experimental AAC-SSR](specs/aac-ssr.md) uses a separate `codecs/ssr.prx`.
The current test covers long windows in mono and stereo M4A and audio
MP4 at 44.1 and 48 kHz. The same distribution review applies.

[Ogg Vorbis](specs/vorbis-playback.md) uses the on-demand `codecs/ogg.prx`
reader for stereo Vorbis at 44.1 and 48 kHz in `.ogg`, `.oga`, `.ogv` and
`.ogx`. The same module plays [Vorbis in Matroska and WebM](specs/matroska.md)
(`.mka`, `.mkv`, `.webm`). A video file plays its audio only. The VORBIS
badge names the codec. The chip indicates CPU decoding. Include the matching Classic theme
and `licenses/` folder. Test with `bash scripts/ppsspp-test.sh --vorbis`.

[Opus](specs/opus-playback.md) uses the on-demand CPU decoder
`codecs/opus.prx` for mono or stereo Ogg (.opus or .ogg), Matroska and
WebM music. The rate beside OPUS comes from the file. Two .ogg files can
use different decoders. Run `bash scripts/ppsspp-test.sh --opus` with
`opusenc` from opus-tools on your PATH to test both.

[Original MiniDisc ATRAC1](specs/minidisc.md) uses `codecs/at1.prx` on
the CPU for 44.1 kHz mono or stereo .aea. Copy the current Classic theme
with the player. AT1 and the CPU warning use newly assigned icon positions.

[ATRAC3 and ATRAC3plus](specs/atrac-playback.md) use Sony's decoder
through `codecs/at3.prx`. Browse accepts unprotected stereo 44.1 kHz
recordings in .oma, .aa3 and RIFF .at3 files. Look for AT3 or AT3+.

[WMA Standard v2](specs/wma-playback.md) has a [standalone startup
path](specs/wma-startup.md) for firmware 6.61 with ARK. Keep
`codecs/wml.prx`, `codecs/wmb.prx` and `codecs/wma.prx` with the player.
The first WMA starts a temporary kernel helper. Use trusted builds.
For the PSPLink volume test, use `./pspdev.sh make volume-test` and
`PSP_APP_NAME=psplayer-volume ./scripts/psplink-run.sh` in a fresh session.

[Native FLAC](specs/007-formats.md#flac-recordings) and
[integer PCM in WAV](specs/007-formats.md#wav-recordings) support mono
and stereo, 16 or 24 bits per sample, at 44.1 and 48 kHz. The PSP plays
16-bit stereo. A chip with an exclamation point identifies
software decoding, which may use more battery. MP3 uses the PSP decoder through [codecs/mp3.prx](specs/mp3-module.md).

The [function index](specs/functions/README.md) links each function to its
explanation, full code and source location. To follow one button press,
start with [what happens when you press Cross](specs/functions/README.md#what-happens-when-i-press-cross).

Prefer pictures? Follow [one button from its file to the LCD](specs/functions/framebuffer.md#where-circle-lives).
Each source diagram is readable in a text editor. The walkthroughs also
include Mermaid diagrams for Markdown preview.

The [MVP alignment tracker](specs/004-mvp-alignment.md) records the
current architecture work. The [renderer walkthrough](specs/functions/framebuffer.md)
shows how the PSP draws the existing screens with libGU. The
[file worker walkthrough](specs/005-file-worker.md) explains how folder
scans, tags and covers reach the UI while playback continues.
The [artwork walkthrough](specs/006-artwork.md) follows one cover from
its file through the crop and into a reusable PSP texture.

## Try it in PPSSPP

1. Put a supported song in `MUSIC/` at the root of PPSSPP's Memory Stick. Subfolders work.
2. In VS Code, choose **Run and Debug → PPSSPP: Run YAPMP**. Alternatively,
   run `./pspdev.sh make` and open `release/EBOOT.PBP` in PPSSPP.
3. YAPMP opens **Now Playing**. Press **○** to jump to Browse, then
   **×** on a folder to open it or on a song to play it.

Use **L** and **R** to move one tab at a time, wrapping at either end.

**Now Playing → Playlist → Browse → Settings**

[Playlist](specs/playlist.md) finds albums and local M3U8 or M3U files at startup.
**×** or **Right** opens a list without starting playback. Press **×** on a song
to play it. **Left** or **Circle** returns to the same album or mix.
Highlight another song and press **START → [Song information](specs/song-information.md)**.
Scroll with **↑ / ↓** to see its credits, audio properties and file location.
**Circle** returns to the menu and **START** closes it. The music keeps playing.

On launch, [Playlist checks for changed albums and mixes](specs/library-refresh.md).
You can use the previous list while **Scan** moves in the footer. **Art** appears
when a cover needs conversion. Both caches live beside the player under `cache/`.

To [add a song](specs/playlist-menu.md#add-a-song), highlight it in Browse
or inside a list and press **START → Add to playlist**. This also works
on whole albums, saved mixes and folders. Folders include direct tracks only.
Inside an open saved mix or Now Playing shortcut, **Remove from playlist**
drops one occurrence from that list and keeps the audio file.
For Add, choose a saved playlist with **↑ / ↓**
and **×**, or choose **Create playlist** to start one with that song.
Choose **Now Playing** to add to the current queue in RAM. Songs may
repeat. Saved files and Now Playing are independent. On the Now Playing
shortcut in Playlist, **START** lets you save a new M3U8 or confirm
replacement of an existing M3U8 with the complete order.

Use **START** in Now Playing or on its shortcut to [shuffle or loop the queue](specs/playlist-menu.md#shuffle-and-loop).
Shuffle puts the current song first and mixes the rest without restarting playback.
Repeat offers Off, Repeat playlist and Repeat song. The choice returns with the saved queue. A new queue starts
with loop off. On a saved M3U or M3U8, confirming **Shuffle** rewrites that
file and leaves the playing copy alone.

At the top of Playlist, press **START** for [Create playlist](specs/playlist-menu.md).
Type a name on the PSP keyboard or leave it blank for the suggested number.
Finish with **START** to save an empty M3U8.
On a saved M3U or M3U8, **Delete playlist** defaults to Cancel and leaves
all songs intact. A folder with songs needs no playlist file. The [Now Playing shortcut](specs/playlist.md#now-playing-shortcut)
opens the current album or mix at the selected song, even when paused or stopped.
Saved mixes and edited queues resume in their last order. From Browse, press **R** twice
to see Now Playing. While music plays, open folders, albums, mixes and the open queue
[fade back to Now Playing](specs/003-now-playing.md#idle-return) after five quiet seconds by default.
Both top-level lists and menus stay open. Pause or Stop also keeps your list open.
Circle brings back your highlighted row. Settings stays open.

Open [Settings → Language](specs/functions/language.md) with **×** or
Right. Choose **System**, **English** or **Español**. System follows
a Spanish PSP and uses English otherwise. Confirm to switch immediately
or press **○** to cancel. A normal exit saves a changed preference in
`store/language.ini`. Edit [English](src/languages/en.ini) and
[Spanish](src/languages/es.ini) wording in the corresponding files under
`language/dictionary/` beside the game. Keep a complete `en.ini` even
when you choose Spanish. English is the default dictionary. The player loads the
[Japanese font and lookup table](specs/japanese.md#memory-and-limits)
from `language/fonts/shinonome14.bin` when a music label needs them.

In [Settings → Display](specs/functions/settings.md#return-to-now-playing),
choose **Off**, **5**, **10**, **15**, **30** or **60 seconds**. Navigate
with Up and Down. **×** or Right opens Display and applies a highlighted
delay. **○** or Left backs out without applying a preview. The Current
label identifies the applied choice. In v0.3, Settings also includes Playback,
Language, HOLD behavior, Controls, Force rebuild cache, Theme and Exit.

In [Settings → Playback](specs/functions/settings.md#playback-on-startup),
choose whether to restart the playlist from song 1, restart the last song
at 00:00 (default), or open without a playlist.
The choice takes effect on the next launch. Press × to start a selected song.

Press **START**, highlight the final **Exit** item and choose **Exit** again.
You can also use **Settings → Exit → Exit**. Back (○ or Left) returns to the
same row. SELECT is unassigned by default. Confirming the PSP’s HOME prompt
uses the same [shutdown routine](specs/controls.md#leaving-yapmp).
Normal exit saves the album, selected song and queue
in [`store/session.ini`](specs/003-now-playing.md#return-to-the-last-song).
The first run can import an existing `session.bin`. Reopening is silent.
Just looking around leaves an unchanged INI alone.
Stop keeps the song and resets its clock. When an album or mix
[ends naturally](specs/playlist.md#after-the-last-song), the shortcut
disappears and Now Playing shows **No song selected**. Normal exit
clears the previous bookmark unless another song has started.
[Follow one bookmark](specs/003-now-playing.md#return-to-the-last-song).

YAPMP sends audio at 100% channel gain. Use the PSP's physical **+/−**
buttons to set the listening volume.
Now Playing checks the headphone jack and HOLD switch. The [standalone meter](specs/volume-startup.md) and the PSPLink listening
build use the same read-only helper. Install the entire `codecs/` folder,
including `wml.prx`, `volume-reader.prx` and `volume.prx`. On supported
custom firmware the player loads its own reader at launch. Only install
trusted builds. The reader runs with kernel permissions until exit.
If it cannot start, the player hides the bar and keeps playing.

[HOLD](specs/003-device-status.md#listening-with-hold) locks app controls
immediately. After 30 ms of steady HOLD readings the picture dims for
ten seconds, then goes black. Music continues. Move the switch to the
middle to restore the current tab. The player waits for 60 ms of steady
open readings so a brief touch cannot wake it. The PSP controls the backlight.

[Settings → HOLD behavior](specs/functions/settings.md#hold-behavior)
offers Off, 0.5, 1, 2 or 3 seconds for a POWER overshoot. Volume and mute
default to Accept. On supported firmware, tap + or − for one step, hold ♪
for a second to mute and tap ♪ again to unmute. Ignore keeps those keys
locked. Normal exit saves changes in `store/hold.ini`.

By default the [POWER guard](specs/hold-guard.md) gives you one second after
leaving HOLD to overshoot into POWER and up to three seconds from
that first push to let go. Keep `codecs/power-guard.prx`
and `codecs/guard.prx` with the matching player on supported custom firmware.
The first module runs with kernel privileges. Missing support or a low
battery leaves ordinary PSP sleep available. The guard does not prevent
a forced shutdown.

Now Playing reads ID3v2.3 and v2.4 labels, including UTF-16. It prefers
the track artist and falls back to the album artist. The current font
shows a question mark for characters outside printable ASCII.
See [how labels are decoded](specs/003-now-playing.md#decode_label).

Place `cover.jpg` or `cover.jpeg` beside the songs. YAPMP also tries
`cover.png` as a fallback. JPEGs can be up to 4096 pixels per side,
with an [extra memory check](specs/006-artwork.md#large-folder-jpegs)
for progressive files. PNGs can be up to 512 pixels per side.
At launch YAPMP checks albums in the background. The small **Art** spinner
appears while a missing or damaged picture is being prepared. You can play
music during this check. Low RAM postpones conversion. Choosing a song uses
only the current picture or a saved thumbnail. Restart to discover new
images. The [64 MiB cache](specs/006-artwork.md) holds up to 769 covers.
Artwork preparation leaves the music folders untouched.

To try the [one-song demo](tests/fixtures/README.md) in an interactive
emulator, place a copy of `tests/fixtures/demo/` beside the EBOOT as
`demo/`. Open that EBOOT and press **×** on Now Playing. The demo starts
silent. Without the demo, Now Playing shows your saved selection or the empty message.

Open [Settings → Controls](specs/controls.md#remapping-buttons) to exchange
two buttons. The prompts change immediately. Normal exit saves the map.
You can also [edit `store/controls.ini`](specs/controls.md#japanese-confirm-and-back)
while the player is closed. Restart to read manual edits. The [template](src/store/controls.ini) is shared
by the installed player and PSPLink.

| Button | Browse | Now Playing |
| --- | --- | --- |
| ↑ / ↓ | Move the file selection | Unused |
| ← / → | Go up one folder or open the highlighted folder. Right on a song does nothing. | Previous or next track |
| × | Open a folder, play a different song or pause/resume the current song | Play, pause, resume or replay |
| □ | Pause or resume | Stop and keep the selection |
| △ | Stop | Unused |
| ○ | Up one folder, stay at the music root | Jump to Browse |
| L / R | Playlist / Settings | Settings / Playlist |
| SELECT | Unassigned | Unassigned |
| START | Add songs or groups and manage playlists, Exit | Shuffle, Repeat, Exit |

The **Browse** tab tries `ms0:/MUSIC/`, then `ms0:/PSP/MUSIC/`, then
`MUSIC/` beside the program. The first directory that opens wins, even if
empty. Circle stays at that directory. Each folder shows up to 128 entries,
folders first. Playback follows the displayed order from the selected song
and stops at the end. Browsing leaves that order intact. Selecting another
file replaces the list. The browser shows the song, position and elapsed
time. See the [folder playback review](specs/002-folder-playback.md).

### Installing v0.3

Extract the [v0.3 package](release/YAPMP-v0.3.zip) into `PSP/GAME/TOOLS/`
with the Categories plugin, or `PSP/GAME/` without it. Open **Yet Another
PSP Media Player v0.3** in Game. The PSP reads `DISC_VERSION=0.30`.
The new `YAPMP03/` folder has its own settings, bookmark and cache.
Your v0.2 installation in `YAPMP/` can stay in place. Both read the
same music folders and saved playlists. USB can stay disconnected.

On a fresh install, press **○** to browse, then **×** to choose a folder
and a song. Classic and English are selected. Try **L → Theme** from
Now Playing. Use **START → Exit → Exit** to save. The previous
[v0.2 package](release/YAPMP-v0.2.zip) used SELECT.

**Known issue on PSP-3000.** Putting the console to sleep during playback
can leave the screen black and force a cold boot. Close YAPMP
before putting the PSP to sleep. HOLD locks the controls and darkens the
picture while music continues.

Keep EBOOT, `licenses/`, `codecs/`, `language/`, `store/` and `themes/`
together in `YAPMP03/`. When updating that copy,
keep your existing install folder and its `store/` directory so your
bookmark and controls stay in place. Every launch requires English,
Classic and all 22 modules, including [on-demand decoders](specs/007-formats.md#what-stays-in-ram-during-an-mp3).
If you see [Incomplete installation](specs/integrity.md#required-at-launch),
exit, restore the named file from the matching release and reopen YAPMP.
The [thumbnail cache](specs/006-artwork.md) lives under
`cache/artwork/` beside EBOOT. It is safe to clear with the player closed.
Existing albums in `PSP/MUSIC/` work without
moving any files when there is no `MUSIC/` at the Memory Stick root.

Open [Settings → Theme](specs/theme-design.md#change-the-theme-during-playback).
Move with Up and Down, then press × or Right to switch while listening.
Circle or Left returns. Normal exit remembers your last confirmed choice.
Classic is the only default. Every design takes its name from its folder.
For example, `schwarzwalder_black` appears as **Schwarzwalder Black**
in every language.

To choose a [theme](specs/theme-design.md#schwarzwalder) by hand, close YAPMP and edit the existing entry
under `[theme]` in `store/settings.ini`. Set `active=schwarzwalder` for
chocolate panels or `active=schwarzwalder_black` for black panels and red
controls. Use `active=dark_mode` for blue on charcoal or `active=classic`
for the light default. Restart to apply the choice.

Start with the [fixed Classic layout](src/themes/classic/README.md).
Edit the [Classic icons](src/themes/classic/icons/) or the [background
PNGs](src/themes/classic/backgrounds/). Supply [independent folder, song and format drawings](specs/theme-design.md#selectable-icons)
for normal and selected rows. Choose [edge smoothing](specs/theme-design.md#choose-icon-edges)
in `src/themes/classic/theme.ini`. Run `./scripts/prepare-theme-assets.sh`
or build normally. Copy the complete `release/themes/` directory with
the matching EBOOT. All designs include editable pictures, a palette
definition and eight packed files. PSPLink uses the same set under
`tmp/themes/`. Only one design occupies graphics memory at a time.

| Runtime file | Stored size | Destination |
| --- | ---: | --- |
| `buttons.rgba4444` | 32 × 256 | Hidden columns in framebuffer A |
| `symbols.rgba4444` | 32 × 256 | Hidden columns in framebuffer B |
| `formats.rgba4444` | 64 × 128 | Permanent badges after the tab backgrounds |
| `browse_a.rgb565` | 512 × 152 | Main RAM → page A for Browse |
| `now_playing_a.rgb565` | 512 × 256 | Main RAM → same page A for Now Playing |
| `now_playing_b.rgb565` | 512 × 61 | Main RAM → page B for Now Playing |
| `menu_a.rgb565` | 512 × 128 | Permanent START menu backgrounds |
| `colors.rgba8888` | 56 bytes | Text, overlays and fallback colors in main RAM |

The [memory map](specs/functions/framebuffer.md#where-circle-lives)
shows how the three icon sheets and [two shared background pages](specs/theme-design.md#reuse-background-vram-across-tabs)
reach the LCD. Replace the executable and theme together when upgrading
from a build with `backgrounds.rgb565`. The new renderer ignores that file.

## Build and test

Use Bash, Docker, Python 3.9+ and ImageMagick 7 on Linux. The build, header
sync and debugger share [one SDK image](scripts/sdk-image.sh). Set
`PSPDEV_DOCKER_IMAGE` to override it. The host packs the Classic artwork
into prepared files cached in `.cache/runtime/`. Generated files go to `tmp/`
and `release/`. The installer preserves local edits and seeds missing settings.

```sh
./pspdev.sh make                   # Incremental EBOOT, ELF and PRX
./pspdev.sh make usb-input         # Optional PSPLink test PRX
./pspdev.sh make clean all         # Rebuild without resetting settings
python3 -B tests/check-build.py    # Disposable build and asset checks
python3 -B -m unittest discover -s tests
python3 -B tests/check-c-docs.py
bash scripts/ppsspp-test.sh --formats  # Test stereo output and report emulator limits
bash scripts/ppsspp-test.sh        # One-song demo with the existing EBOOT
bash scripts/ppsspp-test.sh --folders  # Separate queue and error checks
bash tests/check-folder-art.sh    # 17 cover cases with MP3 playback
```

Read the [Now Playing walkthrough](specs/003-now-playing.md), the
[folder queue](specs/002-folder-playback.md) and the
[audio worker](specs/playback-review.md). Each review links to the source
and includes the full functions. See the [roadmap](specs/roadmap.md)
for planned features.

## VS Code

On NixOS, open this folder normally with `code .`. C/C++ is a
[local workspace extension](https://code.visualstudio.com/updates/v1_89#_local-workspace-extensions).
Set it up once in the window you use for YAPMP.

1. Run **Terminal → Run Task → PSP: prepare workspace C/C++**.
   The terminal equivalent is `./scripts/project-code.sh --prepare`.
2. In Extensions (`Ctrl+Shift+X`), search for `@recommended` and expand
   **Workspace Recommendations**. On **C/C++**, choose **Install Workspace
   Extension**. If the entry is missing, run **Developer: Reload Window**
   from the Command Palette and repeat the search. VS Code requires a
   trusted workspace for this extension.
3. Open [folder_queue.c](src/audio/folder_queue.c) and hover over
   `mp3_play` in `folder_queue_play`. The tooltip should include the
   function description and its path parameter. The nearby `current`
   variable explains the -1 sentinel. Keywords such as `if` have inline
   comments. To show a symbol's hover with the keyboard, press
   `Ctrl+K` then `Ctrl+I`.

The [launcher](scripts/project-code.sh) also prepares the extension before
opening the folder if run without arguments. It uses the usual VS Code
profile. The Nix package, workspace extension and SDK headers are generated
locally and ignored by Git. Run `./scripts/project-code.sh --check` to
verify those files. Activation is a separate step in the editor above.
Use **PSP: sync SDK headers** after an SDK change and **PSP: build (Docker)**
for a regular build.

### Automated playback test on Nix

Select **PPSSPP: Test MP3 playback** and press F5. The default run
checks that the demo is silent before Cross, observes 44.1 kHz stereo
output, logs a PCM sample and checks one output-channel release.
The tests [compare the decoder and output buffer addresses](specs/003-playback-tests.md#checkdecoder)
and verify channel, decoder and worker cleanup. They also check that
file requests and results alternate on one background thread.
Run `bash scripts/ppsspp-test.sh --tabs` to check the shared VRAM pages
and continued playback across tab changes in the emulator.
Run `bash scripts/ppsspp-test.sh --resume` to verify a silent restart,
the highlighted track after resorting and audio from zero despite an old five-minute bookmark.
The separate `--folders` run checks the playback order, skipping, switching
folders, pause, resume, stop, the 440 Hz tone and malformed files. It also
checks that Skip and Stop wake a paused worker. Run
`bash scripts/ppsspp-test.sh --exit` to check that SELECT is idle and Exit releases audio.
The [test walkthrough](specs/003-playback-tests.md) explains which
observations require a human check.
Screenshots and a log are saved in `tmp/ppsspp-tests/run.*/`.

Provide PPSSPP Headless (tested on 1.20.4), Node.js 24, FFmpeg with MP3
encoding, ImageMagick, grep, util-linux, iproute2 and coreutils. Unprivileged
user and network namespaces isolate the debugger on a private loopback.
The tests follow PPSSPP's displayed buffer, count GPU lists and swaps,
and check that ignored input and a hidden clock cause no redraw.
Screen comparisons ignore the running clock. Update the expected frames
when the layout changes. Check audible sound separately.

### FFmpeg source and credits

Thank you to **RNB_PSP**, author of [PSP Music Center](https://code.google.com/archive/p/pmc/),
for the PSP port and to **Fabrice Bellard and the [FFmpeg contributors](https://github.com/FFmpeg/FFmpeg)**
for the library. YAPMP uses the two byte-order header changes from
RNB_PSP’s 2011 patch. See the [packaged notice](src/modules/codecs/licenses/ffmpeg.txt)
and [individual credits](src/third_party/ffmpeg-0.8.2/CREDITS).

For comparison, read [RNB_PSP’s original ffmpeg.c](src/third_party/psp-music-center/src/decoders/ffmpeg.c#L11)
and the [walkthrough of the original player](src/third_party/psp-music-center/README.md).
These reference files stay outside the build.

The [FFmpeg 0.8.2 source](src/third_party/ffmpeg-0.8.2/) builds offline with
the SDK. The [build rules](src/modules/codecs/ffmpeg.mk) link just the audio fallback
into [one on-demand module](src/modules/codecs/ffmpeg.c). Run
`bash scripts/ppsspp-test.sh --ffmpeg` for the [playback and memory checks](specs/ffmpeg-08.md#verification).
The PSP RAM readings require separate hardware testing.

### Manual PSP-3000 testing

Check the host with `lsusb -d 054c:01c9` before each session. A Sony PSP
Type B entry indicates a USB connection. The launcher checks for a PSPLink
prompt. Stop the project session when done so the PSP can disconnect.

After the emulator test, open PSPLink on the PSP, connect USB, and select
**PSPLink: Run YAPMP**. Use the physical controls. The launcher manages
`pspsh` for you. If another project owns the USB bridge, close it from
that project before starting a new run here.

To check the full title in **Game → TOOLS**, return to the PSP menu.
Choose **START → Exit → Exit** and stop its VS Code session first. If the
PS logo button does nothing at the PSPLink screen, leave USB connected
and run these commands from the project folder. The first two open this
checkout's bridge and check for a reply. The last command closes the
computer side after the PSP leaves PSPLink.

```sh
./scripts/psplink-host.sh start && ./scripts/psplink-wait-ready.sh && ./scripts/psplink-send.sh exit
./scripts/psplink-host.sh stop
```

### USB button testing

1. Start PSPLink on the PSP and connect USB. In VS Code, choose
   **Run and Debug → PSPLink: Run with USB input**.
2. When Browse appears, choose **Terminal → Run Task → PSPLink: Press button**.
   Highlight a folder and pick **cross** to open it. Pick **circle** to return.
   Choose **start**, move **down** to Exit and send **cross** twice.
3. Check the terminal for a receipt and the LCD for the result. One tap lasts
   one controller sample. If the task times out, check the screen before
   retrying because the reply may have been lost.

This uses Python 3 and a [separate test PRX](specs/001-development-tools/usb-input-review.md)
that reads PSPLink channel 5 through local port 10005. The physical buttons
stay active. The standard EBOOT and PRX omit this test code. To rebuild
while the app is running or after exiting, use **PSPLink: reload USB input**.

### Experimental RemoteJoy support

On the development PSP-3000, PSPLink 3.2.1 loaded
`ms0:/PSP/GAME/TOOLS/psplink/remotejoy.prx` and listed it in `modlist`.
`thlist` showed no RemoteJoy thread, and neither USB tap changed screens.
For a separate compatibility test, **PSPLink: Run with RemoteJoy** asks
for the module path. **PSPLink: Press button (RemoteJoy)** sends a 120 ms
tap on port 10004. This method has no device receipt.

### Run and Debug buttons

Use the VS Code Run and Debug panel:

- `PPSSPP: Run YAPMP` builds the project, starts the `psplayer-ppsspp` wrapper window if needed, and launches `release/EBOOT.PBP` inside it.
- `PPSSPP: reload YAPMP` rebuilds the project, keeps the wrapper window alive, and restarts PPSSPP inside it.
- `PSPLink: Run YAPMP` starts one managed PSPLink session, builds the project, and launches `tmp/psplayer.prx` on the PSP.
- `PSPLink: reload YAPMP` rebuilds and launches the regular PRX through the current PSPLink shell.
- `PSPLink: reload USB input` does the same for the USB test PRX.
- `PSPLink: Debug YAPMP` builds the project, starts PSPLink's GDB stub with `debug ./psplayer.prx`, and connects Dockerized `psp-gdb` to `localhost:10001`.

When debugger preparation fails or the debug session ends, the cleanup task
closes the USB bridge started for debugging. A separately started bridge
stays open. Use **PSPLink: stop** for manual cleanup.

For a first hardware breakpoint, open `src/main.c` and click the gutter next
to `psp_setup_callbacks();`. Select **PSPLink: Debug YAPMP**. The first
stop can be inside the SDK's startup code. Press F5 to continue to your
breakpoint. To finish, continue into the app and confirm Exit before closing
the debugger.

PSPLink 3.2.1 can reject GDB detach while execution is paused. If the app
stays frozen, reset the PSPLink session with **PSPLink: reset** while the
host bridge is running. A reset unloads other PSPLink modules too. If the
bridge has already stopped, restart PSPLink on the console before the next
run. A timeout during reset can mean the USB connection restarted before
the reply arrived. Check for the PSPLink prompt before trying again.

Run keeps the host USB bridge and PSPLink shell open. Saving files leaves
the app running. Use **Terminal → Run Task** and select the reload task
for the build you want. Pressing Stop in Run and Debug triggers cleanup.

### Which processes does Stop close?

The [Linux session launchers](specs/001-development-tools/session-review.md)
use Python 3 with `os.pidfd_open`, `signal.pidfd_send_signal` and access to
the current user's process information in `/proc`. The launcher checks
the checkout, tool and launch identifier before sending each signal.
Repeated Stop calls are safe. A copied or stale PID file cannot authorize
cleanup. Logs and the empty lock files remain available between runs.

| Action | Effect |
| --- | --- |
| PSPLink Stop | Closes this checkout's managed shell and USB bridge. |
| PPSSPP reload | Replaces the emulator inside the existing Xephyr window. |
| VS Code Stop on a held PPSSPP run | Closes the emulator and keeps the window by default. |
| PPSSPP stop task | Closes the emulator and its managed Xephyr window. |

Manual sessions and older runs without an ownership record stay open.
Close those in their original terminals. If a different X server uses
`:99`, choose another free display with `PSPLAYER_PPSSPP_DISPLAY`.
When switching displays, stop this checkout's current wrapper first.
If debugger preparation times out, VS Code receives a failure. Check
the PSP before retrying because the command may have reached the device.

### What happens during reload

Python 3 opens the command pipe without waiting. A missing pipe or one
without a reader fails immediately. A second reload cannot interrupt one
already in progress. The build runs before any command goes to the PSP.

If YAPMP is running, the task resets the PSP-side PSPLink session and
waits for its prompt. This clears in-memory player state and unloads optional
modules such as RemoteJoy. If you've already pressed Start, wait for the
prompt before reloading. The task launches the selected PRX once and checks
for a fresh confirmation from PSPLink.

The device steps share a **12-second timeout** after the build. Override
it with `PSPLINK_RELOAD_TIMEOUT` in seconds. On failure, check USB, stop the
old run and restart **PSPLink: Run YAPMP** or **PSPLink: Run with USB input**.
See the [reload walkthrough](specs/001-development-tools/reload-review.md)
for command-line options and tests.

## PPSSPP on NixOS

Install PPSSPP and Xephyr in your NixOS config:

```nix
environment.systemPackages = with pkgs; [
  ppsspp
  xorg.xephyr
];
```

Apply it:

```shell
sudo nixos-rebuild switch
```

Then use the VS Code Run and Debug option `PPSSPP: Run YAPMP`, or run:

```shell
./scripts/ppsspp-run.sh
```

The script builds incrementally through `./pspdev.sh make all`, starts a stable Xephyr wrapper window, and launches PPSSPP inside it. Xephyr is a nested X server, so Hyprland sees one normal fixed-size XWayland window while PPSSPP can be killed and relaunched inside it. The wrapper id defaults to `psplayer-ppsspp` and is written to `.ppsspp/window-id`.

The VS Code `PPSSPP: Run YAPMP` launch uses a hold mode so VS Code can restart the app without destroying the wrapper window. If VS Code terminates that held runner, it stops the current PPSSPP process but leaves the Xephyr wrapper alive. Use the `PPSSPP: stop` task when you want to close both PPSSPP and the wrapper window. Running `./scripts/ppsspp-run.sh` manually starts or reloads PPSSPP and then returns control to your shell.

When the app exits back to PPSSPP's frontend, reload keeps the wrapper window alive and restarts PPSSPP inside it:

```shell
./scripts/ppsspp-reload.sh
```

Stop PPSSPP and the wrapper window with:

```shell
./scripts/ppsspp-stop.sh
```

Wrapper sizing can be tuned with environment variables:

```shell
PSPLAYER_PPSSPP_WINDOW_ID=psplayer-ppsspp
PSPLAYER_PPSSPP_DISPLAY=:99
PSPLAYER_PPSSPP_WIDTH=960
PSPLAYER_PPSSPP_HEIGHT=544
```

You can also pass extra PPSSPP flags with `PPSSPP_FLAGS`.

For Hyprland rules, match the wrapper id/title `psplayer-ppsspp`. That is the stable window to float, resize, move, or pin to a monitor; reload only replaces the PPSSPP process inside it.

## PSPLink on NixOS

PSPLink lets the PSP load the project directly from your PC over USB. Keep the PSP-side files on the Memory Stick and run the PC-side tools natively on NixOS so USB access is not hidden inside Docker.

### Build the PC tools

Clone PSPLinkUSB:

```shell
git clone https://github.com/pspdev/psplinkusb.git ~/gits/psplinkusb
cd ~/gits/psplinkusb
```

Build only the PC-side tools. Do not use `make all` or `make -f Makefile.tools all` unless you have a native PSP SDK installed, because those targets also build PSP-side PRX files.

```shell
nix-shell -p gcc gnumake pkg-config libusb1 readline ncurses --run 'make -C usbhostfs_pc clean all'
nix-shell -p gcc gnumake pkg-config libusb1 readline ncurses --run 'make -C pspsh clean all LIBS="-lreadline -lncurses"'
```

Install the host tools:

```shell
mkdir -p ~/.local/bin
cp usbhostfs_pc/usbhostfs_pc ~/.local/bin/
cp pspsh/pspsh ~/.local/bin/
```

Make sure `~/.local/bin` is on `PATH`:

```shell
command -v usbhostfs_pc
command -v pspsh
```

### Configure USB permissions

If your account can already run `usbhostfs_pc` and connect to the PSP,
skip this step. Otherwise, check USB permissions before adding a rule.

```nix
services.udev.extraRules = ''
  SUBSYSTEM=="usb", ATTR{idVendor}=="054c", ATTR{idProduct}=="01c9", TAG+="uaccess", MODE="0666"
'';
```

Apply it:

```shell
sudo nixos-rebuild switch
```

Disconnect and reconnect the PSP after rebuilding the system.

### Copy PSPLink to the PSP

Copy the PSP-side PSPLink files into one folder on the Memory Stick. With Categories Lite, a development category works well:

```text
ms0:/PSP/GAME/CAT_Development/PSPLink/EBOOT.PBP
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink.ini
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink_user.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbhostfs.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbgdb.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbkprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/scrkprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/siokprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/remotejoy.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/debugmenu.prx
```

Without Categories Lite, use:

```text
ms0:/PSP/GAME/PSPLink/
```

On a PSP Go internal storage setup, use `ef0:` instead of `ms0:`.

### Run through PSPLink

For listening checks, leave the debugger idle from launch through Finished.
Take Ready screenshots in a separate run. Two [PSP-3000 tests](specs/003-playback-tests.md#decoder-retest-on-psp-3000)
stalled on Loading after a Ready capture.

If Browse stays on Opening even for a known working album, finish the
listening test before sending debug commands. A [Kaizin test](specs/003-playback-tests.md#kaizin-startup-wait)
recovered after a PSPLink reset and relaunch of the same build.
A reset unloads every test module. Wait for USB to reconnect and confirm
the previous player is gone before loading the volume reader and player again.

The easiest path is VS Code's Run and Debug panel:

1. Launch PSPLink on the PSP.
2. Connect USB, but do not enter normal USB storage mode.
3. Select `PSPLink: Run YAPMP` and press Play.
4. When you want to test changes, run `Terminal: Run Task` -> `PSPLink: reload YAPMP`.
5. Press Stop, or run `Terminal: Run Task` -> `PSPLink: stop`, to close `pspsh`, stop `usbhostfs_pc`, and remove this repo's PSPLink state files.

The managed session writes logs and pid files under `.psplink/`. If Play waits too long, check:

```shell
tail -f .psplink/usbhostfs_pc.log
tail -f .psplink/pspsh.log
```

For the manual two-terminal flow, build this project first:

```shell
./pspdev.sh make clean all
```

In terminal 1:

```shell
cd tmp
usbhostfs_pc
```

In terminal 2:

```shell
cd tmp
pspsh
```

From the `pspsh` prompt:

```text
./psplayer.prx
```

Cross opens Music. Circle goes back. Start exits.

For GDB debugging, keep `usbhostfs_pc` and `pspsh` running, then start `psp-gdb` against the ELF with the Docker toolchain:

```shell
source scripts/sdk-image.sh
docker run --rm --network host \
  -v "$PWD:/src" \
  -w /src/tmp \
  "$PSPDEV_DOCKER_IMAGE" \
  psp-gdb psplayer.elf
```

## Resources

- [hello world on psp-dev.org](https://psp-dev.org/doku.php?id=tutorial:hello_world)
- [psp dev forums c programming tutorials](http://forums.qj.net/psp-development-forum/158366-tut-beginner-c-programming-tutorials.html)
- [pspdev github page](https://github.com/pspdev)
