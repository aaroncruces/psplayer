# YAPMP first release

The first release should let someone find a song, play it, and see what
album it belongs to. Prioritize reliable playback and broader format support.

Target all PSP models using the [PSP-1000 hardware baseline](architecture.md).

## Core features

- Browse folders and select supported music files in a file browser.
- Find and select music through a music library.
- Play the selected song from either view and provide basic playback controls.
- Keep the player at full channel gain. Use the physical +/− buttons for
  system volume and show the [real volume and mute state](volume-startup.md) on supported devices.
  Verify this from the PSP Game menu as well as in PSPLink.
- Show album information and cover artwork when available.

## Music library

The library offers three lists for finding music already on the Memory Stick.
Users can play their files without creating or maintaining a catalog.

- **All Songs** lists every supported song in the library.
- **Albums** treats each folder containing songs as one album. Opening an
  album shows the songs directly inside that folder. Album tags are optional.
- **Artists** groups songs by artist.

The file browser remains available separately for navigating the folder tree.

### Library refresh

Scan the music folders once to build a saved library index. On later
launches, load that index without automatically scanning for changes.
Provide a **Refresh Library** action to pick up added, moved, or removed
music. Keep the file browser usable while the index is being built.
Editing tags and reorganizing files are outside the first release.

### Album artwork

1. Try `cover.jpg`, `cover.jpeg`, then `cover.png` until one works.
   Use the first valid cover for the entire album folder.
   Ignore all embedded pictures in that folder, even if individual songs
   have different artwork.
2. Only when the folder has no usable cover, try each MP3's embedded front
   cover independently. Skip image comparisons and deduplication.
3. Show the active theme's default cover if neither source works.

The current build [prepares folder art during startup](006-artwork.md).
Embedded pictures and manual refresh are later steps. During discovery, prepare [PSP-ready textures](architecture.md#album-artwork-cache)
for later launches within a fixed disk budget. Start with 64 MiB, adjustable
at build time only. A valid cache hit avoids decoding the source again.
Refresh Library updates changed artwork. Clearing the cache must leave
music and the library index intact. Treat the source music tree as read-only.
All generated artwork, temporary files and cache bookkeeping belong in
YAPMP's own application directory. Never put them beside the albums.

## Navigation and design

Arrange the tabs from left to right as **Now Playing**, **Playlist**,
**Browse** and **Settings**. Playlist is a placeholder. Settings opens a list of categories.
Where the planned library lists will open is still undecided. Button names below describe the default controls. Users can
edit the single [button mapping](controls.md) manually in `store/controls.ini`
and restart YAPMP to apply changes. On-screen prompts should reflect the
active bindings.

Press L for the previous tab and R for the next. Wrap at both ends.
Circle in Now Playing jumps straight to Browse.

Restore the previous listening session when available.

- With no saved song, show **No song selected** in **Now Playing**.
  Prepare Browse using the first music folder
  that opens, trying `ms0:/MUSIC/`, `ms0:/PSP/MUSIC/` and local `MUSIC/`
  in order. Circle stops at the music root.
- With a valid saved selection, open Now Playing with the last
  playing album, track and playback position. Preserve the browsed folder
  and highlight independently of the playing album. Restore playback paused
  until the user presses Play. If the song is missing, show the empty player.
- The [current bookmark](003-now-playing.md#return-to-the-last-song)
  restores the playing album and song as the Browse selection on restart.
  A second independent saved browsing location remains future work.
  Only a clean exit writes the bookmark. A stopped or finished song starts
  at zero. All four tabs stay available with no selection.

### Playback while browsing

Pressing ✕ on a song in Files or Library starts playback in the current
view. Keep the selection and scroll position intact. Show a compact playback
status bar at the bottom of both browsing tabs. As the user browses other
entries, the bar continues to show the playing song and its playback state.
From Browse, two taps of L or two taps of R reach Now Playing.

### Playback order

**Normal** is the only playback mode in the first release. Omit the mode
selector from the menus.

When the user selects a song, follow the displayed song order of the folder,
album, or library list where playback started. When a song ends, automatically
play the next song in that order. Stop after the last song.

Browsing another folder or list leaves the playback order unchanged.
Selecting a song there starts playback from that new list.

### Global settings

The rightmost **Settings** tab holds app-wide preferences, including the
active theme. The first working category is [Display](functions/settings.md#return-to-now-playing).
Its idle delay applies immediately to Browse and Playlist and saves on exit.

[Language](functions/language.md) offers System, English and Español.
Default to Spanish when the PSP uses Spanish and English otherwise.
Confirmation changes all four tabs at once. Cancel keeps the previous
language. Save a changed preference on clean exit beside the bookmark.
Preserve music metadata, filenames and theme artwork in either language.

Reserve START for a future contextual menu.

### Themes

Use an iPod Classic-inspired default with light backgrounds, silver-gray
gradients, dark text, and blue selection highlights. Keep the L/R navigation
and side-by-side Now Playing layout across themes.

Authors edit PNG or BMP assets and run a desktop converter to produce a
single installable folder of PSP-ready textures. They can replace individual
elements without rebuilding YAPMP.

Users select an installed theme in Settings. Save the selection, explain that
it takes effect on the next launch, and keep the current theme active until
then. Rendering must never access the filesystem.
See [theme design](theme-design.md) for requirements and implementation ideas.

### Now Playing with a selected song

- Show square album artwork on the left.
- On the right, show the song title, artist, and album in that order.
  Place the previous, play/pause, and next controls below the song details.
- Run a progress bar across the bottom, with elapsed time on the left and
  total duration on the right.

### Leaving the player

Use the [system exit prompt](controls.md#first-release-plan) on the PSP
logo or HOME button. Keep the quick SELECT exit only during development.
Decide its next action later.

## Ideas to explore

- **Screen off during playback.** Explore turning off the display when the
  user engages the HOLD switch while music continues playing. Check how
  HOLD and unlocking behave on a physical PSP before committing to this
  interaction.

## Later releases

Load the saved library immediately and check for changes in the background.

Explore analog seeking and a START menu for the highlighted item in Browse
or Library and the current song in Now Playing. Restore the selection on close.
Add Repeat One, Repeat All, and Shuffle after the first release. Track
these and other deferred features in the [project checklist](../TODO.md).

Add a button remapping screen in Settings that edits the same `store/controls.ini`.

Video can follow once music playback is stable.
Consider applying themes immediately if memory and playback tests support it.
