# YAPMP roadmap

The [first Classic theme definition](theme-design.md#classic-theme-definition)
keeps the layout fixed. Authors can replace pictures and colors. The listener
[approved the song rows](003-playback-tests.md#browse-song-artwork) on
the PSP-3000. Supporting additional theme folders remains a separate step.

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
6. The listener confirmed [HOLD-to-POWER protection](hold-guard.md). The [power lock test](003-device-status.md#defer-a-power-press-during-audio-cleanup) failed on real wake. Check [Wake 3](003-device-status.md#wake-3--restart-from-zero) with MP3 firmware cleanup deferred. Isolate the wake failure before the configurable delay and locked volume keys. Track the [inactive PSPLink code loss](003-device-status.md#sleep-with-the-player-loaded-and-never-started) separately.

Keep the [checklist](../TODO.md) for later refinements such as manual
reordering, seeking and a remapping screen. Video comes later.
