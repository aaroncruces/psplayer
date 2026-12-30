# YAPMP controls

## Current player

The [current button table](../README.md#try-it-in-ppsspp) describes the
development and standalone players. [Exit](#leaving-yapmp) is the last START command. START opens [playlist options](playlist-menu.md) at the top of Playlist. On a song or folder choose **Add to playlist** to see destinations. Only open saved mixes and the Now Playing shortcut offer **Remove from playlist**.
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
Playlist accepts tab changes and START. In [Settings](functions/settings.md#return-to-now-playing),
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

## Leaving YAPMP

Play a song and press START. Choose the last command, **Exit**, with ×.
The next panel has one row, **Exit**. Keeping × down leaves music playing.
Release and press it again to quit. Back (○ or Left) restores the highlighted
command. START closes both levels. **Settings → Exit** goes directly to the
same confirmation. Right can open the question in Settings. Only the
assigned Confirm button can answer it.

[Build the rows](playlist-menu.md#context_rows) once per input or draw.
A song in Browse has three choices. In a saved playlist, Remove pushes
Exit to fourth. The [confirmation](playlist-menu.md#playlist_menu_exit)
remembers the page and row, so cancelling costs no file access. The
confirmation uses the theme’s menu strips and the English and Spanish
dictionaries. The repair screen has no playable session. Confirm exits
that screen directly, preserving the previous save.

The PSP handles the PS logo or HOME dialog. Cancel leaves the player alone.
On confirmation the [registered callback](playback-review.md#exit_callback)
and the player's own menu both [request exit](playback-review.md#psp_request_exit).
Only [main](003-now-playing.md#main) stops the workers and writes the
session and changed preferences. Existing save failures remain best effort.
A PSPLink reset or forced power loss can bypass the save.

```mermaid
flowchart TD
    A[START then Exit] --> B[Confirm exit]
    C[Settings then Exit] --> B
    B -->|Back| D[Restore previous row]
    B -->|New Confirm press| F[Request exit]
    E[PSP HOME dialog] -->|Yes| F
    E -->|No| G[Stay in the player]
    F --> H[Main stops workers and saves once]
```

### Exit verification

- PPSSPP ran the standalone EBOOT. Holding Confirm stayed on the question,
  Back and Left both restored the first menu and SELECT left audio running.
  The log showed audio shutdown before kernel exit. Settings saved the delay
  on exit and read it again at next launch.
- PSPLink on the PSP-3000 showed Exit last in Now Playing, song actions,
  the queue shortcut and Settings. Back restored identical pixels. The first
  exit saved track 8 and the next launch showed track 8. Changing English
  to Spanish and leaving through Settings saved `choice=es` in a private copy.
  A run with early captures remained on Loading. A fresh run without captures
  until pause reached 00:10 with SELECT pressed during playback.
- A separate test build in PPSSPP and PSPLink recorded the callback number
  from successful registration. At the final press it used `sceKernelNotifyCallback`
  to deliver a simulated HOME acceptance to that callback. Only the callback
  could request shutdown in this build. The PSP saved track 6 and unloaded the
  player. The listener subsequently approved the physical HOME check
  in [standalone v0.3](functions/settings.md#v03-on-the-psp).
- The listener approved the two-step exit on the PSP-3000. PSPLink reconnected and the module list confirmed the listening build had exited.

## Default bindings

| Input | General navigation | Now Playing with a song |
| --- | --- | --- |
| Cross | Confirm or open | Play or pause |
| Circle | Back or cancel | Back |
| Square | Play or pause | Stop |
| Triangle | Stop in Browse or Playlist | Unused |
| START | Add songs or groups and manage playlists | [Shuffle or choose a repeat mode](playlist-menu.md#shuffle-and-loop) when a queue exists |
| PSP / HOME | Handled by firmware | Handled by firmware |
| SELECT | Unassigned | Unassigned |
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

Use Settings to change the map during playback or edit `store/controls.ini`
beside the player while it is closed. Restart to read manual edits.

## Remapping buttons

**The same key can confirm a menu choice and play a song.** With the
shipped layout, press × on an album to open it, then × on a song to
start it. Use × on that same row to pause or resume. In Now Playing,
× controls playback too. The Japanese layout uses ○ in each example.

The **Pause / resume current song** shortcut in Navigation serves a
different purpose. Highlight song 3 while listening to song 1. Square
pauses song 1 without touching the highlight. Confirm starts song 3.
The two have distinct keys because both actions can happen in Browse.

On a Japanese layout, open **Settings → Controls → Now Playing**. Select
**Play / Pause** with Circle or Right. Release it, then press Square
when the question appears. Watch both rows change together.

| Action | Before | After |
| --- | --- | --- |
| Play / Pause | ○ | **□** |
| Stop | □ | **○** |
| Confirm in Navigation | ○ | ○ |

- **Navigation** covers Browse, Playlist, Settings and context menus.
  The default Right enters a category or folder. Left leaves it.
  Changing those buttons applies immediately, including inside Settings.
- **Now Playing** controls the player with no menu open. A free button
  changes just one row. An occupied button swaps with the old one
  [inside this group](functions/controls.md#capture_button).
- The prompt shows the current button. Press it again to keep the
  assignment. SELECT and both shoulders can be assigned safely.
  Release a chord and press one button. HOLD blocks capture.
- Both changed names stay bold while this action list is open. Undo
  a swap and both names return to regular type. Leaving the list or
  switching tabs clears the bold marks while keeping the assignments.
- **Setting changed** replaces the help text until the next navigation
  action. This also works in Display, Playback, Language and HOLD. A
  preview, cancellation or choosing the existing value gives no notice.
- [Normal exit](functions/controls.md#controls_save) writes one complete
  file only if the final map differs from the launch map. The generated
  template replaces hand formatting and comments on an edited map.
  A reset skips saving. An unchanged visit leaves every byte alone.

The [button prompt](functions/settings.md#draw_button_prompt) uses the
theme's existing menu header, detail and footer. Both lists use Browse
row backgrounds, live button pictures and normal or selected text colors.
Every new label comes from the English and Spanish dictionaries. The wide
[button column](functions/framebuffer.md#framebuffer_binding) uses the
localized START label because Classic has no separate START picture.

### Testing the editor

The [emulator check](#checkremap) swaps the navigation arrows, cancels
an edit of Context menu with START and reassigns Play. The next launch uses
Spanish and tests actual playback with the saved buttons. The desktop
test assigns Cross to Confirm and Play at once. It also simulates a failed replacement and checks that the former
controls still load.

- The desktop check passed, including a held opener, two simultaneous
  keys, SELECT, a shoulder, an unused button and a failed file replacement.
- PPSSPP passed all five controls launches using the standalone EBOOT.
  The eight settings runs also passed after retrying timed-out screenshot
  reads. That run preceded the final clarification of the Navigation labels.
  Both outputs had identical Classic assets and all 244 dictionary keys
  in English and Spanish. A fresh standalone installation on the PSP
  itself remains untested.
- On PSPLink, swapping the arrows moved both bold names. The exchanged
  directions worked immediately. Pressing SELECT on the Exit prompt kept
  the app open. The file stayed unchanged during editing. Normal exit
  changed just Play and Stop in the private Japanese layout. After restart
  Square played and paused a silent track at 00:03. Circle stopped it at
  00:00. Both bindings remained visible without bold after reopening.
  The display, language, playback and HOLD pickers showed the notice.
  Picking the same startup mode again left its ordinary hint intact.
- Listener feedback on the first screen showed that the two Play / Pause
  rows made shared buttons look forbidden. The revised Navigation labels
  distinguish the selected item from the currently playing song. Browse
  and menus keep their shared assignments.
- All five controls launches passed again with the clearer labels.
  On PSPLink the editor accepted Cross for both Confirm and Play.
  Exiting produced the exact shipped controls.ini. After restart Cross
  played and paused the silent test song, then opened Kaizin in Browse
  without changing playback. The first sequence of captures showed the
  status changing while the clock stayed at 00:03. With no mid-playback
  captures the second run reached 00:07 after two seconds on the player
  and five more via Square while another song was highlighted.
- The listener confirmed that the revised controls work correctly on
  the PSP-3000 with the regular volume reader and Japanese button layout.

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
- Each section includes `tab_left`, `tab_right` and `context`.
  Assign the same keys in both sections to keep those controls consistent.
  Settings opens a short menu containing Exit. An old `exit=SELECT` line is ignored.
  You can assign SELECT to another action. Exit has no one-button binding.

Use one of `CROSS CIRCLE SQUARE TRIANGLE UP DOWN LEFT RIGHT L R START SELECT`
per action. Names ignore case. A semicolon or number sign begins a comment.
Keep lines shorter than 127 bytes. Swap both sides together. If confirm and
back both say CIRCLE, only navigation reverts to its defaults. The same rule
handles unknown keys and repeated assignments. Reading the file alone leaves it intact.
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

### [`checkControls`](../tests/ppsspp-navigation.mjs#L2259)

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
    await capture(mode + 'Player', circle ? 'e52e2750eb8b9582a0bb34e5a9f6ea98207c3db640a2185797af3d69a74f88cf'
        : mode === 'controls-conflict' ? 'a33b0e8bc97852383cbc2231aa518a6288c1c9ca6ad9cb2ff5001b24e8d82cc5'
        : '62e6666138f5364221357e85daf81df36bff3171e14f61926cd22bfafd468c74');
    await press(back);
    // A restored bookmark also reopens its album. Go to the parent
    // first so Confirm must open a folder before it can play a song.
    await press(back);
    await press(confirm);
    await capture(mode + 'Songs', circle ? 'cc4c2a6b3240da35b700b4cfd43236cb9a89c73cb5dc2e89a21b2668a8c581ec'
        : '0e9c906bb1298270c270a24a51885abf2f08c2824d4720506002c887f0b1d4e1');
    await press('start');
    await capture(mode + 'Menu', circle ? 'fdac3410cb65fccd139f33ddd9b76296c5db68f50b2d88d90ea2b2eb6d852a93'
        : 'eb83e6e464753d4654d1143d6dc16007564ddcf6124a9fcaf6c40e70981034cf');
    await press(back);
    await press(back);
    await capture(mode + 'Root', circle ? '9bc3f5d681764080e3c2b9c90fb0acd56c313b3d1574cd45bb79149c20610dfc'
        : 'fc54870745141d72793510400ecd1b98fdde1de066b53b10a3e3851db281f167');
    await press('rtrigger');
    await press(confirm);
    await capture(mode + 'Settings', circle ? '5500667254a171d621e96cc5f30cc2410b2e03c7e81479a7c72dc49d7ed2a681'
        : '74c3aafd14c0452971a5bc41cf503d95ecf648b8630566f73f4e5e7fccfff2ef');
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

### [`checkRemap`](../tests/ppsspp-navigation.mjs#L2437)

Start with Japanese controls. Swap the two arrows, undo them, then exchange Circle and Square in Now Playing. Check that the file stays unchanged until the second Exit. Read it again after restart and play the test tone with Square.

<details>
<summary>Read the full function</summary>

```js
async function checkRemap() {
    const reload = process.argv[3] === 'controls-reload';
    const file = process.argv[2] + '/store/controls.ini';
    const before = readFileSync(file, 'utf8');
    assert.match(before, /confirm=CIRCLE\nback=CROSS/);
    for (const key of ['ltrigger', 'down', 'down', 'down', 'down', 'right', 'right']) await press(key);
    await capture(reload ? 'navES' : 'navEN', reload
        ? '5d3ef58df50a73a9a66dbec2da45663c13de341a5fa2d17132ea4ea88656c3cd'
        : '005396c81141dfbdfbc45993d7efcc3df5f7b2679a484f5afcab389e2d2dee67');
    if (!reload) {
        // Enter and leave use the same bindings as the folder arrows.
        for (const key of ['down', 'down', 'down', 'down', 'circle', 'left']) await press(key);
        await capture('swappedArrows', '4bc2cdd59b21f1e00e8d592f356ed8c184e97c1324a40b5eb04b8fab3d021b25');
        await press('right');
        await press('left');
        await capture('navAgain', '44242bd67049a0c4517b61231fe720cfecd052586a13fabb46e35b87bd9b07e4');
        // Return the arrows to their original assignments for the next launch.
        for (const key of ['down', 'down', 'down', 'down', 'circle', 'right']) await press(key);
        for (let i = 0; i < 7; ++i) await press('down');
        const last = await capture('contextBinding', 'ff9546eb9a34bbac38bba6d0dace8027cc5678876d67879d58b5ff33e0dbe0eb');
        await press('circle');
        await press('start');
        await capture('contextCancelled', last);
    }
    for (const key of ['left', 'down', 'right']) await press(key);
    const initial = await capture(reload ? 'playerES' : 'playerEN', reload
        ? '2e6ecf5151f87541f8d26666d75eb836d315b5d7062af52f372eebcc72566bb0'
        : '4d27e2fbbb1c8617b5b419076a0ca815b0a0448a85aec05675a014a44b79432c');
    await press('circle');
    await capture(reload ? 'promptES' : 'promptEN', reload
        ? 'e41c45c5f852139117508f547d7d2f5d49d5e317af501d40a29ed6a59dcd3281'
        : 'd02ac5b305f26b020a2d01801c5ee5ef7b25464bf98fc313de7da8bb99de6fd9');
    if (reload) {
        assert.match(before, /\[now_playing\]\nplay_pause=SQUARE\nback=CROSS\nstop=CIRCLE/);
        await press('square');
        await capture('unchangedES', initial);
        await press('rtrigger');
        await press('square');
        assert.ok(outputs().length > 0);
        await press('circle');
        assert.ok(releases() > 0);
        console.log('PASS saved Spanish button prompts and exchanged Play and Stop');
        return;
    }
    await press('square');
    const swapped = await capture('swappedKeys', 'bd571c045d261c7bbb283f4f5a86872341a35dfed35e2143e951b991d2b7474b');
    assert.notEqual(swapped, initial);
    await press('down');
    await capture('boldStop', 'b640975f7cbdb5131017dbb243f7b78f51068d542a786f5e1207f44a39c56a30');
    for (const key of ['up', 'circle', 'circle']) await press(key);
    await capture('revertedKeys', '71ebda5b28c42c1fb207b5090387e54d83bb8891a6f91d56166d97c50a01d0cd');
    for (const key of ['circle', 'square']) await press(key);
    await capture('redone', swapped);
    await press('left');
    await press('right');
    await capture('cleanVisit', '12c3bc0f52a8f00625d8f3e412474d2c0450bed61861fa170c48bbe45e18f286');
    assert.equal(readFileSync(file, 'utf8'), before);
    assert.equal(outputs().length, 0);
    await exitFromMenu('circle');
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(file, 'utf8'), before.replace('play_pause=CIRCLE', 'play_pause=SQUARE')
        .replace('stop=SQUARE', 'stop=CIRCLE'));
    console.log('PASS automatic exchange, cancellation, undo and save on exit');
}
```

</details>
