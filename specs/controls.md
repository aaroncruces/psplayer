# PSPlayer controls

Use familiar PSP game controls by default. Let users change button assignments
in a plain text file without rebuilding the player. Screens and prompts use
the current mapping for each action.

## Default bindings

| Input | General navigation | Now Playing with a song |
| --- | --- | --- |
| Cross | Confirm or open | Play or pause |
| Circle | Back or cancel | Back |
| Square | Play or pause | Stop |
| Triangle | Additional action when available | Track information |
| START | Context menu | Playback options |
| SELECT | Reserved | Reserved |
| L / R | Previous or next tab | Previous or next tab |
| D-pad up / down | Move through lists | Reserved |
| D-pad left / right, tap | Navigate options | Previous or next track |
| D-pad left / right, hold | Fast navigation | Seek backward or forward |
| Analog stick | Fast scrolling | Reserved |

Before the first song is selected, the confirm action opens the File Browser
from Now Playing. An open modal takes priority over the screen behind it.
A hold used to seek must not also skip a track on release.

Treat the physical HOLD switch separately from button assignments. Turning
off the display while locked remains subject to hardware testing.

## Editing the controls

PSPlayer uses one mapping. Each screen automatically uses the appropriate
section of that mapping. There are no selectable control profiles.

In the first release, users edit `store/controls.ini` manually and restart
PSPlayer to apply changes. A later release will add a button remapping
screen in Settings that reads and writes the same file.

## Storage and validation

Keep `store/controls.ini` in the application folder alongside
`store/settings.ini`. Store playback history separately so saving a song
position never rewrites the user's button mapping.

Use sections for contexts. This example shows a subset of the defaults.

```ini
[navigation]
confirm=CROSS
back=CIRCLE
play_pause=SQUARE
context_menu=START

[now_playing]
play_pause=CROSS
stop=SQUARE
track_info=TRIANGLE
context_menu=START
```

Load and validate the file once at startup. Create an editable default file
if missing and use built-in defaults if creation fails. Preserve user edits
across launches and updates. If a section contains conflicting bindings or
unknown buttons, use defaults for that section and leave the file intact.

## Acceptance checks

- Manually swap Cross and Square in the `[now_playing]` section of
  `store/controls.ini`, then restart. Verify that playback
  controls and prompts change there while list navigation stays the same.
- Open the context menu and confirm an option. Verify that pressing confirm
  does not also toggle playback on the underlying screen.
- Test a conflicting mapping and a missing file. Verify that the player
  still starts and that confirm and back remain usable.
