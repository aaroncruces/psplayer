# YAPMP roadmap

The [first Classic theme definition](theme-design.md#classic-theme-definition)
keeps the layout fixed. Authors can replace pictures and colors. The listener
[approved the song rows](003-playback-tests.md#browse-song-artwork) on
the PSP-3000. The player now lists installed theme folders in Settings.

Keep a playable build at each iteration. Pick the next change by what
would most improve listening on a real PSP. Use the [checklist](../TODO.md)
to keep track of deferred features. Adjust the order as we learn.

[Now Playing opens first](003-now-playing.md#four-tab-navigation),
followed by Playlist, Browse and Settings. [Settings](functions/settings.md#return-to-now-playing) now offers a
display timer. [Playlist](playlist.md) discovers folders and local mixes. Opening
a list keeps the current queue until a song is selected. Keep the
[existing decoders](007-formats.md) working as navigation grows. Track
[FFmpeg compatibility](ffmpeg-08.md#ffmpeg-fallback-compatibility) separately.
The PSP-3000 [hands-on check](003-playback-tests.md#shared-tabs-and-exit-bookmarks) covered the shared tabs and playback after reopening.
Keep the remaining [resource measurements](004-mvp-alignment.md#runtime-measurements),
general bug review and optimization work for a later iteration. Check
the behavior touched by each change as usual.

| Priority | Result you can try |
| --- | --- |
| Phase 1 · Development tools | Complete on the current Nix machine and PSP-3000. See the [test log](001-development-tools/tasks.md) for limitations and deferred checks. |
| Play an MP3 | Choose a real file, play, pause, resume, stop and recover from a bad file. Verify decoded audio before polishing the interface. |
| [Listen to a folder](002-folder-playback.md) | Browse albums as folders, play in order, skip and keep listening while browsing. |
| Expand format support | Play a new format, switch back to MP3 and resume without losing the selected album. |
| [Now Playing](003-now-playing.md) | Read the current song’s tags, draw a folder cover and control playback. See the walkthrough for prototype limits. |
| Use it daily | Resume paused, show track details and progress, handle interruptions and refine the PSP controls. |
| Find and recognize music | Add All Songs, Albums and Artists, then cover art and a bounded cache. |
| Personalize it | Refine the iPod-inspired interface, tabs and menus. Add editable controls, theme packages and preferences. |

Compare playback continuity, control response, RAM, VRAM and battery use
as features land. Keep the code concise. Saving space on the Memory Stick
is a low priority. Follow
the [architecture](architecture.md) for GPU rendering and thread ownership.
Use the PSP-1000 budget throughout. Test in PPSSPP first and check for an
existing PSPLink connection before requesting one for a hardware test.

## Current listening priorities

1. In Now Playing and its Playlist shortcut, use START to pick Off, Repeat playlist or Repeat song. Keep shuffle independent.
2. Open [song details](song-information.md) with START on a track in Playlist or Browse. Show all available metadata for the highlighted song, even if another song is playing.
3. [Refresh albums and playlists at startup](library-refresh.md) on the file worker. Approved on PSP-3000. Reuse the last good index while scanning. Show progress in the footer alongside artwork preparation. Defer Genres, Artists and All Songs.
4. Load a plain text [`store/controls.ini`](controls.md#editing-the-controls) using the same editing workflow as the dictionaries. Keep the existing controls as defaults and the button prompts accurate. Japanese assignments approved on PSP-3000.
5. [Stabilize HOLD](003-device-status.md#listening-with-hold) when a light touch briefly changes the reported position in either direction. The PSP-3000 listener reported no flicker. Firmer pressure could still unlock.
6. Keep [Wake 8](003-device-status.md#wake-8--half-a-second-after-each-initialization) and saved-time resume. Further suspend and wake investigation is [deferred](../TODO.md#investigations). The first-launch POWER crash is still open.
7. [Organize loadable modules](architecture.md#where-to-find-loadable-modules) by responsibility under `src/modules/`. Keep the installed filenames and verify both launch modes in the [checklist](../TODO.md#active-work-on-the-existing-player).

## Next listening features

The listener confirmed [embedded MP3 front covers](006-artwork.md#verification)
in Now Playing on PSP-3000. Folder covers still take priority.

[Japanese music labels](japanese.md) are visible in Now Playing and Browse
on the listener's PSP-3000. The PSPLink check also covered Song information.
The file worker now loads the external Japanese pack on first use.
Future writing systems can share the same on-demand approach.

1. [Remap buttons in Settings](controls.md#remapping-buttons) and save the same `store/controls.ini` on exit. The editor swaps occupied buttons within each group. Approved on PSP-3000.
2. [Refresh the cache from Settings](cache-rebuild.md), including conversion of Classic PNGs and [resource checks](integrity.md). Approved on PSP-3000. [Required files at launch](integrity.md#required-at-launch) include English, Classic and all local modules. [Dark Mode](theme-design.md#dark-mode) uses the same checks and a separate cache.
3. Choose an [installed theme](../TODO.md#themes-and-rendering) in Settings, apply it immediately and restore it after restart. Approved on PSP-3000. Classic remains the default.
4. Use [Exit in START or Settings](controls.md#leaving-yapmp). Both approved on PSP-3000. The listener also approved the physical HOME prompt and saved choices in [standalone v0.3](functions/settings.md#v03-on-the-psp).
5. Build the [reusable audio test collection](#audio-test-collection-and-pc-tools) before closing the remaining [audio compatibility gaps](007-formats.md).

Leave [song thumbnails inside folders](../TODO.md#album-artwork) for a
later release. Check the cost of loading visible rows while scrolling and
playing music before committing more RAM to pictures.

Defer [analog stick seeking](../TODO.md#playback-controls-and-modes) and
[manual playlist reordering](../TODO.md#files-and-library-1) to a later release.
Video comes later.

## Audio test collection and PC tools

- **Close small AAC gaps first.** [ER Scalable base layers](aac-scalable.md#er-scalable) and the first [xHE-AAC subset](xhe-aac.md) have reached the PSP. Verify actual packets with hardware and existing on-demand modules before considering a new library. Keep high-complexity or CPU-heavy extensions in the [deferred AAC backlog](../TODO.md#deferred-aac-work).
- **Reusable playback test folder.** The [Format Battery](format-battery.md) now contains 124 clips including [ATRAC3 LP4](atrac-playback.md#lp4-in-format-battery), [xHE-AAC](xhe-aac.md), [ER AAC Scalable](aac-scalable.md#er-scalable), [implicit HE-AAC](implicit-he.md), [ADTS Main and LTP](ffmpeg-aac.md), [single-rate ELD with SBR](aac-eld.md#eld-with-sbr), [short low-delay packets](aac-eld.md#short-packets), [AAC-ELD](aac-eld.md), [AAC-LD](aac-ld.md), [ER AAC-LTP](er-aac-ltp.md), [ER AAC-LC](er-aac-lc.md), [AAC Scalable base layers](aac-scalable.md), [AAC-LTP](aac-ltp.md) and [experimental AAC-SSR](aac-ssr.md). Keep comparable versions of each excerpt together when extending [the format tests](../tests/fixtures/README.md#private-format-comparison). Vary the file extension, container, codec, profile and bitrate. Include constant and variable bitrates, 44.1 and 48 kHz, mono and stereo, and different bit depths where supported. Use the same folder in PPSSPP and on the PSP.
- **PC audio converter for ATRAC3plus.** Build on the [atracdenc workflow](atrac-playback.md#reproduce-the-comparison) to convert songs or whole folders to PSP-compatible `.at3` or `.oma` files. Share one conversion engine across a command-line interface, desktop GUI and local web UI. Include its output in the playback test folder.

Track both projects in the [checklist](../TODO.md#audio-test-collection-and-pc-tools).
