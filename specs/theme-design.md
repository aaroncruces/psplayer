# Theme design

## Classic theme definition

The first authoring format keeps the layout fixed. Artists can edit
[images and colors](../src/themes/classic/README.md). YAPMP owns the
positions, canvas sizes, labels, button meanings and tab order. The
`.def` maps belong to the player. Restyling an existing theme needs no
changes to C. The build packs every source theme folder into both
runtime packages. The PSP lists folder names at startup and loads the selected artwork.
Classic remains mandatory. Each design uses the same amount of VRAM.

The PSP can [convert edited PNGs](cache-rebuild.md) on its file worker.
Keep the editable folder and the eight packed fallbacks together. Each
theme has a separate directory under `cache/themes/`.

[File checks](integrity.md) run before changed PNGs can replace a sheet.
Settings displays the first failing path on its Force rebuild cache row.

## Current visual baseline

The [first release design](first-release.md#themes) calls for a light
iPod Classic-inspired theme across screens. The current Now Playing screen
uses the same navigation bar as Browse, blue controls and a side-by-side cover layout.
Every launch opens Now Playing. With no saved song, the empty panel says
**No song selected**. Playlist and Settings reuse Browse rows and its highlighted background. Classic supplies
the shared map. Each design has its own pictures and edge setting. Review
all four tabs together when making changes.

## Change the theme during playback

Start a song and open **Settings → Theme**. Up and Down only move the
highlight. Confirm with × or Right. The picker stays open so you can try
several designs. Wait for **Current** to move and **Setting changed** to
appear. Circle or Left leaves the list. It discards a highlighted but
unconfirmed choice. A confirmed choice stays in effect.

Imagine switching from Dark Mode to Schwarzwalder while the current
song is playing. The [picker](functions/settings.md#settings_screen_update)
sends [one row number](#file_worker_theme) to the file worker. Track
opening takes priority. A manual cache rebuild must finish before a
new switch can start. A pending switch ignores another Confirm.

```mermaid
flowchart TD
    A[Confirm a theme] --> B[Worker checks its files]
    B --> C[Stage eight complete pages in RAM]
    B -->|Missing file| D[Keep current design]
    C -->|Read or allocation failed| D
    C -->|All ready| E[Main installs all pages before drawing]
    E --> F[Show Current and resume normal cache checks]
    F --> G[Save the folder name on normal exit if changed]
```

A design needs three 16 KiB icon sheets, 152 + 256 + 61 KiB of tab
artwork, a 128 KiB menu and a 56-byte palette. The temporary set costs
645 KiB plus 56 bytes before allocator overhead. The [staging loop](#theme_cache_stage)
uses existing cached or packaged files. Until all eight are ready,
the old design stays usable. A failed allocation frees even the partial
page. Main replaces the complete set between frames using the existing
VRAM addresses. No second set of VRAM pages is needed. The converter
can refresh changed source PNGs after that first usable frame.

For example, moving the highlight to Dark Mode reads no texture files.
Confirming it reads eight pages from the file cache or the packaged
design. The [renderer](../src/lib/graphics/framebuffer.c#L538) frees the
old backgrounds and palette as it takes ownership of their replacements.
After uploading the icons and menu it frees those temporary buffers too.
The old design now lives only on storage. Switching back reads it again.
The private PSPLink test reads from the PC over USB. Timing on the Memory
Stick can differ.

The [folder list](#settings_list_themes) reserves 1 KiB for up to 32
names including Classic and the startup design. Classic is the only
default. The [same naming rule](#theme_label) applies to every folder,
including third-party additions. Each underscore becomes a space and
each word starts with a capital if it begins with a lowercase letter.
For example, `schwarzwalder_black` appears as **Schwarzwalder Black**
even when the Spanish dictionary supplies **Tema** and **Actual**.
Only Classic installed means there is no alternative
to select and no Theme row. Adding folders takes effect on restart.
[Normal exit](#settings_save_theme) stores the selected folder name in
`store/settings.ini` so adding a folder earlier in the list cannot move
the choice. A change rewrites this file in two lines, dropping any
custom comments or unused sections from older templates.
If the final design matches the one at startup, the file stays untouched.

### Live picker verification

- **PPSSPP** — [The picker test](#checkthemepicker) runs with
  `bash scripts/ppsspp-test.sh --picker`. Cancelling matched the original
  screen. A missing song icon kept Dark Mode visible and marked Current.
  Restoring it allowed a retry. Both VRAM margins matched each design,
  audio blocks advanced, the INI stayed unchanged until SELECT and a
  Spanish restart showed the saved choice. An initial five-minute tone
  ended early under turbo. The test now uses a longer private tone.
  One emulator capture timed out reading memory. Both Schwarzwalder
  comparisons passed on retry in English, Spanish and fallback mode.
  After removing the four theme names from the dictionaries, the picker
  and Dark Mode checks passed again. Both languages showed **Classic**
  and **Dark Mode**, with translated headings and prompts.
- **PSPLink** — Cancelling left Classic active. All three alternatives
  applied, SELECT saved Schwarzwalder Black and a fresh launch restored it.
  Switching back to Classic worked. All 32 cached pages matched the
  packaged copies byte for byte. In a separate Spanish test, removing
  `schwarzwalder/icons/song.png` left **Actual** beside the active design,
  showed the error in Spanish and preserved `active=dark_mode` on exit.
  One run with screen captures stayed on Loading. The cause is unknown.
  In a fresh run without captures during playback, the same song reached
  00:20 across three switches and paused in Schwarzwalder Black. This
  automated run was muted.
  After the naming change, a private Spanish copy included an extra
  folder called `PSP_blue`. Both the list and summary displayed **PSP Blue**.
  Normal exit wrote `active=PSP_blue`, preserving the capital letters and
  underscore. The extra folder exists only in that test copy.
- **Listener** — The owner liked the appearance and reported that the
  switch felt instantaneous. The listening test used the regular player
  with its volume bar and physical controls. The owner confirmed theme
  switching on the folder-name build and reported a separate [Ready
  navigation issue](002-folder-playback.md#choose-a-song-before-pressing-play).
- **Package** — The four theme trees and all 260 English and Spanish
  entries matched between development and standalone builds. The picker
  uses the existing list artwork and the translated Current marker and
  confirmation. No separate background is drawn in C.
- **Power** — The worker uses the same image initialization guard as its
  converter. Only one file job runs at a time. Main ends that guard after
  the last upload or failure, starting the ordinary 500 ms grace period.
  The decoder retains its separate guard. Real POWER flicks, firmware sleep
  and a launch from the Memory Stick remain untested for this revision.

## Schwarzwalder

Open Browse and move the highlight down one song. The selected row
turns red and the white note moves with it. Both designs keep the
background plain so the cherry red comes from the controls and highlights.

| Design | Value under `[theme]` in `store/settings.ini` | Where to look |
| --- | --- | --- |
| [Schwarzwalder](../src/themes/schwarzwalder/README.md) | `active=schwarzwalder` | Warm chocolate tabs and footer with a raspberry highlight. |
| [Schwarzwalder Black](../src/themes/schwarzwalder_black/README.md) | `active=schwarzwalder_black` | Near-black panels, red controls and cocoa details. |
| [Dark Mode](../src/themes/dark_mode/README.md) | `active=dark_mode` | Charcoal panels and blue controls. |
| [Classic](../src/themes/classic/README.md) | `active=classic` | Default light design. |

Use [Settings → Theme](#change-the-theme-during-playback) or edit the existing entry while closed. The
[gallery](theme-comparison.html) lets you compare all 89 PNGs in each
pair, including the ordinary and highlighted drawings. The English
and Spanish dictionaries still supply every label.

### Add a matching folder

For example, copy a complete source design to `src/themes/cherry_2/`.
Use 1–31 ASCII letters, digits, underscores or dashes. Leave the names
`default` and `temporal` for older installations. Use a unique name even
when ignoring upper and lower case on the Memory Stick. Edit the PNGs and
`theme.ini`, then build. Copy the complete `release/themes/cherry_2/`
folder beside Classic and set `active=cherry_2`. A valid name cannot
contain a slash or a dot, so `../cherry_2` cannot choose a parent folder.
The build [packs the directories](functions/asset-tools.md#build).
The PSP [checks the name](functions/settings.md#issafethemename) once at
startup and [validates the installed files](#theme_cache_select) before
committing to the choice. It can use a new packed folder without compiling
the name into the player. The picker lists installed folders at launch.

### Schwarzwalder checks

- **PPSSPP** — Run `bash scripts/ppsspp-test.sh --schwarzwalder` and
  repeat with `--schwarzwalder-black`. Both passed in English and Spanish
  across four tabs and START. The second launch reused all eight cached
  files. Hiding the normal song icon restored Classic even with a warm
  cache. The same checks passed for `--dark`.
- **PSPLink** — Separate runs displayed each version with アイドル selected,
  the cover, both note states, the four tabs and the START menu. For each
  design the eight files created on the PSP matched the PC packer byte
  for byte. Both Spanish song menus fit. Hiding the required song
  picture restored Classic and displayed Check file in Settings.
  The listening build uses the regular physical controls, the
  system volume bar, English and Cross to confirm.
- **Package** — The developer and standalone themes and languages matched.
  The installed Memory Stick copy was left unchanged. A launch from the
  Memory Stick and actual POWER or suspend tests remain unverified.
  Selection stays inside the existing startup guard. Before the player
  acquires that guard, firmware handles the power switch.
- **Listener** — The owner liked the warm colors but found the cherries too
  literal on the LCD. Both themes now use plain backgrounds. The owner
  approved the revised Schwarzwalder Black on the PSP.

## Dark Mode

Close YAPMP, replace the `active` value under `[theme]` in `store/settings.ini`
with `dark_mode`, then restart. To switch back, use `classic`. The older
`default` spelling also selects Classic. The live picker also offers Dark Mode.

```mermaid
flowchart TD
    A[Check required files including Classic] -->|Missing| B[Show the filename and require exit]
    A -->|Complete| C{Requested another folder?}
    C -->|No| D[Classic]
    C -->|Yes| E{Valid definition, required sources and eight complete files?}
    E -->|Yes| F[Chosen design]
    E -->|No| D
    D --> G[Read the chosen cache or its shipped pages]
    F --> G
    G --> H[Draw first frame, then check PNGs on the file worker]
```

Try moving the highlight down one song. The first row uses the blue
`song.png` again and the second uses the white `song_selected.png`.
Both pictures live in the buttons sheet, side by side in rows 220–239.
Changing either PNG can rebuild that one 16 KiB sheet. A different theme
adds files on the card without reserving another 16 KiB of video memory.
The GPU still draws the same rectangles. The language dictionaries still
supply all labels. No theme text is baked into backgrounds.

For a failure example, a missing required dark `song.png` selects Classic
for the whole run and Settings reports the path. The preference remains
`dark_mode` so repairing the file and restarting restores the design.
An absent optional selected variant can borrow its ordinary drawing.
The startup check covers source presence and packed lengths. The worker
checks image contents and dimensions before replacing the last good sheet.

Follow [main](003-now-playing.md#main), [theme_cache_select](#theme_cache_select),
[theme_cache_load](cache-rebuild.md#theme_cache_load) and
[theme_cache_step](cache-rebuild.md#theme_cache_step) in that order.
[The packer](functions/asset-tools.md#prepare) writes separate named
folders for the development and standalone players.

### Dark Mode checks

These results cover the first release of the theme. See the
[follow-up checks](#editable-details-verification) for the new artwork.

- **Packaging** — A clean build installed both designs. The final development
  and standalone trees matched for themes and languages. A pixel comparison
  found a distinct dark drawing for every one of the 67 icons, including
  the four face buttons, D-pad, shoulder keys, SELECT and codec badges.
  Launching this package from the Memory Stick remains untested.
- **PPSSPP** — Run `bash scripts/ppsspp-test.sh --dark`. The
  [screen check](#checkdarkmode) passed on all four tabs and the START menu
  in English and Spanish. The Spanish restart reused every cache key.
  Removing the ordinary note in a private copy brought back Classic.
- **PSPLink automation** — The player paused アイドル at 00:05, with the
  Japanese title and album cover visible. Browse showed both note variants.
  START showed the English and Spanish commands in separate runs. Force
  rebuild produced all eight files byte for byte. The next launch left
  all eight files and their eight keys untouched. An earlier fallback run
  overlapped the Spanish copy, so its screen was discarded. After resetting
  PSPLink the isolated run used Classic and named the missing
  `themes/dark_mode/icons/song.png` in Settings.
- **Power** — The existing launch guard surrounds selection and graphics
  setup through the first usable frame, with a further 500 ms for a late
  switch press. Before the entry point acquires the lock the firmware owns
  the switch. Simulated startup presses and four simulated sleep and wake
  cycles passed in PPSSPP and PSPLink. A first simulation counted an
  unrelated thread's file close. The repeat measured the audio thread only.
  A real POWER flick and firmware suspension remain untested for this theme.
- **Listener** — The PSP-3000 owner liked the result on the LCD and spotted
  some elements that still look like Classic. They requested a comparison
  of the variants and theme control over the remaining decorative drawing.

### What can I change without editing C?

Open the [side-by-side artwork gallery](theme-comparison.html) in a browser.
It reads the original PNGs directly, with a switch for actual pixel size.
Choose either drawing to open the file. For example, compare the two L
keys with the two Play triangles. The outlines and colors differ, while
the triangles retain the same familiar silhouette. The PSP packs these
pictures into 16-bit textures before display.

## Editable details

Play a song and watch its elapsed time. The PSP draws the empty track,
then reveals the playing portion of a second image. The theme controls
the shape inside this rectangle. The player calculates the visible width.
Dark Mode uses cyan segments for time and mint green for volume. Classic
keeps its continuous blue bars. Both use the same [map](../src/themes/classic/backgrounds.def).

| Opaque PNG | Size | Texture and start (x, y) | What changes on screen |
| --- | --- | --- | --- |
| `progress_fill.png` | 348 × 8 | Player B (108, 31) | Elapsed time exposes columns from the left. Unknown duration leaves the track empty. |
| `volume_fill.png` | 60 × 5 | Player B (108, 39) | Each system volume step reveals two columns. |
| `empty_tile.png` | 32 × 241 | Player A (480, 0) | Fifteen copies cover the body below the tabs. Keep the center quiet for the empty message. |
| `divider.png` | 32 × 1 | Browse A (480, 151) | Lines repeat around each translated Playlist heading. |
| `list_spinner.png` | 104 × 13 | Menu (328, 0) | Eight horizontal frames, each 13 × 13, behind Scan or Art on list screens. |
| `player_spinner.png` | 104 × 13 | Menu (328, 13) | The same timing with a different footer color on Now Playing. |

Each spinner PNG includes its own opaque backdrop. Match it to the
footer under the animation. The current frame starts at one of columns
0, 13, 26, 39, 52, 65, 78 and 91. The GPU displays exactly 13 columns.
When idle, the player skips the spinner and draws the footer normally.

```mermaid
flowchart LR
    A[Theme PNGs] --> B[Desktop packer or PSP cache worker]
    B --> C[Existing RGB565 pages]
    D[47 seconds of 94] --> E[174 visible columns]
    E --> F[framebuffer_strip]
    C --> F
    F --> G[GPU draws the fill over the track]
```

The first row of the Play button occupies columns 0 through 107 on B.
[The packer](functions/asset-tools.md#backgrounds) therefore accepts a
progress fill beginning at 108. Moving it left one pixel would overwrite
Play and fails the build. [The drawing call](#framebuffer_strip) reads
the packed region without fetching a PNG. The new pictures occupy unused
columns of four existing pages, adding no VRAM and no extra tab transfers.

Open the selected theme's `theme.ini` and edit its `[colors]` section.
`menu_dim` covers the tab beneath START and the button remapping prompt.
`menu_shadow` shades the area just behind each panel. `hold_dim` covers the
initial dim period while HOLD is active. All three take RRGGBBAA, with
00 for transparent and FF for opaque. `fade` uses six digits because the
timer controls its opacity. The fully black HOLD screen stays black.
The palette grows from 40 to 56 bytes in main RAM. Install the matching
player and both full theme directories together. Do not mix older sheets
with this build.

Start at [framebuffer_strip](#framebuffer_strip) to see exactly how a
rectangle becomes a visible bar. Follow [draw_progress](003-now-playing.md#draw_progress),
[draw_device_status](003-device-status.md#draw_device_status) and
[render_art_status](003-now-playing.md#render_art_status) to see the
three different ways the screens choose a width and offset. The
[Settings prompt](functions/settings.md#draw_button_prompt) uses the same
[palette validation](integrity.md#valid_preference) as START.

If a texture cannot be loaded, keep a minimal readable recovery screen.
Drawing emergency text when files are broken serves a separate purpose
from styling the normal player.

### Editable details verification

- **Build** — Both packages included the same English and Spanish
  dictionaries and the same two themes. The clean build check passed.
  The Memory Stick installation was left alone.
- **PPSSPP** — The targeted `--dark`, `--tabs`, `--controls`, `--cache`,
  `--required` and `--integrity` checks passed. These include a missing
  Dark Mode icon, malformed opacity, both languages and switching tabs.
  The first idle test counted a redraw from the cache worker. The
  [revised test](003-playback-tests.md#checktabs) waits for conversion
  before counting. A temporary display test checked both designs at
  half and full scale and cycled through the eight spinner frames.
- **PSPLink** — In separate runs, the player showed the English and
  Spanish START menus, Playlist dividers and the control assignment prompt.
  Rebuilding the Dark Mode cache produced the same eight files as the
  desktop packer. A temporary test supplied fixed readings to the renderer.
  At 00:47 of 01:34 the progress fill reached column 239. Volume 15
  filled 30 columns. The two meters at half and full, one frame in each
  notification area, the empty body, the full fade and the dimmed progress
  strip matched PPSSPP at the PSP's 16-bit color precision.
- **Test interruption** — A direct framebuffer transfer from the first
  diagnostic stalled PSPLink. The owner had to remove and replace the
  battery. The replacement diagnostic left capture to PSPLink's
  `scrshot` command. All six captures completed. Neither diagnostic
  ships in the player.
- **Power** — Simulated startup and wake checks passed in PPSSPP.
  This change adds no initialization phase. Real startup POWER presses
  and firmware sleep remain untested for this revision.
- **Listener** — The owner liked the result on the PSP-3000 LCD and
  noticed both the dashes around Playlist headings and the subdivisions
  in elapsed time. Both come from the theme PNGs. To try continuous lines
  in Dark Mode, fill the entire width of each drawing with its accent
  color and rebuild the cache.

## Backgrounds by tab and region

In Browse, press Down. The previously selected row returns to
`browse_normal.png`. The next row gets `browse_selection.png`. Each
background is a picture behind the current names, icons and numbers.
Edit the [source PNGs](../src/themes/classic/backgrounds/) at their
original sizes. Keep them opaque. Keep the text out of the picture.

For the two header images, design each 240-pixel half as a repeatable
background. The [GPU draws](functions/framebuffer.md#framebuffer_tab_header)
the inactive half twice, then the first 100 columns of the selected half
under one caption. Playlist borrows the Now Playing header.
Settings borrows the Browse header.
Each shoulder icon has a 40-pixel margin of its own. The centers
are (20, 13) and (460, 13). Keep notifications in the footer. The
[Art indicator](003-now-playing.md#render_art_status) uses columns
352 through 390 on every tab. The source sizes and VRAM allocations stay the same.

| Source file | Size | Page and first row | Upper left on the LCD |
| --- | ---: | ---: | --- |
| `browse_tabs.png` | 480 × 27 | A 40 | (0, 0), selected left half and inactive right half |
| `browse_folder.png` | 480 × 24 | A 67 | (0, 27), behind the folder name |
| `browse_normal.png` | 480 × 20 | A 20 | (0, 51 + 20 × slot), including empty rows |
| `browse_selection.png` | 480 × 20 | A 0 | (0, 51 + 20 × slot), highlighted row only |
| `browse_footer.png` | 480 × 61 | A 91 | (0, 211), includes the two white lines above the controls |
| `now_playing_header.png` | 480 × 31 | B 0 | (0, 0), inactive left half, selected right half and four padding rows |
| `now_playing_body.png` | 480 × 219 | A 0 | (0, 31), includes cover frame, shadow and metadata rule |
| `now_playing_footer.png` | 480 × 22 | A 219 | (0, 250) |
| `playback_button.png` | 108 × 30 | B 31 | (279, 159) |
| `progress_track.png` | 350 × 10 | A 241 | (65, 230) |
| `volume_track.png` | 60 × 5 | A 251 | (390, 206), when volume is available |

The [desktop packer](functions/asset-tools.md#backgrounds) and C read
[the same coordinates](../src/themes/classic/backgrounds.def). The main strips
start at zero. [Additional pictures](#editable-details) share unused columns. Each row takes 1,024 bytes,
including unused columns. The build rejects overlaps inside the same
tab and page, a wrong image size or transparent background pixels.

```text
Shared page     Browse                 Now Playing
A  512 × 256    0..19    selection     0..218     body
                20..39   normal        219..240   footer
                40..66   tabs          241..250   progress
                67..90   folder        251..255   volume
                91..151  footer
                152..255 untouched
B  512 × 64     untouched              0..30      header
                                       31..60     button, fills beside it in 31..43
                                       61..63     untouched
```

The GE reads the highlight from A at (0, 0) whether its LCD row
starts at y = 51 or 71. Drawing the eight list slots also covers every
empty row. Opening a shorter album cannot leave old names behind.

For a dark list, give normal rows a dark background and set
`browse_ink` and `browse_muted` to lighter six-digit RGB colors in
[theme.ini](../src/themes/classic/theme.ini). Check the footer and
folder name too, since those labels share the same colors. The
[foreground table](functions/asset-tools.md#colors) supplies the text,
the > glyph and overlay colors. Each moving meter has its own image. All icons use their own artwork.

## Classic icons

Press Cross in Browse. The round key below the list tells you what to
press. The word beside it explains what will happen. The same key sits
on a blue button in Now Playing, where the action changes from Pause to
Resume. Silver shoulder keys remain on both screens. The [common bar](003-now-playing.md#tab_bar_render)
uses the same positions and label colors even before the first selection.
Its first 27 lines swap active halves at x = 240. Four lines below the
player tabs meet the body at y = 31. Before a song is selected, the
`player_empty` color fills the remaining rows behind **No song selected**.
The player status symbol sits just above the title, centered at (218, 50).
Screen code owns the layout and controls. The theme supplies the artwork and colors.

### Song rows in Browse

Start with the six note, MP3 and CPU images in the framebuffer margins. The pair of beamed eighth notes
identifies a song. The badge identifies its format. Each pair may have
different shapes and colors on the highlighted row. A missing selected
picture reuses the matching normal picture at build time.

| Source image | Canvas | Sheet | First column and row |
| --- | --- | --- | --- |
| `song.png` | 16 × 20 | A | 0, 220 |
| `song_selected.png` | 16 × 20 | A | 16, 220 |
| `mp3.png` | 20 × 10 | A | 0, 240 |
| `mp3_selected.png` | 20 × 10 | B | 0, 240 |
| `cpu.png` | 12 × 10 | A | 20, 240 |
| `cpu_selected.png` | 12 × 10 | B | 20, 240 |

The notes share rows 220 through 239. Each MP3 image takes the first
20 pixels of rows 240 through 249 on its sheet. The CPU chip fills the
remaining 12 pixels of those rows. The two margin textures
still end at row 255. Rows 256 through 271 stay outside each texture.

The third sheet stores 32 drawings. VORBIS occupies rows 60 through 69
and OPUS occupies rows 70 through 79. The HE variants and MONO occupy
rows 80 through 109. AAC-LC ends at row 119. The next power of two
that fits is 128 rows. At 64 pixels
per row and two bytes per pixel the sheet takes 16 KiB in VRAM.
The two framebuffer margins keep their original layout.

| Source stem | Canvas | Normal (u, v) | Selected (u, v) |
| --- | --- | --- | --- |
| `flac` | 20 × 10 | 0, 0 | 0, 10 |
| `wav` | 20 × 10 | 20, 0 | 20, 10 |
| `wma` | 20 × 10 | 0, 30 | 20, 30 |
| `aac` (AAC-LC) | 26 × 10 | 0, 110 | 26, 110 |
| `ac3` | 20 × 10 | 0, 40 | 20, 40 |
| `ffmpeg` | 12 × 10 | 40, 70 | 52, 70 |
| `at3` | 20 × 10 | 40, 30 | 40, 40 |
| `at3plus` | 20 × 10 | 0, 50 | 20, 50 |
| `rate_44100` | 20 × 10 | 40, 0 | 40, 10 |
| `rate_48000` | 20 × 10 | 0, 20 | 20, 20 |
| `opus` | 20 × 10 | 0, 70 | 20, 70 |
| `he1` | 30 × 10 | 0, 80 | 30, 80 |
| `he2` | 30 × 10 | 0, 90 | 30, 90 |
| `mono` | 20 × 10 | 0, 100 | 20, 100 |
| `vorbis` | 26 × 10 | 0, 60 | 26, 60 |
| `at1` | 20 × 10 | 40, 20 | 40, 50 |

[The drawing routine](003-now-playing.md#song_badges) reserves LCD
columns 390 through 477 in Browse. A mono song shows MONO starting
at 404. A CPU warning normally begins at 412, moving left to 390
when both symbols appear. The rate stays at 426 and the format at 448.
Most labels end at 467. VORBIS and AAC-LC reach 473. HE-AAC1 and
HE-AAC2 reach 477. For AC-3 and other FFmpeg songs the CPU chip begins at 398
and the FFmpeg symbol at 412. They each occupy 12 columns. The two
FFmpeg drawings fill the space to the right of OPUS on the same sheet.

Now Playing begins the strip at column 208 on line 127. Each
additional label follows a two-pixel gap. For a mono FLAC, the chip
starts at 208, MONO at 222, rate at 244 and FLAC at 266.
A mono AAC-LC song starts with MONO at 208, rate at 230 and profile
at 252. The chip warns of software decoding and stays visible
while paused. Power use is unmeasured.

### Selectable icons

Classic uses a blue [folder.png](../src/themes/classic/icons/folder.png)
and a white [folder_selected.png](../src/themes/classic/icons/folder_selected.png).
Each is an independent drawing. Try a closed folder for the normal
row and an open one for the highlighted row. They can have different
shapes, lettering, colors and transparent areas.
Keep both canvases at 32 × 20, including their transparent margins.

| Theme supplies | Normal row | Highlighted row |
| --- | --- | --- |
| Both files | `folder.png` | `folder_selected.png` |
| Only the base file | `folder.png` | Identical copy of `folder.png` |
| No base file, two formats for one name or a malformed variant | Build stops | Existing installation is preserved |

The [packer](functions/asset-tools.md#prepare) applies this convention
to names ending in `_SELECTED` in the icon map. The selected slot takes
the same space even when a theme reuses the base drawing. Folders, notes, formats, sample rates and CPU warnings
each have two states. Physical key hints stay the same as the
selection moves. There is no icon tint setting.

### Replace an icon

1. Open [the editable images](../src/themes/classic/icons). Keep the
   name and the original canvas size, including transparent margins.
   For example, replace `play.png` with your own PNG or remove it
   and use `play.bmp`. Use PNG for transparency. Supply
   exactly one file per name.
2. Run `./scripts/prepare-theme-assets.sh`. A normal build also runs
   [the packer](functions/asset-tools.md#prepare). It checks the sizes
   and packs the same three sheets for the emulator and PSPLink.
3. Copy the complete folder from `release/themes/classic/` to the same
   folder under the application directory and restart. Update the
   executable and files together. Only Classic loads in this build.

The [shared map](../src/themes/classic/icons.def) determines where each
icon goes. In `ICON(CIRCLE, 0, 0, 20, 32, 20, "O")`, sheet zero
supplies a 32 × 20 crop starting at column 0 and row 20. If the
installed sheet is missing the screen uses O. The smaller MP3 drawings leave
a 12 × 10 space to their right and six whole rows below. The third
sheet has two full rows free at the bottom.

### Choose icon edges

In [Classic’s theme.ini](../src/themes/classic/theme.ini), set the outline
style once for the icon sheets. Run `./scripts/prepare-theme-assets.sh` and
restart the player with the rebuilt button, symbol and format files.

```ini
[icons]
edges = crisp
```

| Setting | What happens to a partly transparent edge |
| --- | --- |
| `crisp` (Classic) | Increase contrast near the edge while retaining partial coverage. For instance, 96 becomes 80 and 160 becomes 176 before packing. |
| `sharp` | Opacity 0–127 becomes clear. At 128–255 the pixel completely covers the background. |
| `smooth` | Preserve the top four bits of opacity for 16 possible levels. |

With no setting the converter uses `smooth`. Other values stop the build
with a message. This setting changes only transparency. Shading inside
an opaque key comes from the source picture. To change its lettering,
edit the PNG. The PSP samples one stored pixel per screen pixel in
all three styles. The PSP and desktop packers read the same INI.

### Where the images live

The LCD uses columns 0 through 479. Each RGB565 framebuffer row has
another 32 pixels, from 480 through 511. Both margins together occupy
34 KiB of the 544 KiB already reserved for the screen buffers.
The GE can use 256 of the 272 rows as a power-of-two texture, giving
two 32 × 256 RGBA4444 pages. The last 16 rows in each margin stay
black. Those spare rows account for 2 KiB inside the buffers.

Each 32 × 256 sheet ends in a 32 × 6 AAC-MAIN drawing. Rows 250–255
hold the normal badge in the button sheet and the selected one in the
symbol sheet. The last pixel in Browse is LCD column 479.

Each row has 960 visible bytes and 64 hidden bytes. The
[desktop converter](functions/asset-tools.md#texture) stores four bits
per channel so the icon still has opacity. The GE mixes the key into
the background and stores just the resulting red, green and blue.
See the [byte map and comparison](functions/framebuffer.md#moving-classic-to-16-bits).

### One file per VRAM page

Run `./scripts/prepare-theme-assets.sh` after editing. A normal build also
runs this step. In [the source folder](../src/themes/classic/) you will
see PNGs and the settings and maps. The installable folders are under
`release/themes/`. PSPLink has the same set under `tmp/themes/`. Every
design uses this table.

| File | Permanent C descriptor | First byte relative to VRAM | File size |
| --- | --- | ---: | ---: |
| `buttons.rgba4444` | `icon_pages[0]` | `0x0003c0` | 16 KiB |
| `symbols.rgba4444` | `icon_pages[1]` | `0x0443c0` | 16 KiB |
| `formats.rgba4444` | `icon_pages[2]` | `0x0d8000` | 16 KiB |
| `browse_a.rgb565` | `background_pages[0]` | `0x088000` | 152 KiB |
| `now_playing_a.rgb565` | `background_pages[0]` | `0x088000` | 256 KiB |
| `now_playing_b.rgb565` | `background_pages[1]` | `0x0c8000` | 61 KiB |
| `menu_a.rgb565` | `menu_page` | `0x0dc000` | 128 KiB |
| `colors.rgba8888` | `theme_colors` | Main RAM | 56 bytes |

[Startup](functions/framebuffer.md#load_theme) transfers two sheets into the screen
margins and a third into its own permanent page. In the margins, each icon row occupies 64 bytes in the
file. In VRAM the next row begins 1,024 bytes later. Background files
already contain the required row padding. Each tab has one file per page
it uses. Browse and Now Playing take turns using page A.

The renderer retains 469 KiB of background rows and the 56-byte palette
in RAM until a replacement arrives or the app exits. Each tab needs its complete set before it can use
custom backgrounds. For example, a truncated `now_playing_b.rgb565`
disables both player pages. Built-in fills and default label colors
keep Now Playing readable. Browse still works independently. A missing
palette uses the default colors. Size checks cannot detect corrupt
pixels in an otherwise complete file.

## Loop beside Now Playing

Classic packs [the loop arrows](../src/themes/classic/icons/loop.png) into
`formats.rgba4444` at (52, 60). The 12 × 10 image ends at column 63 and
row 69, inclusive. This uses the right edge of the existing 64-pixel sheet.
The heading centers the words and arrows as a group when loop is on.
With loop off, the words alone are centered.

The separate [Repeat song drawing](../src/themes/classic/icons/loop_one.png)
uses the gap beside the AAC badges at (52, 110). Its last pixel is at
(63, 119), just above the M3U row. Both icons also fit beside the song
count in Now Playing. No new texture or VRAM allocation is needed.

## Context menu backgrounds

Press START over a song. The menu uses five independent images in
[Classic backgrounds](../src/themes/classic/backgrounds/). Edit them and
rebuild the theme. The same strips cover action menus, destination lists,
confirmations and error messages. The PSP draws its own keyboard.

| Source | First row in `menu_a.rgb565` | Width × height | Drawn where |
| --- | ---: | ---: | --- |
| menu_header.png | 0 | 328 × 28 | Title |
| menu_detail.png | 28 | 328 × 24 | One copy per filename or message line |
| menu_normal.png | 52 | 328 × 24 | Each unselected action |
| menu_selected.png | 76 | 328 × 24 | Highlighted action |
| menu_footer.png | 100 | 328 × 28 | Button hints |

For example, Delete has two detail rows and two choices. The panel is
28 + 4 × 24 + 28 = 152 pixels high and starts at y = (272 − 152) / 2 = 60.
The GPU dims the previous screen and draws a small shadow. The
`menu_dim` and `menu_shadow` values in each theme select the colors and opacity.
Classic uses black at 128 and 80 out of 255. Dark Mode uses a navy tint.
The menu strips, text and icons are editable. The GPU places the
strips at x = 76 through 403 and draws the labels and buttons on top.

Startup uploads one 512 × 128 RGB565 sheet. Each menu strip
uses the first 328 columns. Spinner frames occupy columns 328 through 431
on the first 26 rows. At two bytes per pixel the sheet takes
128 KiB, from offset `0x0dc000` up to but excluding `0x0fc000`.
The upload buffer is then released. Opening START needs no file reads or
tab swaps. If the sheet fails to load, the menu uses solid fills.

PPSSPP and PSPLink both displayed a test skin with distinct colors for
all five strips. The player for listening uses the original Classic colors.

## Requirements

The authoring and installation goals below extend beyond the current
two shipped designs. A Settings picker is still planned. Today, edit the
active folder name in `store/settings.ini` and restart the player.

- Prioritize easy creation and sharing. Designers work in a source folder.
  A desktop tool creates a separate folder that users copy to the PSP.
  Replacing one icon should take one image file and no programming.
- In Settings, list installed themes and save the user's selection. Show
  “Restart YAPMP to apply this theme.” Keep the current session unchanged.
- Load the active theme at startup. After loading, drawing any screen must
  use only data already in memory. Switching tabs must require no theme reads.
  Discover installed themes outside the render loop.
- Reuse visual elements across screens and keep memory use low enough for
  responsive navigation during MP3 playback.
- The prototype does not constrain the theme format, asset pipeline, or
  renderer.

## Author workflow

Ship the default theme as a working example with a guide to image names,
dimensions, and transparency. Here is a small example called Ocean.

    theme-sources/
      Ocean/
        theme.ini
        icons/
          play.png
          pause.bmp

Support PNG and BMP source images. An optional `theme.ini` can specify
colors and gradients. Ocean replaces two icons and some colors. Other
elements inherit the default style. Use the same workflow for the default
theme. The player owns layout, navigation, and playback behavior.

## Desktop conversion

Provide one command that validates the input, converts images to PSP-ready
textures, and writes an installable folder such as `themes/Ocean/`. Preserve
the source files. Report the file and reason for any conversion error.
The installed folder includes editable PNGs and settings alongside prepared textures.
Users can install a shared folder without running the tool themselves.

The tool should choose the texture format and handle padding, alignment,
and any packing. Evaluate RGB565 for opaque images and RGBA4444 or RGBA8888
for images with transparency. Record each element's location, dimensions,
stride, and format so the PSP can load it without PNG or BMP decoding.
Decide the tool language and final formats during technical planning.

## Proposed loading and rendering

1. At launch, read the selected folder and resolve missing entries from the
   default theme. If the selected folder is missing, use the default theme.
   Validate metadata, file sizes, and memory requirements before allocation.
   Fall back to the default element if an override is corrupt or too large.
2. Pack small elements with compatible formats into fixed-size texture
   atlases during desktop conversion. Record each element's page and
   rectangle so the GPU can draw individual parts of a shared texture.
   Keep the page size and count limits in the build configuration. Allow
   full-detail artwork in every region, including currently solid rows.
   Draw the live meter fills over their backgrounds.
3. Budget video memory for display buffers first. Measure which textures
   benefit from placement in the remaining video memory. Keep other prepared
   assets in main memory and release temporary loading buffers. Keep album
   artwork separate so changing tracks never reloads the theme.
4. Give the [libGU renderer](architecture.md#gpu-rendering) prepared style
   values and texture references for GPU drawing and blending. Keep
   file access, decoding, and allocation out of drawing. When a track changes,
   the media loader can prepare artwork while the renderer uses a placeholder.
5. Skip redraws when nothing visible has changed. Keep input and audio
   processing independent of redraws.

### Reuse background VRAM across tabs

Press R to leave Browse for Now Playing. The [renderer](functions/framebuffer.md#select_backgrounds)
keeps the complete Browse frame on the LCD while it replaces the background
artwork in VRAM. The old frame already contains its final pixels. It no
longer needs the texture that supplied its rows.

Use 24 MiB of main RAM and 2 MiB of VRAM as planning budgets. The
desktop packer prepares RGB565 artwork for each tab. Load those files
into main RAM at startup and keep the originals there, including the
active tab. Returning to Browse then needs only a copy from RAM to VRAM.
Two similar headers can differ by a single pixel. Keep both intact.
The solid colors in Classic are a design choice, never a size assumption.

```text
Main RAM at startup                 Shared background space in VRAM
Browse          152 rows  ─┐
Now Playing     317 rows  ─┼── selected tab only ──► 512 × 256 + 512 × 64
Future tabs               ─┘                         256 KiB  +  64 KiB
```

One contiguous 320 KiB reservation holds two power-of-two texture
pages. The [current regions](#backgrounds-by-tab-and-region) fit without
splitting a single image.

| Active tab | First page, 256 rows | Second page, 64 rows |
| --- | --- | --- |
| Browse | Selected 20 + normal 20 + tabs 27 + folder 24 + footer 61 = 152 | Unused |
| Now Playing | Body 219 + footer 22 + progress 10 + volume 5 = 256 | Header 31 + button 30 = 61 |

With 512 stored pixels per row and two bytes per pixel, each stored row
costs 1 KiB. Keeping only the used rows of both layouts in main RAM costs
469 KiB plus descriptors. Tightly packed image data alone is 411.25 KiB.
The two framebuffers still take 544 KiB including icons. This layout
reserves 1,008 KiB including the 16 KiB badge sheet and 128 KiB menu and leaves 1,040 KiB
outside those allocations. The two background pages alone save 192 KiB
compared with the original 512 KiB background page.
Each tab needs to fit the same two pages. Check each future tab
against the shared space and the sum of all tabs against main RAM,
including peak cover decoding and playback needs.

On a switch, the previous frame has already finished using the shared
pages. The first background draw for the incoming tab queues the GE
copies, waits for them on the GE and clears the texture cache before
sampling. The LCD continues to read the last complete frame. A swap
shows the new tab. The two icon margins and the album cover stay in place.

Scrolling, pausing and ticking the clock reuse the resident textures.
Switching tabs does no file access, decoding or allocation for themes.
Changing songs may still require media reads. See the [emulator
test](003-playback-tests.md#checktabs) for the actual sequence.

## Texture pages and coordinates

The [page and region types](../src/lib/graphics/texture.h) are the
in-memory contract used by the renderer. A page holds the pixel address,
width, height, stride and format. The stride counts the pixels from one
row start to the next, including any gap. Many elements
can borrow that page. Each region selects a rectangle in **texels** from
the top left. A screen places the result in **LCD pixels**. At natural
size the selected width and height are also the drawn width and height.
The right and bottom edges are exclusive.

| Element | Stored page and format | Source (u, v) | Width × height | Destination (x, y) |
| --- | --- | --- | --- | --- |
| Header | 512 × 64 RGB565, page B | (0, 0) | 480 × 31 | (0, 0) |
| Browse highlight | 512 × 256 RGB565, page A | (0, 0) | 480 × 20 | (0, 51 + 20 × visible row index) |
| Folder | 32 × 256 RGBA4444, buffer 1 | (0, 200) | 32 × 20 | (4, 51 + 20 × slot) |
| Selected folder | Same symbol sheet | (0, 220) | 32 × 20 | (4, 51 + 20 × slot) |
| Song / selected | 32 × 256 RGBA4444, buffer 0 | (0, 220) / (16, 220) | 16 × 20 | (36, 51 + 20 × slot) |
| MP3 / selected | 32 × 256 RGBA4444, buffer 0 / 1 | (0, 240) | 20 × 10 | (448, 56 + 20 × slot) |
| CPU / selected | 32 × 256 RGBA4444, buffer 0 / 1 | (20, 240) | 12 × 10 | (390 with MONO or 412 otherwise, 56 + 20 × slot) |
| 44.1k / selected | 64 × 128 RGBA4444 | (40, 0 or 10) | 20 × 10 | (426, 56 + 20 × slot) |
| 48k / selected | Same sheet | (0 or 20, 20) | 20 × 10 | (426, 56 + 20 × slot) |
| FLAC, WAV / selected | Same sheet | (0 or 20, 0 or 10) | 20 × 10 | (448, 56 + 20 × slot) |
| OPUS / selected | Same sheet | (0 or 20, 70) | 20 × 10 | (448, 56 + 20 × slot) |
| VORBIS / selected | Same sheet | (0 or 26, 60) | 26 × 10 | (448, 56 + 20 × slot) |
| WMA / selected | Same sheet | (0 or 20, 30) | 20 × 10 | (448, 56 + 20 × slot) |
| AT1 / selected | Same sheet | (40, 20 or 50) | 20 × 10 | (448, 56 + 20 × slot) |
| AT3 / selected | Same sheet | (40, 30 or 40) | 20 × 10 | (448, 56 + 20 × slot) |
| AT3+ / selected | Same sheet | (0 or 20, 50) | 20 × 10 | (448, 56 + 20 × slot) |
| AC3 / selected | Same sheet | (0 or 20, 40) | 20 × 10 | (448, 56 + 20 × slot) |
| FFmpeg / selected | Same sheet | (40 or 52, 70) | 12 × 10 | (412, 56 + 20 × slot) |
| AAC-LC / selected | Same sheet | (0 or 26, 110) | 26 × 10 | (448, 56 + 20 × slot) |
| HE-AAC1 / selected | Same sheet | (0 or 30, 80) | 30 × 10 | (448, 56 + 20 × slot) |
| HE-AAC2 / selected | Same sheet | (0 or 30, 90) | 30 × 10 | (448, 56 + 20 × slot) |
| MONO / selected | Same sheet | (0 or 20, 100) | 20 × 10 | (404, 56 + 20 × slot) |
| Current cover | 256 × 256 RGB565 | (0, 0) | 168 × 168 | (19, 47) |
| SDK glyph with byte code n | 256 × 256 RGBA4444 | (8 × (n % 16), 8 × floor(n / 16)) | 8 × 8 | Line origin plus 7 pixels per preceding byte |
| Cross in Browse | 32 × 256 RGBA4444, buffer 0 | (0, 0) | 32 × 20 | (5, 245) |
| Circle in Now Playing | 32 × 256 RGBA4444, buffer 0 | (0, 20) | 32 × 20 | (7, 251) |
| Play above the title | 32 × 256 RGBA4444, buffer 1 | (0, 0) | 32 × 20 | (202, 40) |
| Headphones | 32 × 256 RGBA4444, buffer 1 | (0, 120) | 32 × 20 | (200, 199) |

The [cover loader](../src/audio/track_info.c)
keeps the cover page separate so changing songs cannot invalidate theme
elements. [Now Playing](../src/screens/now_playing.c) positions the crop.
The [font atlas](functions/framebuffer.md#prepare_font) keeps the SDK
letters in the upper left 128 × 128 square. A line draws as one batch.

### Japanese song titles

[Japanese music labels](japanese.md) share the theme's text colors.
The drawings and character lookup travel together in
`language/fonts/shinonome14.bin`. Changing a theme keeps the loaded font.
Full-width drawings take two small steps. A 245-pixel Now Playing line
fits seventeen Japanese characters and one Latin letter. Inside the
20-pixel song rows, a 14-pixel character has three clear pixels above
and below. The [shared atlas](japanese.md#music_region) has three
quadrants for these characters. The player expands only the drawings
needed for display and waits for the GPU before reusing a full page.
The original filenames are still used to open songs.

### Future button and playback icons

Use stable element names for PSP controls (Cross, Circle, Square, Triangle,
L, R, START and SELECT) and playback states or actions (play, pause, stop,
previous and next). Define each element's **logical width and height** in
the theme authoring guide before creating its assets. Keep screen anchors,
spacing and alignment in the application. A theme override must match its
slot size. The desktop packer can move an image between compatible pages
without changing any screen coordinates.

Record each element's page ID, u, v, width and height. Store format, stride
and height once per page. Resolve IDs to page pointers at startup. Never
serialize C pointers. Validate page limits, file sizes and every crop before
publishing the theme. Batch adjacent elements from the same page where
layer order permits. Do not allocate blank icon pages before the icons exist.

For example, the two notes share one 32 × 20 area. Moving the cursor
changes the source column between 0 and 16. Both drawings land in
LCD columns 36 through 51 on their respective rows.

## Tradeoffs to measure

| Approach | Benefit | Cost to check |
| --- | --- | --- |
| Draw simple elements from style values | Small amount of theme data and easy resizing | Drawing time during scrolling |
| Reuse small, prepared images for icons and detailed effects | Avoids recreating detailed artwork on each draw | Texture memory and loading time |
| Store complete screen backgrounds | Allows intricate static designs | Startup time and memory per screen |

A tightly packed 480 × 272 background at 16 bits per pixel takes 255 KiB.
A 1 × 24 gradient strip at the same depth takes 48 bytes before padding.
The strip can reproduce a horizontal selection bar with a vertical gradient.
It cannot replace a detailed illustration.

## Acceptance checks

- Convert a source folder containing only `icons/play.png`. Repeat with a
  BMP. Verify that each output works without any source files on the PSP.
- Select the installed theme in Settings. Check that the current appearance
  stays unchanged and only the play icon changes after restarting YAPMP.
- Verify that invalid source images produce actionable conversion errors.
  Test a truncated installed texture and a missing theme folder separately.
  Verify that the corresponding defaults appear and playback remains usable.
- Trace filesystem calls while switching tabs, scrolling, and updating
  playback progress. Expect zero calls from rendering and zero theme reads
  while navigating playback screens. Track media and directory reads separately.

## Hardware evaluation

Compare the same list and Now Playing screen on a physical PSP with the
same MP3, artwork, brightness, and clock settings. Measure peak memory,
load time, tab switching, and frame times while scrolling. Check for audio
interruptions and count redraws during unattended playback. Compare battery
drain over repeated equal-length playback runs before claiming a battery
benefit.

### [`theme_cache_select`](../src/lib/graphics/theme_cache.c#L361)

Follow a missing icons/song.png. At launch the main thread temporarily selects the requested directory so the existing picture checker can look inside it. The checker records the missing path. Returning to Classic before the first upload keeps the white Classic background paired with its dark text. The saved choice survives the repair.

<details>
<summary>Read the full function</summary>

```c
void theme_cache_select(void) {
    const char *requested = getActiveThemeName();
    /* A normal Classic launch has no more files to check here. */
    if (strcmp(requested, DEFAULT_ACTIVE_THEME)) select_design(requested, unavailable);
    settings_list_themes(design);
}
```

</details>

### [`checkDarkMode`](../tests/ppsspp-navigation.mjs#L2795)

The first run fills a new cache. Before the Spanish restart the shell gives each key an old date. A rewritten key would have a modern date even if the picture bytes happened to match. Compare both the dates and every packed page, then check the visible tabs and song menu. The last run hides one required icon and expects Classic.

<details>
<summary>Read the full function</summary>

```js
async function checkDarkMode() {
    const root = process.argv[2] + '/';
    const mode = designRun[2];
    const cache = root + 'cache/themes/' + activeTheme + '/';
    const pages = readdirSync(theme).filter(name => /\.(rgb565|rgba4444|rgba8888)$/.test(name));
    assert.equal(pages.length, 8);
    for (let i = 0; i < 250 && !existsSync(cache + 'colors.rgba8888.key'); ++i) await delay(50);
    for (const page of pages) {
        assert.deepEqual(readFileSync(cache + page), readFileSync(theme + page), page);
        if (mode === 'es') assert.ok(statSync(cache + page + '.key').mtimeMs < Date.UTC(2002, 0));
    }
    await delay(350);
    // Check all visible pixels too. Correct hidden icon rows alone
    // cannot tell us whether white text appeared on the wrong background.
    // Both cherry designs share the same layout but have different
    // pixels. A missing note must restore the very same Classic frame.
    const references = {
        dark_mode: {
            enPlayer: '091457ff27eb9fcab6dc1143ec716d0511f9a8c12a37ba49dba12cf5450e99ba',
            enPlaylist: '4881e9c18e46e0042e49823ad9c2380e5c303d188d6ca30cda5727d2b76d338d',
            enBrowse: '7cbd0ddec2782c1df73223e05e474203f58bdd780b2f2ce754271288eb202e95',
            enMenu: '7aa1270257b7db7059e85c9fdaa44d237b71e6c1f4f44e21511b747fab5556a4',
            enSettings: '43f1ccafde977628fdf6f56eea42ab313b54aae15d526e508a6cfd991879b942',
            esPlayer: '1ab1db4dddbe6918d5afd22b830d34bc75376272633b6f30ee845267aa0d8f59',
            esPlaylist: '7562d8843ff1ddb29d5a8793a2c68dd34dd3c9e5c17ef3ec32c4d2a743b9773e',
            esBrowse: 'dcd3fe89e3ef2d05e683781738bec5002963979c04c7f73715894150143b710f',
            esMenu: '0aa8773f6b0f18c5acd8e128c4c600229bf84f1c8fc945acbf4885c8ae141720',
            esSettings: '360d5d07633009ee8226135aeb1ad9a8e12628db70c770867e6c6931483e135d',
        },
        schwarzwalder: {
            enPlayer: '5aa99236bdad42fcf385cc8428d487416045ebc25aa95a7c8ddda30b7754e69b',
            enPlaylist: 'a5d69fcec64d121763e1cc7b6c858622992c7f03a1ebb25d44bf713687d03461',
            enBrowse: 'aa5a439e5f7fd94f05da9d9ccfd1529f21212702550b3a11b4226f9063540c4d',
            enMenu: '131631bd6274449bb03ae38124aced57015a4448b8b8db364dc42f1da2e9b6c8',
            enSettings: '602710bbd8af5007883735d7fd2ca39774cf132c3c1b96247e16065a3752fe4f',
            esPlayer: 'dfcb3f7c6c17293dea362ed1cf0cb52399dd93c53247cb43771f5f854e322c7d',
            esPlaylist: '21f280b92c6cea035a9736a1822555aef3c79385a0348c64ca6ef003f513b34a',
            esBrowse: '3ed4cbf34ca770508ae330bdbe2d6b55946e7d7f922bce43327706e04b63c4a8',
            esMenu: '95458aa0e5703bbf1c447535033b222e637f4cb0c0eaa739f2bff63e10dbd30a',
            esSettings: '9a5234f7220bfc7fe0c2c45fbd49ce879185929572c4df4702855c44f9e5b245',
        },
        schwarzwalder_black: {
            enPlayer: '3d3824355097b8cfa04329642dc3415fbbc614f8888599af261aaea700963265',
            enPlaylist: '2d45e76c8381d80238a33a4f3f13c62b0cdcefe6838682e3865d3b169b32186a',
            enBrowse: '941ff0a0b0ef736700d6e644480cf3e71dd2c0fa7c51bc26b363ffbb55c9401d',
            enMenu: '7d1687b0535a3796320eff65e695e1c1f686710176f742f6a8d8412f784a6fbb',
            enSettings: '5e1aee9943c2cc2e792e7f9c9d6bde4ed70df7dc97c42a8e06ecc83d4c66fd12',
            esPlayer: 'd6dfe9d1aa12e2ff9d72ee46ea0d447216e2a786d26d552bc296ab9d27617d14',
            esPlaylist: '7f1d06c317c70f4fc9616254233e5eceb0628b2af554fa85451f20ac2c443a8e',
            esBrowse: '303415557fa3043c11cdd0b817dcafde9b9cb8db7fdeb1d19c42c58ddff372b8',
            esMenu: '5ac99a8ebc8bc7c9c37e25ab3f507b12f17952dd2f0beed055743e01cc1ca2a6',
            esSettings: '897ca6353b3dfe5ba9d8fce8b6ecc0eea5b64ada68588f4793726a81558f47cd',
        },
    };
    const frames = mode === 'fallback' ? {
        fallbackPlayer: '19586545d981fa23039fccebf30cc52bc85d6885b57b172df7083f055bf5219d',
    } : references[requestedTheme];
    await capture(mode + 'Player', frames[mode + 'Player']);
    if (mode !== 'fallback') {
        assert.ok(!existsSync(root + 'cache/themes/classic/'));
        await press('rtrigger');
        await capture(mode + 'Playlist', frames[mode + 'Playlist']);
        await press('rtrigger');
        await capture(mode + 'Browse', frames[mode + 'Browse']);
        await press('start');
        await capture(mode + 'Menu', frames[mode + 'Menu']);
        await press('circle');
        await press('rtrigger');
        await capture(mode + 'Settings', frames[mode + 'Settings']);
    }
    assert.equal(readFileSync(root + 'store/settings.ini', 'utf8'), '[theme]\nactive=' + requestedTheme + '\n');
    console.log('PASS', requestedTheme, mode);
}
```

</details>

### [`framebuffer_strip`](../src/lib/graphics/framebuffer.c#L1110)

Imagine a listener at volume 15. The caller requests 30 columns from a 60-column drawing, so the graphics chip reveals just the left half. The next frame still knows the original width. A missing player sheet returns zero before any draw and the caller uses an ordinary solid bar.

<details>
<summary>Read the full function</summary>

```c
int framebuffer_strip(ThemeBackground background, int x, int y, int offset, int width) {
	/* Validate the identifier before looking up the artwork. A negative
	 * width also fails the unsigned comparison instead of wrapping around. */
	if ((unsigned)background >= BACKGROUND_COUNT || (unsigned)width > PSP_SCREEN_WIDTH) return 0;
	/* A stopped song or volume zero leaves its entire empty track visible. */
	if (!width) return 1;
	TextureRegion tile = backgrounds[background].region;
	/* A first pixel outside this tile could read the neighboring control. */
	if ((unsigned)offset >= tile.width) return 0;
	/* Spinner frames and menu panels share a permanent page, even when
	 * the user switches from the music list to the player underneath. */
	if (backgrounds[background].owner == &tab_MENU) {
		/* Without the permanent page, leave a plain menu or text-only notice. */
		if (!menu_page.pixels) return 0;
		tile.page = &menu_page;
	} else if (!select_backgrounds(backgrounds[background].owner)) {
		/* A missing tab cannot safely reuse the previous tab's pixels. */
		return 0;
	}
	/* The empty screen takes fifteen 32-pixel tiles. A 70-pixel divider
	 * takes two whole tiles and six pixels. Each draw consumes at least
	 * one column, so the last shortened copy ends precisely at the label gap. */
	while (width > 0) {
		TextureRegion part = tile; /* Change only this copy of the coordinates. */
		int available = tile.width - offset;
		part.u += offset;
		part.width = width < available ? width : available;
		framebuffer_draw_region(x, y, &part);
		x += part.width;
		width -= part.width;
		offset = 0; /* Only the first copy can begin partway through a tile. */
	}
	return 1; /* The caller can now draw text over the completed background. */
}
```

</details>

### [`settings_list_themes`](../src/state/settings.c#L319)

Imagine the card returns Schwarzwalder before Dark Mode. Slide the longer name down one row when Dark Mode arrives. Classic stays at zero and the code finds the current row by name after sorting.

<details>
<summary>Read the full function</summary>

```c
void settings_list_themes(const char *current) {
    settings_theme_count = 1; /* Row zero already holds Classic. */
    /* Keep an active custom folder visible even if enumeration fails. */
    if (strcmp(current, DEFAULT_ACTIVE_THEME))
        strcpy(settings_themes[settings_theme_count++], current);
    int dir = sceIoDopen("themes");
    /* A failed listing still leaves the active design and Classic. */
    if (dir >= 0) {
        /* Read one directory entry per turn until EOF or the name budget. */
        while (settings_theme_count < SETTINGS_THEME_LIMIT) {
            SceIoDirent item = {0};
            /* An error or EOF leaves no further name to inspect. */
            if (sceIoDread(dir, &item) <= 0) break;
            item.d_name[sizeof(item.d_name) - 1] = 0;
            const char *name = item.d_name; /* Valid until the end of this iteration. */
            /* Ignore loose files, unsafe names, retired aliases and the
             * two folders already inserted. Never shorten a long name. */
            if ((!FIO_S_ISDIR(item.d_stat.st_mode) && !FIO_SO_ISDIR(item.d_stat.st_attr)) ||
                strlen(name) >= SETTINGS_ACTIVE_THEME_MAX || !isSafeThemeName(name) ||
                !strcasecmp(name, "default") || !strcasecmp(name, "temporal") ||
                !strcasecmp(name, DEFAULT_ACTIVE_THEME) || !strcasecmp(name, current)) continue;
            int row = settings_theme_count++;
            /* Slide larger names down one slot until this one fits.
             * Stop at one to leave the required Classic row first. */
            while (row > 1 && strcasecmp(name, settings_themes[row - 1]) < 0) {
                strcpy(settings_themes[row], settings_themes[row - 1]);
                --row;
            }
            strcpy(settings_themes[row], name);
        }
        sceIoDclose(dir);
    }
    settings_theme = 0;
    /* Sorting can move the selected name. Find its final row before
     * recording what counts as an unchanged selection at shutdown. */
    while (settings_theme + 1 < settings_theme_count &&
           strcmp(current, settings_themes[settings_theme])) ++settings_theme;
    original_theme = settings_theme;
}
```

</details>

### [`settings_save_theme`](../src/state/settings.c#L367)

After switching from Classic to Black, SELECT stores the folder name. Returning to Classic before SELECT instead leaves the original file alone. Reordering the folders does not change a name.

<details>
<summary>Read the full function</summary>

```c
int settings_save_theme(void) {
    /* Keep even a missing theme's saved preference on an unchanged run. */
    if (settings_theme == original_theme) return 1;
    sceIoMkdir("store", 0777);
    FILE *file = fopen(DEFAULT_SETTINGS_PATH, "w");
    /* A read-only Memory Stick must still let the player exit. */
    if (!file) return 0;
    int written = fprintf(file, "[theme]\nactive=%s\n", settings_themes[settings_theme]);
    /* Check close too, since buffered writes can fail at the last step. */
    if (fclose(file) || written < 0) return 0;
    original_theme = settings_theme;
    return 1; /* A second call now leaves the file alone. */
}
```

</details>

### [`select_design`](../src/lib/graphics/theme_cache.c#L321)

Follow a missing note. The checker borrows the requested folder for the PNG walk, records the missing path and restores the previous directory. Startup has Classic as its previous design. A live change might have Dark Mode instead.

<details>
<summary>Read the full function</summary>

```c
static int select_design(const char *requested, char failed[96]) {
    const char *previous = design; /* Reuse this pointer on any failure. */
    const char *bad = settings_check(requested);
    /* Invalid colors could hide text even with all pictures present. */
    if (bad) {
        strcpy(failed, bad);
        return 0; /* No change to the directory used for reads. */
    }
    design = requested;
    /* Missing selected artwork can still use its ordinary counterpart. */
    if (!theme_sources_present(failed)) {
        design = previous;
        return 0; /* The check already recorded the file to repair. */
    }
    failed[0] = 0; /* A successful scan leaves the last path in the buffer. */
    /* Each row describes one native file. Check all eight, including
     * the 14 × 4 = 56 byte palette used before conversion. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        char path[72]; /* Same bounded folder and filenames as theme_cache_load. */
        snprintf(path, sizeof(path), "themes/%s/%s", design, pages[i].file);
        struct stat info;
        /* An interrupted install may have left just part of a sheet.
         * Check the length without reading the whole file twice. */
        if (stat(path, &info) || !S_ISREG(info.st_mode) ||
            info.st_size != pages[i].stride * pages[i].rows * 2) {
            strcpy(failed, path);
            design = previous;
            return 0; /* Retain both the old text and the old menu. */
        }
    }
    return 1; /* The caller can now read the eight files. */
}
```

</details>

### [`theme_cache_stage`](../src/lib/graphics/theme_cache.c#L379)

A short final palette must not leave new red keys next to old blue tabs. Allocate each sheet separately, keep old fingerprints until the eighth succeeds, and give all eight to main in a single reply.

<details>
<summary>Read the full function</summary>

```c
int theme_cache_stage(const char *name, unsigned char *set[THEME_COUNT]) {
    char failed[96]; /* A failed live choice leaves startup warnings alone. */
    const char *previous = design;
    /* Missing sources or short installed files refuse the entire switch. */
    if (!select_design(name, failed)) return 0;
    unsigned int saved[THEME_COUNT]; /* One source fingerprint per old page. */
    memcpy(saved, loaded, sizeof(saved));
    memset(loaded, 0, sizeof(loaded)); /* A cold page will need a later source check. */
    /* Read each page once into its own aligned allocation. The file
     * worker is the sole owner until the last writeback completes. */
    for (int i = 0; i < THEME_COUNT; ++i) {
        size_t bytes = pages[i].stride * pages[i].rows * 2;
        set[i] = memalign(64, bytes);
        /* Classic normally falls back through the startup renderer.
         * This time the worker must load its shipped file itself. */
        int ok = set[i] && theme_cache_load(pages[i].layout_path, set[i], bytes);
        /* No other design may borrow Classic pixels during a switch. */
        if (!ok && set[i] && !strcmp(name, DEFAULT_ACTIVE_THEME))
            ok = read_exact(pages[i].layout_path, set[i], bytes);
        /* Any allocation failure or interrupted read rolls back all
         * page identities before the next file job can begin. */
        if (!ok) {
            /* Include the current partial buffer. free(NULL) is safe. */
            for (int j = 0; j <= i; ++j) free(set[j]);
            design = previous;
            memcpy(loaded, saved, sizeof(saved));
            return 0; /* Main must ignore every slot on failure. */
        }
        sceKernelDcacheWritebackRange(set[i], bytes);
    }
    unavailable[0] = 0; /* A new complete folder supersedes an earlier fallback. */
    return 1; /* Main now has everything it needs for the next frame. */
}
```

</details>

### [`file_worker_theme`](../src/files/file_worker.c#L887)

The selection is one integer until the worker accepts it. A second confirmation cannot replace that number during a read. Song requests get the next turn before the switch.

<details>
<summary>Read the full function</summary>

```c
int file_worker_theme(int row) {
    /* Refuse a missing worker, duplicate or out-of-range request before
     * the input can claim a row that will never receive a reply. */
    if (thread < 0 || requested_design >= 0 || cache_status == CACHE_BUSY ||
        row < 0 || row >= settings_theme_count) return 0;
    requested_design = row;
    return 1; /* The next idle poll can dispatch this request. */
}
```

</details>

### [`row_count`](../src/screens/settings_screen.c#L129)

With just Classic installed, the root ends at Force rebuild cache. A second folder adds a real choice. Both the cursor and the painter use the same count so neither can reach a blank row.

<details>
<summary>Read the full function</summary>

```c
static int row_count(void) {
    /* Each installed folder gets one row, even beyond the first screen. */
    if (menu == DESIGN_MENU) return settings_theme_count;
    /* Hide a picker which could only select the current design. */
    if (menu == ROOT && settings_theme_count == 1) return CATEGORY_COUNT - 1;
    return counts[menu]; /* All remaining menus have fixed lengths. */
}
```

</details>

### [`theme_label`](../src/screens/settings_screen.c#L147)

Try tracing `PSP_blue`. The first three capitals pass through unchanged.
The underscore writes a space and sets `first` to one. That makes the next
letter an uppercase B. The caller draws **PSP Blue** before reusing the
same 32 bytes for the next row. Saving still uses `PSP_blue`. A failed
load leaves the summary on the original folder because only a successful
switch changes the active index.

<details>
<summary>Read the full function</summary>

```c
static void theme_label(int row, char label[SETTINGS_ACTIVE_THEME_MAX]) {
    const char *name = settings_themes[row]; /* Borrow the original spelling. */
    int first = 1; /* The first letter and each letter after a space start words. */
    int i = 0;
    /* Walk one byte per pass until the folder's final zero. Startup
     * accepts at most 31 characters, leaving slot 31 for that zero. */
    while (name[i]) {
        char letter = name[i];
        /* Each underscore makes one space, even between two numbers. */
        if (letter == '_') letter = ' ';
        /* Capitalize only a lowercase initial. In PSP_blue this keeps
         * PSP intact and turns b into B using its distance from a. */
        if (first && letter >= 'a' && letter <= 'z') letter = 'A' + (letter - 'a');
        label[i] = letter;
        first = letter == ' '; /* The next byte begins a word after a space. */
        ++i;
    }
    label[i] = '\0'; /* Stop drawing here even if the previous row was longer. */
}
```

</details>

### [`settings_screen_theme_done`](../src/screens/settings_screen.c#L174)

The footer can say Setting changed only after the new design reaches the screen. If the reader failed, keep Current beside the old name and invite a retry.

<details>
<summary>Read the full function</summary>

```c
void settings_screen_theme_done(int success) {
    switching = 0;
    /* The listener may have left the picker while the card was busy. */
    if (menu != DESIGN_MENU || app_state.active_screen != SETTINGS) return;
    switch_failed = !success;
    changed = success;
}
```

</details>

### [`checkThemePicker`](../tests/ppsspp-navigation.mjs#L2876)

Start a long tone, cancel a preview, switch during playback and hide a song icon to force a failed switch. Check that both icon margins change together, then compare the saved folder and the Spanish restart.

<details>
<summary>Read the full function</summary>

```js
async function checkThemePicker() {
    const root = process.argv[2] + '/';
    const ini = root + 'store/settings.ini';
    const reload = process.argv[3] === 'library-picker-reload';
    // Compare the visible marker and notification as well as the GPU
    // pages. A failed switch must leave Current on Dark Mode.
    const screens = {
        'themeRoot': '1002181c38ed50aec5f4f955e2435da120e3c7aff9fb061e4f52dfe95af08165',
        'classicCurrent': 'a39c49d1cbbe6b05273634202be3ba09715dede9dcbb6a8bd3da859f27eb7c54',
        'live-dark_mode': '88ffbba2824b0822c6925995fec5292b92b3bebf4b675b9d181a3622a0011512',
        'themeFailure': '09459f788081ffc34f9f00f35706d9396f4ff60d3b04879703127ebe285a632b',
        'live-schwarzwalder': '15450880010f80acd3bbd816e5d721b4abcd9a48bfaa15d54953de51ee3a02b4',
        'live-schwarzwalder_black': '92f7f8791c765db34ba631d05dc9c578b2891a7b8a1e799905565c26282f7376',
        'themeApplied': 'd9aa83e8fe13730759b0adf0664e20bf1f0e15060110a01c05e8b5305ad3cdb3',
        'spanishRoot': '1ba82d95154deba04e6906442271890c36cfa4b0f30cfb8d166a3ae8c0e71430',
        // Tema and Actual are Spanish. Classic and Dark Mode still
        // come from the same folder names used by the English picker.
        'spanishCurrent': 'a4c5d71410d9c35fccd8be608fca3a191295112959e09c5a81f7ec75d3af70fd',
    };
    const cache = root + 'cache/themes/' + activeTheme + '/colors.rgba8888.key';
    for (let i = 0; i < 300 && !existsSync(cache); ++i) await delay(50);
    assert.ok(existsSync(cache));
    await delay(400);
    if (!reload) await press('cross');
    await press('ltrigger');
    for (let row = 0; row < 6; ++row) await press('down', true);
    const rootView = reload ? 'spanishRoot' : 'themeRoot';
    const settings = await capture(rootView, screens[rootView]);
    await press('right');
    if (reload) {
        await capture('spanishCurrent', screens.spanishCurrent);
        assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=schwarzwalder_black\n');
        console.log('PASS theme reload in Spanish');
        return;
    }
    await press('down');
    await press('circle');
    await capture('themeCancel', settings);
    await press('cross');
    await capture('classicCurrent', screens.classicCurrent);
    // Confirm one name at a time. A missing normal icon in the next
    // folder must never overwrite either of the current button sheets.
    const song = root + 'themes/schwarzwalder/icons/song.png';
    const original = readFileSync(song);
    for (const folder of ['dark_mode', 'schwarzwalder', 'schwarzwalder_black']) {
        await press('down');
        if (folder === 'schwarzwalder') {
            unlinkSync(song);
            await press('cross');
            await delay(350);
            await capture('themeFailure', screens.themeFailure);
            writeFileSync(song, original);
        }
        const before = outputs().length;
        assert.ok(before > 0);
        await press('cross');
        const dir = root + 'themes/' + folder + '/';
        const key = root + 'cache/themes/' + folder + '/colors.rgba8888.key';
        for (let i = 0; i < 300 && !existsSync(key); ++i) await delay(50);
        assert.ok(existsSync(key), folder);
        await delay(300);
        sheets[0] = readFileSync(dir + 'buttons.rgba4444');
        sheets[1] = readFileSync(dir + 'symbols.rgba4444');
        await capture('live-' + folder, screens['live-' + folder]);
        for (let page = 0; page < 2; ++page) {
            const reply = await request('memory.read', {address: 0x04000000 + page * size, size});
            const bytes = Buffer.from(reply.base64, 'base64');
            for (let y = 0; y < 256; ++y) {
                const offset = 1024 * y + 960;
                assert.ok(bytes.subarray(offset, offset + 64).equals(sheets[page].subarray(y * 64, y * 64 + 64)));
            }
        }
        assert.ok(outputs().length > before, folder);
        assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=classic\n');
    }
    await press('left');
    await capture('themeApplied', screens.themeApplied);
    await exitFromMenu();
    for (let i = 0; i < 100 && !log().includes('sceKernelExitGame('); ++i) await delay(50);
    assert.match(log(), /sceKernelExitGame\(/);
    assert.equal(readFileSync(ini, 'utf8'), '[theme]\nactive=schwarzwalder_black\n');
    console.log('PASS live picker, cancellation, failed switch, audio and save');
}
```

</details>
