# PSPlayer roadmap

The [first Classic theme definition](theme-design.md#classic-theme-definition)
keeps the layout fixed. Authors can replace pictures and colors. The listener
[approved the song rows](003-playback-tests.md#browse-song-artwork) on
the PSP-3000. Supporting additional theme folders remains a separate step.

Keep a playable build at each iteration. Pick the next change by what
would most improve listening on a real PSP. Use the [checklist](../TODO.md)
to keep track of deferred features. Adjust the order as we learn.

The current priority is [Browse](002-folder-playback.md#browse-tab) with
real albums on the Memory Stick. Continue with small playable features.
The PSP-3000 [hands-on check](003-playback-tests.md#shared-tabs-and-exit-bookmarks) covered the shared tabs and playback after reopening.
Keep the remaining [resource measurements](004-mvp-alignment.md#runtime-measurements),
general bug review and optimization work for a later iteration. Check
the behavior touched by each change as usual.

| Priority | Result you can try |
| --- | --- |
| Phase 1 · Development tools | Complete on the current Nix machine and PSP-3000. See the [test log](001-development-tools/tasks.md) for limitations and deferred checks. |
| Play an MP3 | Choose a real file, play, pause, resume, stop and recover from a bad file. Verify decoded audio before polishing the interface. |
| [Listen to a folder](002-folder-playback.md) | Browse albums as folders, play in order, skip, seek and keep listening while browsing. |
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

The [first release](first-release.md) remains MP3-focused. Later work includes
repeat, shuffle and eventually video. The [format comparison](007-formats.md)
tracks WAV and FLAC separately from the original release scope.
