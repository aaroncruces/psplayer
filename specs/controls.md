# YAPMP controls

## Current player

The [current button table](../README.md#try-it-in-ppsspp) describes the
development build. SELECT exits YAPMP during development. START opens [playlist options](playlist-menu.md) at the top of Playlist. On a song or folder choose **Add to playlist** to see destinations. Only open saved mixes and the Now Playing shortcut offer **Remove from playlist**.
Use Up and Down, Cross to add or Circle to cancel. In Browse, Cross pauses or resumes the highlighted song if it is already
open. Square pauses or resumes even if the cursor is on another row.
In Now Playing, Square stops the song. The [input reader](functions/controls.md)
chooses the action before the screen handles it. The examples use the shipped defaults.
[Edit the file](#editing-the-controls) to change what each button does.
The button prompts follow the assignments.

In Browse, Up and Down move the highlight. Right opens a folder and
leaves a song alone. Left does the same thing as Circle, including at
the music root where both stay put. Going up highlights the folder
you left. Reopening it restores the last highlighted item by name
without starting playback. In Now Playing, Left and Right
change songs in the playing folder.

Move one tab with L or R. R cycles through Now Playing, Playlist, Browse,
Settings and back to Now Playing. L reverses that order. Pressing both
together leaves the tab alone. Circle in Now Playing goes directly to Browse.
Playlist accepts tab changes and SELECT. In [Settings](functions/settings.md#return-to-now-playing),
Up and Down move one row. Right or Cross opens Display and confirms the
chosen wait. Left or Circle cancels. Playback and Language use the same keys. Cross resumes a restored time on
the matching Browse row or in Now Playing. Stop clears the saved time in RAM.

[Idle return](003-now-playing.md#idle-return) applies inside an open folder, album, playlist
or queue while music plays. Both top-level lists stay open. Holding any game button keeps the tab open.
The default wait after release is five seconds. Off keeps the screen
open until the listener leaves it. Settings, Now Playing
and the playlist menu stay open.

Holding a button through a screen change produces no second press.
The HOLD switch is read on each successful sample, even when no new
buttons went down. [Main](003-now-playing.md#update_current_screen)
checks for exit during startup and ignores other requests until the
initial screen is known.

## First release plan

Keep the current editable bindings and the prompts that follow them.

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
| Triangle | Stop in Browse or Playlist | Unused |
| START | Add songs or groups and manage playlists | [Shuffle or choose a repeat mode](playlist-menu.md#shuffle-and-loop) when a queue exists |
| PSP / HOME | Handled by firmware | Handled by firmware |
| SELECT | Exit this development build | Exit this development build |
| L / R | Previous or next tab | Previous or next tab |
| D-pad up / down | Move through lists | Reserved |
| D-pad left / right | Parent folder or open folder in Browse | Previous or next track immediately |
| Analog stick | Unused | Unused |

Always open Now Playing. With no saved song, show **No song selected**. An open modal takes priority over the screen behind it.
Seeking and other context menus are [deferred](../TODO.md#playback-controls-and-modes).
The analog stick is a candidate for seeking in Now Playing.

The [physical HOLD switch](003-device-status.md#listening-with-hold)
blocks player commands immediately on all tabs. A steady lock for
30 ms dims the screen. It goes black ten seconds after dimming.
A release must last 60 ms before the picture returns. A shorter flicker
leaves the original timer running. Release any button held through
unlock before pressing it again. A fresh press works on the next reading.
The [POWER guard](hold-guard.md) allows one second to reach POWER
and up to three seconds from the first push to let go.

## Editing the controls

YAPMP uses one mapping. Each screen automatically uses the appropriate
section of that mapping. There are no selectable control profiles.

Edit `store/controls.ini` beside the running player, then restart YAPMP. A later release will add a button remapping
screen in Settings that reads and writes the same file.

## Storage and validation

Keep `store/controls.ini` in the application folder alongside
`store/settings.ini`. Store playback history separately so saving a song
position never rewrites the user's button mapping.

### Japanese confirm and back

For **Circle** to accept and **Cross** to go back, change these four
assignments in the [full template](../src/store/controls.ini). The small
example also works on its own. Any omitted action keeps its default.

```ini
[navigation]
confirm=CIRCLE
back=CROSS

[now_playing]
play_pause=CIRCLE
back=CROSS
```

From Now Playing, press Cross for Browse. Circle opens the album. Press
START and Circle to choose a menu item, then Cross to go back. Inside
Settings the same keys apply or cancel a choice. The Sony keyboard follows
the firmware's own controls. HOLD, POWER, volume and the PS button stay
outside the configuration.

- **navigation** applies to Browse, Playlist, Settings and open menus.
  `parent` acts like Back in lists. `open_folder` leaves a song alone.
  In Settings those roles provide a second Back and Confirm.
- **now_playing** applies when the player is visible without a menu.
  `previous` and `next` skip tracks. `back` opens Browse.
- Each section includes `tab_left`, `tab_right`, `context` and `exit`.
  Assign the same keys in both sections to keep those controls consistent.
  Settings has no context menu. Context menus consume tab and exit presses.

Use one of `CROSS CIRCLE SQUARE TRIANGLE UP DOWN LEFT RIGHT L R START SELECT`
per action. Names ignore case. A semicolon or number sign begins a comment.
Keep lines shorter than 127 bytes. Swap both sides together. If confirm and
back both say CIRCLE, only navigation reverts to its defaults. The same rule
handles unknown keys and repeated assignments. Existing files stay intact.
A missing file gets the defaults on launch when the folder is writable.

[The drawing code](functions/framebuffer.md#framebuffer_button) asks for the
same role as the controller. For example, the Play prompt uses the
`now_playing` button even while an overlaid menu draws the `navigation` key
for Choose. START uses the short dictionary caption `icon_start`. L, R and
SELECT use their short captions in narrow spaces. All other prompts reuse
the original images and positions.

## Verification

Run `bash scripts/ppsspp-test.sh --controls` and the
[desktop test](functions/controls.md#try-the-desktop-test).
The [launch check](#checkcontrols) compares all five screenshots for each
of three installations of the controls file. It checks for silence during
navigation and audio output after the promised Play key.

- PPSSPP passed all three launches. The first copy matched the template
  byte for byte. Circle and Cross swapped correctly on the second launch.
  The third kept Square for Play despite a duplicate Circle in navigation.
- PSPLink on the PSP-3000 produced the same default file. Confirm and Back
  changed the expected screens. With the conflict the saved file stayed
  unchanged and the four navigation screens matched the default captures
  pixel for pixel. Now Playing still showed Square for Play.
- In two PSPLink sessions with screen captures, the saved clock did not
  establish that playback advanced. Repeated the audio check separately
  with a fresh bookmark and no captures. Lazy Cat advanced from 00:00 to
  00:07 with Circle, Square and Cross in their respective configurations.
- Both build outputs received the original template. A separate packaging
  check confirmed that running the installer again preserved both edited
  files. The clean build script printed all six passes but its enclosing
  command ended with status 143.
- Listener verdict on PSP-3000 with the volume reader and physical keys.
  Approved the Japanese confirm and back assignments. The hands-on file
  remains separate from the shipped defaults and installed v0.1 copy.

### [`checkControls`](../tests/ppsspp-navigation.mjs#L2103)

The first run has no file. The second swaps Cross and Circle. The third assigns Circle twice in navigation and keeps a valid player swap. Compare five screens per launch and verify the promised Play key really starts sound.

<details>
<summary>Read the full function</summary>

```js
async function checkControls() {
    const mode = process.argv[3];
    const circle = mode === 'controls-circle';
    const confirm = circle ? 'circle' : 'cross';
    const back = circle ? 'cross' : 'circle';
    const file = process.argv[2] + '/store/controls.ini';
    const original = readFileSync(file);
    await capture(mode + 'Player', circle ? '28cb587d19367dba6dc841503608237e97584cc09ae2a197d923063a8b7534c3'
        : mode === 'controls-conflict' ? 'f2aa39d96f7afbdd84bbe41ae73142766a57a153f9b8ac7dd68e8a28fbbe6bb1'
        : '1da71e7391692d152f1e7dfb9aa790467cca50861b5dbb6386165dae19f6372c');
    await press(back);
    // A restored bookmark also reopens its album. Go to the parent
    // first so Confirm must open a folder before it can play a song.
    await press(back);
    await press(confirm);
    await capture(mode + 'Songs', circle ? 'dbc62da17883e408361c878fd0663a6d292637c17d9b9ff886bf8ac8918e0620'
        : '440e76befd5cb44ec68cfd2d457f7bd0e6688bf24da7697a0c71e89801359bc0');
    await press('start');
    await capture(mode + 'Menu', circle ? '3e7dde51b5d26c5d69a77a961f945a96697abb29d125ca0961e427fd49897cb8'
        : 'f269a6840316d7322fce5601f1e1518855fe47779b1a81f4d3d11b638c2c867b');
    await press(back);
    await press(back);
    await capture(mode + 'Root', circle ? '06e607a2ace4260e2fb8ae76c41f07c224f702a50d85ef847eeaab1be69523a3'
        : '87abe9dc65a974f7589804ee14e74c337f54be7f533e24d31fe70d8d469ff86d');
    await press('rtrigger');
    await press(confirm);
    await capture(mode + 'Settings', circle ? 'd213c52b53fa74bf4ba66182045bb6629ca3dc3d3dfc0e28dc0de6695c7d118e'
        : '38892e1f7754dee0806933aa4a78f06d37ad732e6778720c22819ee93bcb83de');
    await press(back);
    await press('rtrigger');
    assert.equal(outputs().length, 0);
    await press(mode === 'controls-conflict' ? 'square' : confirm);
    assert.ok(outputs().length > 0);
    assert.deepEqual(readFileSync(file), original);
    console.log('PASS', mode, 'navigation, prompts and playback');
}
```

</details>
