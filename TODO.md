# YAPMP project checklist

Use the [vision](specs/vision.md) and [first release specification](specs/first-release.md)
to decide what belongs in the first release. Check off a task once its
behavior has been verified. The [prototype plan](general_plan.md) records
earlier work.

## Active work on the existing player

Follow the [current listening priorities](specs/roadmap.md#current-listening-priorities)
for controls, HOLD and sleep behavior.

- [x] Inspect [song information](specs/song-information.md) via START on a song in Playlist or Browse. Approved on PSP-3000.
- [x] [Background library refresh](specs/library-refresh.md) with footer progress. Approved on PSP-3000 with four albums. Concurrent playback during a long scan verified in PPSSPP.
- [x] [Load plain text `store/controls.ini`](specs/controls.md#editing-the-controls) and update the prompts. Japanese layout approved on PSP-3000.
- [x] [Keep HOLD steady](specs/003-device-status.md#listening-with-hold) through short switch glitches in both directions. Timed replay passed in PPSSPP and on PSP-3000. The listener reported no flicker with a light touch. Firmer pressure can still release HOLD.

Follow the [roadmap](specs/roadmap.md) for playable features. Keep the
[MVP alignment tracker](specs/004-mvp-alignment.md) for earlier evidence
and deferred hardware checks.

- [x] Verify [D-pad navigation and returning to the highlighted item](specs/002-folder-playback.md#browse-checks) on the PSP. Keep track changes in Now Playing.
- [ ] Verify **Yet Another PSP Media Player** in the PSP menu and [YAPMP on a song without artwork](specs/003-now-playing.md#draw_cover) on the PSP-3000.
- [ ] Expand [audio format support](specs/007-formats.md) one format at a time. Prefer a native decoder when available. Verify playback, pause, resume, switching formats and end of track on the PSP.
- [x] Define the [first Classic theme format](specs/theme-design.md#classic-theme-definition) with replaceable colors and artwork.
- [x] [Group module sources](specs/architecture.md#where-to-find-loadable-modules) under `src/modules/codecs`, `graphics` and `system`. The clean build and [emulator checks](specs/architecture.md#checks-for-the-source-move) passed with unchanged player binaries.
- [x] Check the reorganized build from the PSP menu. The listener approved [standalone v0.3](specs/functions/settings.md#v03-on-the-psp).
- [ ] Revisit the broader code review, resource validation and optimization in a later iteration.

## First release

Use the [roadmap](specs/roadmap.md) to prioritize playable improvements.

### Development conventions

- [x] Document [C naming conventions](specs/conventions.md#c-naming).
- [x] Define [educational documentation](specs/conventions.md#educational-documentation) with Doxygen-style public interfaces.
- [x] Record the [incremental workflow and function walkthroughs](specs/conventions.md#incremental-development-and-review).
- [ ] Apply naming and documentation conventions as prototype modules are redesigned.

### Prototype and development tools

Feature 001 has a [specification](specs/001-development-tools/spec.md),
[technical plan](specs/001-development-tools/plan.md), and
[detailed checklist](specs/001-development-tools/tasks.md).

- [x] [Review the prototype](specs/prototype-review.md) and verify clean builds with and without the demo.
- [x] Add an isolated PPSSPP navigation test and optional RemoteJoy button picker to VS Code.
- [x] Verify [direct USB button taps](specs/001-development-tools/usb-input-review.md) with matching device receipts and PSP-3000 screenshots.
- [x] Fix [framebuffer timing](specs/001-development-tools/navigation-review.md#preventing-partial-frames-on-the-psp-3000) and verify the FILE screen on a PSP-3000.
- [x] Check F5 in VS Code on this Nix machine with PPSSPP.
- [ ] Fix the VS Code C/C++ IntelliSense diagnostic `identifier "__ATOMIC_SEQ_CST" is undefined C/C++(20)` and check for related errors from `<stdatomic.h>`. Verify that the workspace recognizes the PSP compiler’s built-in macros and still flags genuinely undefined identifiers.
- [ ] Repeat F5 when syncing the other laptop later.
- [ ] Diagnose RemoteJoy on the PSP-3000. USB Cross and Circle reached the host bridge without changing screens.
- [x] Verify [PSPLink reload](specs/001-development-tools/reload-review.md) on the PSP-3000 and test failures with disconnected pipes.
- [x] [Limit PSPLink and PPSSPP shutdown to the current checkout](specs/001-development-tools/session-review.md). Test stale process IDs and repeated Stop calls.
- [x] Track header dependencies. Verify that editing a header rebuilds the affected objects.
- [x] Make the default graphics reproducible from a fresh checkout. Preserve local artwork, custom themes, and user settings.
- [x] Share the build and asset preparation steps across CLI, VS Code, emulator, and USB workflows. Use one SDK image setting.
- [x] Verify emulator reload in its persistent Xephyr window.
- [x] Verify the updated launcher, reload, stop and live source breakpoint on the PSP-3000. See the [hardware results](specs/001-development-tools/tasks.md#4-cleanup-and-final-checks) and the [debugger detach limitation](README.md#run-and-debug-buttons).
- [x] Retire the unused demo and consolidate manual launches into `scripts/psplink-run.sh`. See the [MVP cleanup](specs/prototype-review.md#mvp-cleanup).

### Architecture and input

- [x] Share [one main-thread application state](specs/architecture.md#application-state) and test queue selection, Stop and replay in [C](specs/functions/app-state-test.md).

- [x] Document the [PSP-1000 baseline and PSP-3000 development hardware](specs/architecture.md).
- [x] Choose [GPU rendering through libGU](specs/architecture.md#gpu-rendering) for the interface.
- [x] Choose [native MP3 decoding and audio output](specs/architecture.md#audio-playback) behind a shared decoder interface.
- [x] Define [main, audio, and worker thread responsibilities](specs/architecture.md#threading) alongside the exit callback.
- [x] Use [PSP events for pause, cancellation and completion](specs/004-mvp-alignment.md#step-4-evidence). Keep Stop and track replacement free of thread joins.
- [x] Move [folder scans, playback order and track metadata](specs/004-mvp-alignment.md#step-5-evidence) to a sleeping worker. Reject obsolete results before display.
- [ ] Measure physical input latency and audio underruns before changing thread priorities or stack sizes.
- [ ] Implement bounded queues, idle waits, and coordinated shutdown.
- [ ] Tune priorities and stack sizes while testing audio, UI response, and library scanning together on hardware.
- [x] Choose [hybrid memory management](specs/architecture.md#memory-management) for recurring work and occasional allocations.
- [ ] Set separate PSP-1000 RAM and VRAM budgets, including thread stacks and temporary decoding space.
- [ ] Preallocate audio and graphics buffers and reuse library pages, artwork storage, and worker scratch space.
- [x] Keep playback and the current track list independent of the visible tab.
- [x] Separate the [current controls](specs/functions/controls.md) from screen behavior. Keep the existing commands and HOLD display.
- [ ] Implement the [default controls](specs/controls.md), including tap, hold, and release handling.
- [x] Load one editable `store/controls.ini` at startup. Test missing and conflicting bindings and update button prompts.

### Navigation and settings

- [x] Confirm [shared tabs](specs/003-now-playing.md#tab_bar_render) and the empty Now Playing view on the PSP.
- [x] Open Now Playing on every launch. Follow it with Playlist, Browse
  and Settings. [Four-tab navigation](specs/003-now-playing.md#four-tab-navigation)
  keeps Circle as the shortcut to Browse.
- [x] [Return to Now Playing](specs/003-now-playing.md#idle-return) after
  five idle seconds inside an open folder, album, mix or queue during playback only.
  The listener confirmed the pause fix on the PSP-3000.
- [x] Keep the two top-level lists and [START menu](specs/playlist-menu.md) open during playback.
- [x] [Playlist with album thumbnails and song rows](specs/playlist.md) confirmed on the PSP-3000.
- [x] Confirm the [Now Playing shortcut](specs/playlist.md#now-playing-shortcut) on the PSP-3000.
- [x] Choose [one of four startup modes](specs/functions/settings.md#playback-on-startup) in Playback.
- [x] Give [START menus their own theme images](specs/theme-design.md#context-menu-backgrounds).
- [x] Confirm [natural queue completion](specs/playlist.md#after-the-last-song) on the PSP-3000.
- [x] Add Settings categories and the [Display delay](specs/functions/settings.md#return-to-now-playing).
- [x] For v0.1 show only Display, Playback and Language. Add other categories when they have usable options.
- [ ] Decide where the planned music library lists belong.
- [x] Preserve the first global Display preference across restarts.
  Verified Off and 15 seconds in PPSSPP and 15 seconds on the PSP-3000.

### Files and Library

- [x] [Browse](specs/002-folder-playback.md#browse-tab) supports folder icons, song numbers, cursor restoration, a Now Playing shortcut and `PSP/MUSIC/`. The user accepted the revised navigation on their PSP.
- [x] Specify the [v1 binary layout](specs/library-format.md) and test the desktop JSON inspector with sample indexes.
- [ ] Page larger libraries beyond the current 1,024 names and 96 KiB path budget.
- [ ] If track indexing returns, check all three playback orders and artwork references in the desktop inspector.
- [ ] Measure peak RAM during scanning and browsing. Test recovery from a damaged index or interrupted replacement.
- [ ] Add Refresh Library and test added, moved, and deleted tracks as well as interrupted scans.
- [x] Browse folders and MP3s starting at `ms0:/MUSIC/`.
- [ ] Test empty, inaccessible and oversized folders.
- [ ] Defer All Songs, Artists and Genres until after this iteration. Treat each folder containing MP3s as one album.
- [ ] Start playback from either tab without moving the selection or scroll position.
- [x] Show the playing song and playback state in a compact bar while browsing.

### MP3 playback

- [ ] Isolate the MP3 adapter in its own loadable module. Today
  [decoder.c](src/audio/decoder.c) loads Sony's decoder on demand but keeps
  16 KiB of input and 9 KiB of output in the player. Preserve hardware
  decoding, quick resume, switching and error recovery. Check that other
  formats can use those 25 KiB when MP3 is idle.

- [ ] Compare the tags and duration in THE BOOK 4 track 3, UNDEAD, with [the v0.3 PSPLink result](specs/functions/settings.md#v03-on-the-psp). Include this case in the audio test collection.

- [x] Verify [single-track playback](specs/playback-review.md), pause, resume, stop, natural completion and invalid input in PPSSPP.
- [x] Listen on the [PSP-3000](specs/003-playback-tests.md#psp-3000-listening-check) and confirm Cross, natural completion and START shutdown with the USB demo.
- [x] Guard [early MP3 completion](specs/003-playback-tests.md#early-mp3-ends) and bound startup recovery to one clean retry.
- [ ] Investigate [Media Engine waits at startup](specs/003-playback-tests.md#decoder-retest-on-psp-3000) and [at 00:05 and 00:01](specs/003-playback-tests.md#psp-3000-listening-check). The [Kaizin run](specs/003-playback-tests.md#kaizin-startup-wait) also stalled on Memory Stick playback during MP3 setup. The [playlist test](specs/playlist-menu.md#loading-after-deleting-the-lists) hit the same wait on track 3 before a successful retry. Keep screenshots separate from listening runs.
- [x] Use full channel gain on every MP3 block and verify the argument in PPSSPP. Leave volume changes to the physical +/− buttons.
- [x] Repeat the [full-gain listening check](specs/003-playback-tests.md#full-gain-listening-check). Both physical volume buttons worked. The demo still sounded quiet.
- [ ] Compare the same MP3 in YAPMP and the native PSP player at the same system volume and on the same output.
- [x] Separate [native MP3 decoding, playback and PSP audio output](specs/004-mvp-alignment.md#step-3-evidence). Verify that output uses the decoder's PCM address.
- [x] Verify [silent 44.1 and 48 kHz stereo MP3 completion](specs/003-playback-tests.md#decoder-retest-on-psp-3000) on the PSP-3000. PPSSPP rejected 48 kHz during `sceMp3Init`.
- [ ] Verify paused resume with constant and variable bit rate files.
- [x] [Measure and reduce MP3 resume delay](specs/003-playback-tests.md#mp3-resume-delay).
  Avant at 03:14 went from 16.44 seconds to 87 ms through first output on the PSP-3000.
- [x] Confirm the first sound and final ten seconds of Avant with the listener.
- [x] Skip to the previous or next track in the starting folder.
- [x] Implement [Normal folder playback](specs/002-folder-playback.md). Follow the displayed order and stop after the last song.
- [ ] Apply the same playback order to Library lists.
- [x] Verify that browsing another folder leaves playback order intact and selecting a new song replaces it.
- [x] Confirm [exit-only bookmarks](specs/003-now-playing.md#return-to-the-last-song) on the PSP. Restore the album, song and time silently in Now Playing.
- [x] Migrate existing bookmarks to [`store/session.ini`](specs/003-playback-tests.md#shared-tabs-and-exit-bookmarks) on normal exit. Skip rewriting an unchanged silent visit.
- [ ] Measure the wait reported when restoring THE BOOK 3 track 8 at 01:58. Time startup to Ready separately from Cross to first sound.
- [ ] Optionally remember a second browsing location independently across launches.

### Album artwork

- [x] Choose [folder artwork before embedded front covers](specs/first-release.md#album-artwork).
- [x] Verify [embedded MP3 front covers](specs/006-artwork.md#embedded-mp3-front-covers) with the listener. Only extract a track's cover when no folder cover works. Prepare it in the background, cache it under the application's `cache/artwork/` and use the theme fallback if neither source works.
- [x] Load `cover.jpg`, `cover.jpeg` then `cover.png` during startup, reuse the folder thumbnail and [check fallback during MP3 playback in PPSSPP](specs/003-playback-tests.md#folder-artwork).
- [x] [Measure the decoders](specs/004-mvp-alignment.md#step-6-evidence) and sample rows into a reusable texture with cancellation between rows.
- [x] [Load the picture reader on demand](specs/006-artwork.md), save the finished rows once per album and reuse them after a restart.
- [x] Confirm the [startup spinner and FLAC playback](specs/003-playback-tests.md#psp-3000-listening-check-with-flac) on PSP-3000. Build the [texture cache](specs/architecture.md#album-artwork-cache) during discovery. Share folder covers across tracks. Keep every generated file inside the application folder and leave source folders untouched.
- [ ] Test the 64 MiB file budget with a reduced limit and least-recently-used eviction.
- [x] [Test different embedded pictures](specs/006-artwork.md#verification) with and without a shared folder image. Verify reuse on restart, the Playlist miniature and damaged pictures.
- [ ] Later, show miniature covers beside individual songs inside a folder in Browse. Reuse the saved 16 × 16 thumbnails. Load visible rows on the file worker, bound RAM independently of folder size and keep the theme’s music icon for misses. Measure scrolling and playback on the PSP before enabling this.
- [x] Verify [zero source image decodes](specs/cache-rebuild.md#verification) in PPSSPP on an unchanged library refresh with valid cache entries.
- [x] [Verify fixed package files](specs/integrity.md#fixed-installation-files) on first launch and rebuild. Clean builds, PPSSPP and PSPLink passed. Listener approved on PSP-3000.
- [x] [Reuse verified PRXs](specs/integrity.md#reusing-a-verified-module) when the size, date and build checksum match. Measure the full and cached checks on the same PSP.
- [ ] Test [cached PRX checks during playback](specs/integrity.md#results-for-cached-checks) on the PSP-3000 with FLAC → Opus → FLAC. Compare a first load with a return to FLAC. Listen for gaps during Force rebuild cache, check pause and resume, then repeat from the Memory Stick without USB. Include the listener's verdict.
- [ ] Verify the new checks from the standalone PSP menu, including startup of the meter and guard from the card.
- [ ] Investigate intermittent MP3 stalls in PSPLink runs with screenshots. Compare a fresh run without captures before attributing a cause. Include the MP3 and AAC startup stalls from [Format Battery](specs/format-battery.md#verification). See [the observed cases](specs/integrity.md#fixed-file-verification).
- [x] Check [themes, dictionaries, fonts and preferences](specs/integrity.md) at startup and on a confirmed rebuild. Show the failing file in Settings. Verified on PSP-3000.
- [x] The listener confirmed [Force rebuild cache](specs/cache-rebuild.md) on PSP.
- [ ] Test changed covers, interrupted writes, low storage, cache deletion, and playback before the first scan.
- [ ] Test oversized, invalid, and valid PNG and JPEG images during playback on the PSP-3000.

### Now Playing

- [x] Document the [one-song prototype and individual functions](specs/003-now-playing.md) with the [PPSSPP test evidence](specs/003-playback-tests.md).
- [x] Check the demo on the PSP-3000 for audible output, controls and LCD presentation. The listener reported low volume.
- [x] Show the wired jack and HOLD on Now Playing. Read system volume and mute in the [PSPLink test build](specs/003-device-status.md) and hide unsupported readings.
- [x] The listener confirmed the [standalone meter](specs/volume-startup.md) works on the PSP-3000.
- [x] Verify live changes from the physical +/− buttons, HOLD and headphone insertion on the PSP-3000.
- [x] Confirm the long-press mute indication on the PSP-3000.

- [ ] Open Now Playing at launch. Before the first song, show the logo and a prompt to browse music.
- [ ] Show cover art on the left, track details and controls on the right, and progress and times below.
- [ ] Handle missing artwork, metadata, or a previously played file without blocking playback of other songs.
- [x] Read UTF-16 ID3v2.3 and v2.4 text, prefer TPE1 over TPE2, and skip embedded pictures to reach later text. The user confirmed metadata on the PSP.
- [x] Display [Japanese song titles](specs/japanese.md) in Now Playing and Browse. The listener confirmed the characters on their PSP-3000 with YOASOBI. Song information was checked separately via PSPLink.
- [x] Confirm [large folder JPEGs](specs/006-artwork.md#large-folder-jpegs) and a steady cover between songs on the user's PSP with the Eve collection.
- [x] Confirm the [steady Pause label](specs/003-playback-tests.md#keeping-the-center-button-still) when skipping tracks on the PSP.
- [x] Keep labels and artwork together while skipping within an album. The user confirmed the [transition on their PSP](specs/003-playback-tests.md#keeping-a-cover-steady-between-songs).

### Themes and rendering

- [ ] Leave a right margin for the longest badges, especially AAC-MAIN on Browse. The listener accepted the current label but noticed the tight fit.

- [ ] Before growing the 16 KiB format sheet, evaluate loading visible badges from theme RAM into fixed VRAM slots. Keep both selection states ready, avoid file access during drawing, and compare scrolling on Format Battery against the current fixed atlas.

- [x] Define START and Settings dim and shadow colors and opacity in `theme.ini`. Classic uses black and Dark Mode uses a navy tint.
- [x] Supply [editable meter fills, spinner frames, playlist dividers, an empty screen tile and fade color](specs/theme-design.md#editable-details) in [both designs](specs/theme-comparison.html).

- [x] Retire the prototype screenshot and Home theme sources. Verify a clean build and PPSSPP playback with only [Classic](specs/theme-design.md#current-visual-baseline).
- [x] Treat older `active=default` settings as Classic in memory. [Check English, Classic and every required PRX before restoring music](specs/integrity.md#required-at-launch).
- [x] Draw the existing UI with libGU and verify [shared regions and coordinates](specs/theme-design.md#texture-pages-and-coordinates) in PPSSPP.
- [ ] Compare CPU time and memory for the same Browse screen on the same physical PSP.
- [x] [Present once per visible update](specs/004-mvp-alignment.md#step-2-evidence) and verify idle frame counts.
- [x] Define [icon rectangles and screen anchors](specs/theme-design.md#texture-pages-and-coordinates) for Classic.
- [x] Pack 27 PNG or BMP sources into two sheets. [Load them into the framebuffer margins](specs/functions/framebuffer.md#load_theme) once and verify both sheets and unused rows in PPSSPP.
- [x] Review the Classic icons on the user's PSP-3000. The user approved the appearance and chose to keep it.
- [x] Verify [RGB565 buffers with RGBA4444 icons](specs/003-playback-tests.md#rgb565-screen-and-rgba4444-icons) on the PSP-3000. Both Kaizin tracks played after a reset. The listener requested sharper outlines.
- [x] Check the [sharp Classic outlines](specs/003-playback-tests.md#sharp-classic-outlines) on the PSP-3000.
- [x] Refine the 32 × 20 Classic outlines with the [crisp edge setting](specs/theme-design.md#choose-icon-edges). The listener approved them on PSP.
- [x] Give folders independent normal and selected drawings, expose the eleven backgrounds and live colors and [review Classic on PSP](specs/003-playback-tests.md#classic-backgrounds-and-selectable-icons).
- [x] Implement the first [backgrounds by tab and region](specs/theme-design.md#backgrounds-by-tab-and-region) for the Browse highlight and Now Playing header. Load one file per VRAM page.
- [ ] Draw text, icons, album art, controls, and overlays on the GPU using reusable textures and geometry.
- [x] Skip unchanged frames and verify that playback and input remain responsive.
- [x] Define the [fixed Classic layout](src/themes/classic/README.md) and document image and color replacements.
- [x] Review [normal and selected notes and MP3 badges](specs/theme-design.md#song-rows-in-browse) on the PSP-3000.
- [x] Pack [Dark Mode](specs/theme-design.md#dark-mode) beside Classic with its own buttons, icons, backgrounds, colors and cache. Select it in `store/settings.ini`.
- [x] Support installing additional theme folders without listing them in the build. See [Schwarzwalder and Schwarzwalder Black](specs/theme-design.md#schwarzwalder).
- [ ] Support per-element theme overrides and fallback to Classic for invalid or missing custom images.
- [x] [Apply a theme immediately](specs/theme-design.md#change-the-theme-during-playback), save on normal exit and restore on restart.
- [ ] Verify that drawing and switching tabs require no theme file reads.
- [x] Prototype [shared background VRAM](specs/theme-design.md#reuse-background-vram-across-tabs). Keep each tab's prepared images in main RAM and upload only when the active tab changes. The listener approved the visuals on PSP. Detailed timing remains unmeasured.

### Validation

- [ ] Test first launch, playback, browsing, and restart in PPSSPP targeting the PSP-1000.
- [ ] Repeat on the PSP-3000 with PSPLink. Check audio continuity while scrolling and switching tabs.
- [ ] Verify on a physical PSP-1000 when available and record results separately.
- [x] Compare [PSP-3000 playback timing, heap and stack readings](specs/004-mvp-alignment.md#runtime-measurements) at `-O0` and `-O2`.
- [x] [Save 304 KiB on Home](specs/004-mvp-alignment.md#home-texture-memory) with the same pixels and no extra file reads during drawing.
- [ ] Measure whole-player peak memory during browsing and playback, physical button response and untethered battery drain.
- [ ] Instrument heap calls and verify zero allocations and frees in steady-state audio and rendering loops.

## Later releases

### Files and Library

- [ ] Load the saved index immediately and update changed entries in the background.
- [x] [Check M3U and M3U8 on the PSP](specs/playlist.md#verification) with both badge states, cross-album skips and paused lists. PPSSPP also checks repeated songs.
- [x] [Create empty M3U8 playlists and confirm removal of M3U or M3U8 files](specs/playlist-menu.md).
- [ ] Verify [adding songs with START](specs/playlist-menu.md#add-a-song) on the PSP, including repeats and creation from a song.
- [x] Verify [group additions and removal](specs/playlist-menu.md#editing-a-whole-group) on the PSP with the listener.
- [ ] Define recursive folder additions with subfolder priority, format priority and track ordering. Today only direct songs are included.
- [ ] Deferred to a later release — manually reorder songs in saved playlists. Verify the order after reopening.

### International text support

- [x] Add editable [English and Spanish dictionaries](specs/functions/language.md), a PSP language default and a choice in Settings.

- [x] Load the [Japanese pack](specs/japanese.md#memory-and-limits) on demand from `language/fonts/` and keep editable menu files under `language/dictionary/`.
- [ ] Extend the [Japanese music labels](specs/japanese.md) to other writing systems. Load font sets or glyph tiles on demand in the background and reuse a fixed-size texture atlas. Test mixed-language titles and filenames within the PSP-1000 memory budget, with no font file reads during drawing.

### Hardware

- [ ] Investigate optional adaptive underclocking for longer battery life. Keep system clocks as the default. Use the [PSP power API](https://pspdev.github.io/pspsdk/psppower_8h.html) to record CPU and bus frequencies, request lower clocks during light playback and verify the result. Respect firmware overrides and restore the original clocks on exit. Check HEN, PRO and ARK-4 separately.
  - [ ] Compare battery drain and playback with the same music, volume and brightness. Check hardware and software decoding, HOLD, browsing, artwork generation, track changes and sleep/wake. Choose frequencies only after measuring audio dropouts and control response on hardware.
- [ ] Revisit optional enhancements for newer PSP models as features are added.

### Playback controls and modes

- [ ] Deferred to a later release — explore analog stick seeking within a song. Preserve immediate Left and Right track changes. Test constant and variable bit rate files.
- [x] Extend the [START menu](specs/playlist-menu.md) to Now Playing. Keep the confirmation press from reaching the screen below.

- [ ] Repeat One — replay the current track when it ends.
- [x] Repeat All — return to the first track after the last track ends.
- [x] [Shuffle](specs/playlist-menu.md#shuffle-and-loop) from START on Now Playing or its shortcut in RAM. Separately allow shuffling a selected M3U or M3U8 on disk. Never reorder an album or synchronize the two copies.

### Controls and settings

- [x] Put [Exit → Exit](specs/controls.md#leaving-yapmp) last in Settings and START menus. Leave SELECT free by default.
- [x] Verify Cancel and Quit in the physical PSP HOME prompt and restore the song and theme. Listener approved the standalone v0.3 check on PSP-3000.

- [x] [Remap buttons in Settings](specs/controls.md#remapping-buttons) with automatic swaps, bold changed actions and a confirmation in the footer. Save to `store/controls.ini` on normal exit.

### Audio test collection and PC tools

- [x] Build [Format Battery](specs/format-battery.md) as a reproducible collection under `tests/fixtures/formats/`. Include different file extensions, containers, codecs, profiles, bitrates, CBR and VBR, sample rates, channel counts and bit depths where applicable. Keep private music out of the repository.
- [x] Record each file's properties, emulator output and PSP frame counts in a private manifest. See the [platform results and retries](specs/format-battery.md#verification).
- [ ] Build a PC converter for single songs and folders using the [existing ATRAC3plus encoding recipe](specs/atrac-playback.md#reproduce-the-comparison). Support bitrate selection and `.at3` and `.oma` output. Leave source files untouched.
- [ ] Expose the same converter through a CLI, desktop GUI and local web UI. Verify converted tracks in the test collection on both platforms.

### Media formats

- [x] Implement the [16-bit stereo WAV and FLAC comparison](specs/007-formats.md) with rate and CPU warning artwork.
- [x] Move [FLAC into an on-demand PSP module](specs/007-formats.md#what-stays-in-ram-during-an-mp3). Check reuse, unload and missing-module behavior in PPSSPP and switching songs on the PSP-3000.
- [x] Retest [early MP3 endings](specs/003-playback-tests.md#early-mp3-ends) after switching formats on the PSP-3000.
- [x] Review the [compact format badges and Browse pause](specs/007-formats.md#compact-labels-and-browse-playback) on the PSP.
- [ ] Confirm both rates for all three formats by ear on the PSP-3000.
- [ ] Measure FLAC battery impact against the same MP3 at the same clock speed, volume and brightness.
- [x] [Research native WMA and a standalone decoder](specs/007-formats.md#wma-feasibility). Prefer the PSP Media Engine and avoid an FFmpeg runtime dependency.
- [x] Verify [WMA v2 stereo samples at 44.1 and 48 kHz](specs/wma-probe.md) with a temporary kernel helper and Sony’s ASF reader in PSPLink.
- [x] Listen to [Kaizin in WMA](specs/wma-probe.md#private-album-test) on the PSP with buffered output and the Classic test screen.
- [x] Confirm the first automatic WMA transition by ear.
- [x] Compare [double-buffered WMA output](specs/wma-probe.md#why-alternate-two-buffers) with the 24-slot test on the PSP-3000 and listen for crackling.
- [x] Play [WMA from Browse](specs/wma-playback.md) on the PSP-3000 in PSPLink. The listener confirmed sound and folder covers on WMA and MP3.
- [ ] Reproduce the [Lazy Cat opening error and missing thumbnails](specs/playlist-menu.md#repeat-picker-checks) after switching albums. Check the role of PSPLink and power notifications separately.
- [ ] Diagnose [Loading after long display idle](specs/wma-playback.md#long-idle-with-the-display-off). Choosing a different song recovered playback. The PSP did not suspend.
- [ ] Verify repeated WMA → MP3 → WMA transitions, automatic advance and bookmark recovery in the regular player.
- [x] Verify [standalone WMA startup](specs/wma-startup.md) on ARK 6.61. The listener confirmed clean WMA → MP3 → WMA playback from the PSP menu.
- [ ] Play the prepared 48 kHz WMA Standard recording of Kaizin in the standalone player. The 48 kHz tone passed in PSPLink.
- [ ] Test WMA Standard with genuine variable bitrate (VBR) recordings at 44.1 and 48 kHz. Check playback, duration and resume position.
- [ ] Add WMA Professional playback. Evaluate an on-demand decoder for smooth playback and measure CPU and RAM use on the PSP.
- [ ] Add WMA Lossless playback. Compare decoded samples with the original PCM and check whether an on-demand decoder keeps up on the PSP.
- [ ] Check standalone WMA sleep recovery. Keep the diagnostic separate from the release.
- [x] Check [AAC-LC in M4A](specs/aac-playback.md) on the PSP-3000 at 44.1 and 48 kHz.
- [x] Play [standalone ADTS .aac](specs/aac-playback.md#standalone-aac-with-adts-headers) through the same hardware decoder on the PSP-3000.
- [ ] Check automatic advance and bookmark timing on the device for both AAC layouts.
- [x] Verify [ATRAC3 and ATRAC3plus](specs/atrac-playback.md) in OMA and RIFF on the PSP-3000.
- [ ] Check real library `.aa3` credits, automatic advance and bookmarks.
- [x] Play [original MiniDisc ATRAC1](specs/minidisc.md) on the PSP-3000 with a separate on-demand CPU decoder and warning icon.

#### Fast playback from a saved position

Resume near the end of a long song without silently decoding everything
before it. Measure each reader first and keep fast paths that already
work. Use the [MP3 timing test](specs/003-playback-tests.md#mp3-resume-delay)
to compare early, middle and final-ten-second bookmarks on the same file.
Check the first sound against the saved position, listen for clicks and
verify the ending. Test in PPSSPP, then PSPLink, then with the listener.

- [ ] WAV and FLAC, including FLAC files without a seek table.
- [ ] ATRAC1, ATRAC3 and ATRAC3plus.
- [ ] WMA Standard through the native decoder.
- [ ] AAC-LC and HE-AAC v1/v2 in supported containers. Check raw ADTS separately.
- [ ] Vorbis and Opus in Ogg, Matroska and WebM.
- [ ] Each playable format using the [shared FFmpeg fallback](#shared-software-fallback).

#### Extend the existing readers

- [x] Align [Browse and FLAC playback](specs/007-formats.md#flac-recordings). The listener confirmed 16-bit and 24-bit mono and stereo on the PSP-3000.
- [ ] Verify 32 kHz MPEG-1 Layer III on PSP and decide how to show rates outside the current two badges.

- [ ] Play MPEG-2 Layer III MP3s at 16, 22.05 and 24 kHz. Check pitch, the rate badge and resume timing.
- [x] Play [mono AAC-LC in M4A and ADTS](specs/aac-playback.md#mono-aac). PSP-3000 playback confirmed. PPSSPP verified matching 16-bit samples in both ears.
- [x] Play [music-only MP4](specs/aac-playback.md#music-only-mp4) with one AAC-LC track. Verified mono and stereo at 44.1 and 48 kHz on the PSP-3000.
- [x] [Probe HE-AAC v1 and v2 on the PSP-3000](specs/he-aac.md). The native decoder recovered full-rate treble for both. Only v1 preserved stereo in these trials.
- [x] Confirm [native HE-AAC v1 stereo and v2 mono music](specs/aac-playback.md#he-aac-music) on the PSP-3000. The listener liked the sound. Both builds use the same AAC module.
- [x] Check the [MONO and AAC-LC badges](specs/007-formats.md#mono-badges) on the PSP-3000. The listener confirmed the badges work.
- [x] Test [ATRAC3 LP4 in OMA and RIFF](specs/atrac-playback.md#lp4-in-format-battery) on PSP-3000. Stereo tones, speed, level and resume passed. The listener noticed reduced quality on HEART BEAT. The PC copy also lost treble.
- [ ] Test other ATRAC3plus bitrates in OMA and AT3 files. Check packet sizes and resume timing for each.
- [ ] Investigate remaining ATRAC variants, including [ATRAC Advanced Lossless](https://helpguide.sony.net/ha/hapz1es/v1/en/print.pdf#page=94). Verify lossless output before claiming support.
- [x] Play [mono and stereo WAV at 16 and 24 bits](specs/007-formats.md#wav-recordings). PPSSPP verified levels and channel mapping. The PSP-3000 listening check passed.
- [ ] Explore raw `.pcm` files with explicit sample rate, sample format and channel count.
- [ ] Read WAV + CUE albums. Show each song in Browse, start it at its cue point and play across track boundaries without a gap.

#### AAC profiles and extensions

Track each [MPEG-4 audio object type](https://wiki.multimedia.cx/index.php/MPEG-4_Audio)
independently. For each open profile, obtain a valid test recording that
actually uses its distinctive feature. Compare the native PSP output with
a reference for timing, pitch and channel separation before enabling a badge.
A successful start alone cannot establish support.

- [x] AAC-LC (2). Mono and stereo at 44.1 and 48 kHz in M4A, music-only MP4 and ADTS.
- [x] HE-AAC v1 (5, SBR). Explicit stereo in music-only M4A and MP4.
- [x] [HE-AAC v1 mono](specs/aac-playback.md#mono-he-aac-v1) with explicit treble reconstruction at 44.1 and 48 kHz. Format Battery rows 49–52.
- [x] [HE-AAC v2 stereo](specs/he-aac-stereo.md) with explicit stereo signaling at 44.1 and 48 kHz. Format Battery rows 53–56.
- [ ] HE-AAC v1 and v2. Verify playback and a saved position from the PSP Game menu.
- [x] [AAC Main (1)](specs/aac-main.md) with prediction in audio MP4 and M4A, rows 57–60.
- [x] [Standalone AAC Main in ADTS](specs/ffmpeg-aac.md), rows 104 and 106 on PPSSPP and PSPLink.
- [ ] Before sharing binaries, [review GPL distribution](specs/aac-main.md#distribution-review-required) for FAAD2, its PRX adapter and the combined player with FDK. Keep the full corresponding source and build instructions available. If incompatible, replace or relicense the decoder before release.
- [x] [AAC-LTP (4)](specs/aac-ltp.md) in M4A and audio MP4, rows 61–64.
- [x] [Standalone MPEG-4 LTP in ADTS](specs/ffmpeg-aac.md), rows 105 and 107 on PPSSPP and PSPLink.
- [ ] Verify installed Main and LTP ADTS playback, resume and sleep.
- [x] [Experimental AAC-SSR (3)](specs/aac-ssr.md). Rows 65–69 exercise long windows in M4A and audio MP4.
- [ ] Compare SSR against an independent recording. Check other gain patterns and window shapes, standalone playback and resume.
- [x] [AAC Scalable (6) independent base layer](specs/aac-scalable.md). Rows 72–75 exercise the hardware adapter in M4A and audio MP4 at 44.1 and 48 kHz.
- [ ] Verify Scalable with independent files, short windows and transitions. Check resume and standalone playback.
- [x] [ER AAC-LC (17) first subset](specs/er-aac-lc.md). Test ordinary and VCB11 section layouts, rows 76–79.
- [ ] Verify ER AAC-LC with independent recordings and short windows. Check standalone playback and resume.
- [x] [ER AAC-LTP (19)](specs/er-aac-ltp.md) in M4A and audio MP4. Rows 80–83 exercise prediction with ordinary sections.
- [x] Add the VCB11 section layout to ER AAC-LTP using the existing FAAD2 module. Rows 84–87 cover mono and stereo at both rates.
- [ ] Check ER AAC-LTP shared stereo windows and independently encoded files. Verify installed playback and resume.
- [x] [AAC-LD (23)](specs/aac-ld.md). Use the FDK module for 512-sample mono and stereo in M4A and MP4. Format Battery rows 88–91.
- [ ] Check LD from another encoder and standalone playback at both packet lengths.
- [x] [AAC-ELD (39)](specs/aac-eld.md). Reuse the FDK module for 512-sample mono and stereo in M4A and audio MP4. Format Battery rows 92–95.
- [ ] Check installed AAC-ELD playback and independently encoded examples.
- [x] [Single-rate ELD with SBR](specs/aac-eld.md#eld-with-sbr) on rows 100–103. Verified stereo, mono and ten-second resume.
- [ ] Leave dual-rate ELD with SBR, ELDv2 spatial audio and additional protection layouts for separate evaluation.
- [x] [480-sample LD and ELD](specs/aac-eld.md#short-packets) on YOASOBI rows 96–99. Verified ten-second resume on row 96 and both speaker layouts.

#### AAC transport, channels and encoding

- [x] [Try FFmpeg 0.8.2 on 21 inputs](specs/ffmpeg-aac.md). Both platforms returned audio for 13, including implicit HE tones. Seven profile examples and the LOAS file failed cleanly.
- [x] [xHE-AAC in audio MP4 and M4A](specs/xhe-aac.md). Rows 118–121 use FDK in he2.prx, 1,024 samples per channel.
- [x] [ER AAC Scalable base layer](specs/aac-scalable.md#er-scalable). Rows 114–117 use scalable.prx and hardware for independent type 20 mono and stereo.
- [x] [Recognize implicit HE v1/v2 with a silent FDK opening](specs/implicit-he.md). Rows 108–113 play in PPSSPP and on PSP-3000. Keep v1 on hardware and v2 on FDK.
- [ ] Extend detection to additional frequency grids and first packets containing music. Check delayed SBR separately. Verify installed playback and resume.

- [x] ADTS. Check a verified silent HE opening and reject plain 22.05 kHz LC.
- [x] M4A and MP4. Check the first packet when a two-byte LC description names half the output rate.
- [ ] Verify constant bitrate (CBR) timing and resume across the supported profiles.
- [ ] Verify variable bitrate (VBR) timing and resume with varying packet sizes.
- [ ] Verify average bitrate (ABR) timing and resume against a reference.

#### Deferred AAC work

Leave high difficulty, complexity or CPU demand here. These are estimates.
An existing decoder that passes a small test on the PSP could lower the cost.

- [ ] SSR short and transition windows require new synthesis and comparisons at each window change.
- [ ] Scalable noise shaping, prediction, extension payloads and separate enhancement streams require more packet handling. For ER Scalable, additional protection and resilience tools remain untested.
- [ ] ER AAC-LC and ER AAC-LTP with reversible scale factors (RVLC), reordered spectral data (HCR) or external protection. Verify damaged packets as well as valid ones before enabling recovery.
- [ ] Custom decoding for low-delay variants outside the FDK module’s capabilities. Defer other xHE-AAC layouts, including SBR, speech transitions, other packet lengths and configurations, and any new decoder with a substantial CPU or memory cost.
- [ ] ADIF packet boundary discovery and LATM stream configuration with LOAS synchronization. Revisit when we have representative recordings and a small parser.
- [ ] Test 5.1 and 7.1 separately. Decoding extra channels and mixing down to stereo needs timing and memory measurements on hardware.

#### More containers for the current decoders

For each row, verify the codec inside the file before showing a badge.
Check tags, playback, duration, automatic advance and a saved position.
Include a file with a different codec under the same extension. For video
containers, play the audio only. Keep video decoding on its own roadmap.

- [x] [Vorbis](specs/matroska.md) in Matroska audio (`.mka`), Matroska video (`.mkv`) and WebM
  (`.webm`). All three played on PSP-3000.
- [ ] MP3 in RIFF/WAVE (`.wav`), Matroska (`.mka`, `.mkv`), AVI and MP4.
  Send only the extracted Layer III frames to the native reader.
- [ ] FLAC in [Ogg](https://xiph.org/flac/faq.html) (`.oga`, `.ogg`),
  Matroska (`.mka`, `.mkv`) and MP4 (`.m4a`, `.mp4`).
- [ ] AAC in audiobook M4B (`.m4b`). Check long bookmarks.
- [ ] AAC audio from M4V (`.m4v`).
- [ ] AAC audio from QuickTime (`.mov`).
- [ ] AAC in 3GP (`.3gp`). Distinguish it from AMR.
- [ ] AAC in Matroska (`.mka`, `.mkv`).
- [ ] AAC in MPEG-TS (`.ts`, `.m2ts`).
- [ ] Recognize the standalone `.adts` extension alongside `.aac`.
- [ ] WMA Standard in ASF (`.asf`, `.wmv`). Skip video and reject
  protected streams and unsupported WMA profiles.
- [ ] PCM in `.wave`, AIFF/AIFC, CAF and Matroska. Verify byte order and
  frame boundaries before reusing the WAV output path.
- [ ] ATRAC3 and ATRAC3plus in RIFF/WAVE (`.wav`), `.at3plus` and
  other OpenMG names such as `.omg`. Check real unprotected fixtures
  and distinguish compressed WAVE from PCM.
- [ ] ATRAC1 beyond AEA. Investigate raw MiniDisc sound units with known
  channel layout. Require verified samples before adding any suffix.

#### Shared software fallback

- [x] Replace the AC-3 experiment with [one shared FFmpeg module](specs/ffmpeg-08.md).
  Keep the source, attribution and build rules under src. Measure RAM on PSP-3000.
- [x] Exercise [the original 16 fallback entries](specs/ffmpeg-08.md#individual-file-checks)
  in the packaged player, including rate rejection and the final screen.
- [x] Record [FFmpeg fallback compatibility](specs/ffmpeg-08.md#ffmpeg-fallback-compatibility)
  separately from hardware and dedicated decoder support.

- [x] Extend the [shared WAV fallback](specs/ffmpeg-08.md#wav-fallback)
  to 32-bit float and unsigned 8-bit PCM. Check rows 05 and 45.
- [ ] Bring MPEG-2 and 2.5 MP3 into the player using the [native test results](specs/ffmpeg-08.md#lower-rate-mp3-check).
  Verify long music, duration, 576-pair packets, resume and sample-rate badges.
- [ ] Audit unsupported and partial variants against the shared FFmpeg port,
  including AIFF and CAF PCM and the remaining AAC layouts. Separate decoder
  limits from container, sample rate and channel limits. Test real output
  before enabling each route. Keep damaged files out of fallback retries.
- [ ] Compare the cost of direct WAV conversion for float and unsigned
  samples against FFmpeg. Promote verified variants to dedicated readers
  as appropriate, including FDK or FAAD2 for AAC, then remove duplicates.

#### Deferred fallback issues

FFmpeg is a temporary option for formats without their own decoder.
Use these findings when revisiting a format. Continue other feature work
without scheduling a round of FFmpeg fixes.

- [ ] Revisit [APE hiss](specs/ffmpeg-08.md#listening-results-and-follow-up-measurements).
  Compare decoded samples silently before any further listening test.
  Check short silent APE files too.
- [ ] Investigate choppy WavPack sound and long starts such as TrueHD.
- [ ] Fix TTA, WavPack and Musepack SV7/SV8 reporting an error at the end.
  Preserve the last partial audio block and rejection of damaged files.
- [ ] Check the one-frame WMA v1 timing difference.
- [ ] Verify audible WMA Pro and MP1 music, and handle low-rate WMA Voice.

#### Shared decoder maintenance

- [ ] Extend header checks and metadata for formats with missing rates or durations.
- [ ] Check bookmark accuracy, battery and memory under load on a 24 MiB system.
- [ ] Before public distribution, review security updates, relinking materials
  and third-party notices. Prefer a maintained library for untrusted files.
- [ ] Promote fallback codecs to dedicated readers when useful and remove
  the duplicate FFmpeg decoder from the build.

#### Additional audio formats

- [x] Check Vorbis audio in [OGA, OGV and OGX](specs/vorbis-playback.md#ogg-audio-and-video-files) on PSP-3000.
- [x] Add [stereo Ogg Vorbis](specs/vorbis-playback.md) at 44.1 and 48 kHz. The listener confirmed good sound on the PSP-3000.
- [ ] Verify Ogg, Matroska and WebM Vorbis automatic advance and exit bookmark recovery from the installed EBOOT.
- [x] Confirm [Opus](specs/opus-playback.md) in Ogg, MKA, MKV and WebM on PSP-3000.
- [ ] Verify automatic advance and bookmark recovery for Opus from the standalone Game menu.
- [x] Play Apple Lossless (ALAC) in `.m4a` and distinguish it from AAC in Browse.
- [x] Confirm stereo AC-3, ALAC and MP2 followed by native MP3 in FFmpeg Shared on PSP-3000.
- [ ] Evaluate stereo output from multichannel Dolby Digital (AC-3) recordings.
- [ ] Play AMR-NB and AMR-WB voice recordings in `.3gp` files.

#### Other candidates to consider

- [ ] [WavPack](https://www.wavpack.com/wavpack_doc.html) lossless (`.wv`). Measure CPU and memory use with an on-demand decoder.

#### Video

- [ ] Plan video support once music playback is stable.

## Investigations

These ideas need hardware testing before they enter a release.

- [ ] **Power management** — Test turning off the display on HOLD, keeping audio playing, and restoring the display on unlock.
- [ ] **Deferred — intermittent crash on early POWER.** Keep [Wake 8](specs/003-device-status.md#wake-8--half-a-second-after-each-initialization) and the 500 ms grace period. A quick flick crashed on the first launch and worked on the second. When revisiting this, determine whether the first press reaches main, the guard and the callback. Separate a first launch after reboot from a relaunch.
- [ ] **Deferred — standalone resume.** Check quick and delayed wake separately during playback and pause, including formats beyond MP3. Keep the [saved position in RAM](specs/003-device-status.md#wake-7--protect-decoder-startup-and-resume-at-the-saved-time). Track the PSPLink failure independently.
- [ ] Isolate the [sleep and wake crash](specs/003-device-status.md#sleep-with-the-player-loaded-and-never-started). The inactive PRX lost its code in both 55 MiB and 24 MiB PSPLink sessions, with no player thread running. Check real playback after resolving the debugger issue.
- [x] Try immediate unlock and a separate [one-second POWER guard](specs/hold-guard.md) in the temporary PSPLink test.
- [x] Verify the [POWER guard](specs/hold-guard.md#what-happened-with-a-longer-push) on the physical slider. Allow one second to reach POWER and up to three seconds to spring back. Preserve low-battery sleep and prompt navigation. The listener confirmed the longer push.
- [ ] Verify the configurable delay and locked sound keys on the PSP, including the installed package. Test actual sleep separately from the switch guard.
- [ ] Investigate volume and mute while locked separately.
- [ ] **Themes** — Evaluate switching themes without a restart. Check peak memory and audio continuity.
