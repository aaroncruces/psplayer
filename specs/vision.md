# Yet Another PSP Media Player (YAPMP)

Use the full name in the PSP Game menu and **YAPMP** in compact spaces.
The [cover panel](003-now-playing.md#draw_cover) is one example. The name
leaves room for video while the first release focuses on music.

YAPMP is a music player for the Sony PSP. It should look polished, respond
quickly to the PSP controls, and use little battery power during playback.
Video playback is a longer-term goal.

## Playback priorities

1. Start with MP3 playback.
2. Expand audio support to WAV, FLAC, and other formats.
3. Add video playback once the music player is well established.

## Experience

Aim for an elegant, minimal interface that makes finding and playing music
easy. Make third-party themes easy to create and share. Design the default
theme around the iPod Classic look, adapted to the PSP's widescreen display.
Take inspiration from Musicolet for tab navigation. Favor familiar PSP game
conventions for controls and menus, including START for contextual options.
Use the PSP's built-in music player as a reference for playback controls.

Keep navigation responsive while music plays, and consider battery use when
choosing how to render the interface and play audio.

The [first release scope](first-release.md) describes the smallest usable
version of the music player.

## Development approach

Use C as the primary language. C++ remains an option. Prefer native PSP
APIs and dedicated hardware wherever they can do the work efficiently.
Use PSPLink to run and debug the application on real hardware.
