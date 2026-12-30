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

Playlist shows saved mixes and folder albums. Each folder containing
songs counts as one album. Opening one shows its direct songs. Browse
remains available separately for navigating the folder tree. Genres,
Artists and All Songs are outside the current iteration.

### Library refresh

On startup, let a background thread refresh the index of albums and
playlists. Show progress in the footer as with artwork preparation.
Keep the previous valid index usable while updating it and allow playback
and browsing throughout. Publish a complete replacement only after
success. Keep the old index if a scan or write fails.

### Album artwork

1. Try `cover.jpg`, `cover.jpeg`, then `cover.png` until one works.
   Use the first valid cover for the entire album folder.
   Ignore all embedded pictures in that folder, even if individual songs
   have different artwork.
2. Only when the folder has no usable cover, try each MP3's embedded front
   cover independently. Skip image comparisons and deduplication.
3. Show the active theme's default cover if neither source works.

The current build [prepares folder and MP3 art at startup](006-artwork.md#embedded-mp3-front-covers).
Manual refresh is a later step. During discovery, prepare [PSP-ready textures](architecture.md#album-artwork-cache)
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

On Now Playing, Left and Right [choose a neighbor](002-folder-playback.md#choose-a-song-before-pressing-play).
Keep playing during playback. From Ready or Pause, wait for Play on the new song.

Use normal order by default. The START menu in Now Playing and on its
Playlist shortcut offers Shuffle and Repeat. Repeat song restarts the same
entry. Repeat playlist returns to song 1 after the final song. A different
queue always starts with repeat off.

When the user selects a song, follow the displayed song order of the folder,
album, or library list where playback started. When a song ends, automatically
play the next song in that order. With repeat off, clear the queue after the last song.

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

START opens the contextual menu. Offer track details in Playlist and Browse.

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

Use the [system exit prompt](controls.md#leaving-yapmp) on the PSP
logo or HOME button. Both builds also offer Exit as the final command in START and Settings. SELECT is free by default.

## Ideas to explore

- **Screen off during playback.** Explore turning off the display when the
  user engages the HOLD switch while music continues playing. Check how
  HOLD and unlocking behave on a physical PSP before committing to this
  interaction.

## Later releases

Explore analog seeking. Track these and other deferred features in the
[project checklist](../TODO.md).

Add a button remapping screen in Settings that edits the same `store/controls.ini`.

Video can follow once music playback is stable.
Consider applying themes immediately if memory and playback tests support it.
