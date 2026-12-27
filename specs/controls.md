# PSPlayer controls

## Current player

The [current button table](../README.md#try-it-in-ppsspp) describes the
development build. SELECT exits PSPlayer during development. START currently does nothing. It is reserved for the context menu. In Browse, Cross pauses or resumes the highlighted song if it is already
open. Square pauses or resumes even if the cursor is on another row.
In Now Playing, Square stops the song. The [input reader](functions/controls.md)
chooses the action before the screen handles it. The buttons are fixed in
this build. The prompts are still part of the screen layouts.

Both shoulders switch tabs even before a song is selected. The empty player
accepts Circle and the shoulders to return. Cross resumes a restored time on
the matching Browse row or in Now Playing. Stop clears the saved time in RAM.

Holding a button through a screen change produces no second press.
The HOLD switch is read on each successful sample, even when no new
buttons went down. [Main](003-now-playing.md#update_current_screen)
checks for exit during startup and ignores other requests until the
initial screen is known.

## First release plan

Use familiar PSP game controls by default. Let users change button assignments
in a plain text file without rebuilding the player. Screens and prompts will
use the current mapping for each action.

For 1.0, use the PSP logo button (HOME on earlier models) to open the
system exit prompt. Cancelling should return to the same song. Confirming
should close the player and save its position once. Remove the SELECT
exit prompt from both tabs. Its future action is undecided.

## Default bindings

| Input | General navigation | Now Playing with a song |
| --- | --- | --- |
| Cross | Confirm or open | Play or pause |
| Circle | Back or cancel | Back |
| Square | Play or pause | Stop |
| Triangle | Additional action when available | Track information |
| START | Reserved | Reserved |
| PSP / HOME | System exit prompt | System exit prompt |
| SELECT | Reserved | Reserved |
| L / R | Previous or next tab | Previous or next tab |
| D-pad up / down | Move through lists | Reserved |
| D-pad left / right | Navigate options | Previous or next track immediately |
| Analog stick | Fast scrolling | Reserved |

Without a saved song, open Browse directly. An open modal takes priority over the screen behind it.
Seeking and the START menu are [deferred](../TODO.md#playback-controls-and-modes).
The analog stick is a candidate for seeking in Now Playing.

The [physical HOLD switch](003-device-status.md#listening-with-hold)
locks player commands in both tabs and dims the screen for ten seconds.
The first unlocked sample restores the picture. Buttons already down
must be released, then pressed again. Fresh presses work immediately.
The [one-second test](hold-guard.md) applies only to accidental POWER.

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

[now_playing]
play_pause=CROSS
stop=SQUARE
track_info=TRIANGLE
```

Load and validate the file once at startup. Create an editable default file
if missing and use built-in defaults if creation fails. Preserve user edits
across launches and updates. If a section contains conflicting bindings or
unknown buttons, use defaults for that section and leave the file intact.

## Acceptance checks

- On the release build, press SELECT in Browse and during playback. Neither
  should exit. Cancel a PSP/Home exit, then confirm one and check the
  saved song and time on the next launch.

- Manually swap Cross and Square in the `[now_playing]` section of
  `store/controls.ini`, then restart. Verify that playback
  controls and prompts change there while list navigation stays the same.
- Test a conflicting mapping and a missing file. Verify that the player
  still starts and that confirm and back remain usable.
