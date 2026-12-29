# Theme design

## Classic theme definition

The first authoring format keeps the layout fixed. Artists can edit
[images and colors](../src/themes/classic/README.md). YAPMP owns the
positions, canvas sizes, labels, button meanings and tab order. The
`.def` maps belong to the player. A new design needs no changes to C.
The current build installs one design in the Classic directory.

## Current visual baseline

The [first release design](first-release.md#themes) calls for a light
iPod Classic-inspired theme across screens. The current Now Playing screen
uses the same navigation bar as Browse, blue controls and a side-by-side cover layout.
Every launch opens Now Playing. With no saved song, the empty panel says
**No song selected**. Playlist and Settings reuse Browse rows and its highlighted background. [Classic](../src/themes/classic/)
is the only theme in the source tree. Its editable icons, backgrounds, maps and
edge setting supply both Browse and Now Playing. The build needs no
Home backgrounds. Review all four tabs together when changing the theme.

The [settings reader](functions/settings.md#initsettingsstate) still
accepts `active=default` from older installations. The current
[theme loader](functions/framebuffer.md#load_theme) opens Classic directly.
Removing the prototype folders leaves existing settings untouched.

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
[the same coordinates](../src/themes/classic/backgrounds.def). Every
source rectangle begins at column zero. Each row takes 1,024 bytes,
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
                                       31..60     button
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
the > glyph and the moving meter fills. All icons use their own artwork.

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
3. Copy all eight files from `release/themes/classic/` to the same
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
style once for all 37 drawings. Run `./scripts/prepare-theme-assets.sh` and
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
all three styles. Only the desktop packer reads this INI.

### Where the images live

The LCD uses columns 0 through 479. Each RGB565 framebuffer row has
another 32 pixels, from 480 through 511. Both margins together occupy
34 KiB of the 544 KiB already reserved for the screen buffers.
The GE can use 256 of the 272 rows as a power-of-two texture, giving
two 32 × 256 RGBA4444 pages. The last 16 rows in each margin stay
black. Those spare rows account for 2 KiB inside the buffers.

Each row has 960 visible bytes and 64 hidden bytes. The
[desktop converter](functions/asset-tools.md#texture) stores four bits
per channel so the icon still has opacity. The GE mixes the key into
the background and stores just the resulting red, green and blue.
See the [byte map and comparison](functions/framebuffer.md#moving-classic-to-16-bits).

### One file per VRAM page

Run `./scripts/prepare-theme-assets.sh` after editing. A normal build also
runs this step. In [the source folder](../src/themes/classic/) you will
see PNGs and the settings and maps. The installable files are under
`release/themes/classic/`. PSPLink uses `tmp/themes/classic/`.

| File | Permanent C descriptor | First byte relative to VRAM | File size |
| --- | --- | ---: | ---: |
| `buttons.rgba4444` | `icon_pages[0]` | `0x0003c0` | 16 KiB |
| `symbols.rgba4444` | `icon_pages[1]` | `0x0443c0` | 16 KiB |
| `formats.rgba4444` | `icon_pages[2]` | `0x0d8000` | 16 KiB |
| `browse_a.rgb565` | `background_pages[0]` | `0x088000` | 152 KiB |
| `now_playing_a.rgb565` | `background_pages[0]` | `0x088000` | 256 KiB |
| `now_playing_b.rgb565` | `background_pages[1]` | `0x0c8000` | 61 KiB |
| `menu_a.rgb565` | `menu_page` | `0x0dc000` | 128 KiB |
| `colors.rgba8888` | `theme_colors` | Main RAM | 40 bytes |

[Startup](functions/framebuffer.md#load_theme) transfers two sheets into the screen
margins and a third into its own permanent page. In the margins, each icon row occupies 64 bytes in the
file. In VRAM the next row begins 1,024 bytes later. Background files
already contain the required row padding. Each tab has one file per page
it uses. Browse and Now Playing take turns using page A.

The renderer retains 469 KiB of background rows and the 40-byte palette
in RAM until exit. Each tab needs its complete set before it can use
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
The GPU dims the previous screen and draws a small shadow. Their black
overlays currently use fixed alpha values of 128 and 80 out of 255.
The menu strips, text and icons are editable. The GPU places the
strips at x = 76 through 403 and draws the labels and buttons on top.

Startup uploads one 512 × 128 RGB565 sheet. Each row stores 328 drawn
pixels and 184 padding pixels. At two bytes per pixel the sheet takes
128 KiB, from offset `0x0dc000` up to but excluding `0x0fc000`.
The upload buffer is then released. Opening START needs no file reads or
tab swaps. If the sheet fails to load, the menu uses solid fills.

PPSSPP and PSPLink both displayed a test skin with distinct colors for
all five strips. The player for listening uses the original Classic colors.

## Requirements

The authoring and installation goals below extend beyond the current
Classic build. Choosing another installed theme in Settings is still
planned. Today, edit the Classic sources and rebuild the assets.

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
The installed folder contains only runtime metadata and prepared textures.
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
| SDK glyph with byte code n | 128 × 128 RGBA4444 | (8 × (n % 16), 8 × floor(n / 16)) | 8 × 8 | Line origin plus 7 pixels per preceding byte |
| Cross in Browse | 32 × 256 RGBA4444, buffer 0 | (0, 0) | 32 × 20 | (5, 245) |
| Circle in Now Playing | 32 × 256 RGBA4444, buffer 0 | (0, 20) | 32 × 20 | (7, 251) |
| Play above the title | 32 × 256 RGBA4444, buffer 1 | (0, 0) | 32 × 20 | (202, 40) |
| Headphones | 32 × 256 RGBA4444, buffer 1 | (0, 120) | 32 × 20 | (200, 199) |

The [cover loader](../src/audio/track_info.c)
keeps the cover page separate so changing songs cannot invalidate theme
elements. [Now Playing](../src/screens/now_playing.c) positions the crop.
The [font atlas](functions/framebuffer.md#prepare_font) is the first shared
page. It packs 256 glyphs into 32 KiB. A line draws as one batch.

### Japanese song titles

The user reported unreadable Japanese titles on their PSP. This proposal
targets song information and filenames. Translating menus is separate.

1. Keep the Unicode text through [tag decoding](003-now-playing.md#decode_label).
   Today the reader turns unsupported characters into question marks.
   Preserve UTF-8 in display labels and keep original filesystem bytes
   for opening files. Confirm the encoding of actual filenames separately.
2. Measure labels in pixels. A 35-byte cutoff can split a Japanese character.
   A 250-pixel line can fit fifteen 16-pixel glyphs. Keep the existing small
   font for controls. Start with Now Playing, then handle the Browse list.
3. Prepare a fixed-size bitmap font on the desktop. Load compact patterns
   into RAM once, then expand only the characters needed for the screen
   into a shared texture before drawing. Keep each picture stable until
   the GPU finishes. No font file access while rendering.

An illustrative budget for 7,000 characters at 16 × 16 and one bit per
pixel is 224,000 bytes. A sorted list of 7,000 two-byte codes adds 14,000
bytes for characters in the basic multilingual plane. A 256 × 256 RGBA4444
atlas holds 256 expanded glyphs in 131,072 bytes. Together that is about
360 KiB of additional main RAM before bookkeeping. The estimate excludes
the existing 32 KiB font. Font coverage, readability on the LCD and the
cost of preparing new characters still need verification. Reserve a
fallback symbol for missing characters.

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
