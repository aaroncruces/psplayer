# Design a Classic theme

Start with a song in Browse. The number, note, name, CPU alert, rate and format badges each
have their own space. You can change the artwork and colors while keeping
the rows aligned on the 480 × 272 LCD.

## Try one change

1. Draw a white pair of notes on a **16 × 20 transparent canvas** and
   save it as [icons/song_selected.png](icons/song_selected.png).
   Leave [icons/song.png](icons/song.png) alone.
2. From the project root, run `./scripts/prepare-theme-assets.sh`.
   A regular build also prepares the images. If a file is the wrong size,
   correct the named image and run the command again.
3. Install the whole folder from `release/themes/classic/` together with
   the matching player. The PSPLink build uses `tmp/themes/classic/`.
   Restart the player and move the highlight down one song. Only the
   highlighted row uses your new drawing.

## Edit the installed theme

Keep the installed `theme.ini`, PNG folders and eight packed fallback files.
On the next launch the PSP checks each sheet and rebuilds just the changed
ones. It writes to `cache/themes/classic/` beside the application. To refresh
everything during playback, choose [Settings → Force rebuild cache](../../../specs/cache-rebuild.md).
Use PNG for on-device edits. The desktop build can also convert BMP icons.

## Change the START key and ATRAC3 badges

The physical key beside Menu comes from `icons/start.png`. To change
its shape, keep the transparent canvas 32 × 20 pixels. Up and Down
fit side by side after removing eight transparent columns on each edge.
When adapting an older theme, crop those arrows to 16 × 20 and keep the
drawing centered. No additional video memory is reserved.

```text
Button sheet A       x 0…15      x 16…31
y 120…139            Up          Down
y 140…159            START (full width)

Menu page            x 460…487   normal y    selected y
backgrounds/at3_lp4                0…5          6…11
backgrounds/at3_105               12…17        18…23
backgrounds/at3_lp2               24…29        30…35
```

Each badge uses two 28 × 6 images. For example, edit `at3_lp4.png`
and `at3_lp4_selected.png` separately. The latter appears over the
highlight. All four supplied themes have their own source files.

## Change the START menu

Edit the [five menu strips](../../../specs/theme-design.md#context-menu-backgrounds)
in `backgrounds/`. The header and footer are 328 × 28 pixels each. Detail,
normal and selected rows are 328 × 24. Try replacing `menu_selected.png` alone.
After rebuilding, move through a destination list. Only the highlighted
row should use the new image.

## How the FFmpeg symbol fits

Use the path in Måns Rullgård’s [2007 FFmpeg logo](https://commons.wikimedia.org/wiki/File:FFmpeg-Logo.svg).
Each step of 20 source units becomes three LCD pixels. The first turn
at (20, 0) lands at (4, 0) because the drawing starts one pixel in.
Leave columns 0 and 11 transparent. Join these points in order with
a one-pixel line in green (`#008700`) or white for the highlighted row.

```text
(1,0) → (4,0) → (1,3) → (1,6) → (7,0) → (10,0)
                                          ↙
(1,9) → (4,9) → (10,3) → (10,6) → (7,9) → (10,9)
```

## What you can replace

| Asset | Canvas in pixels | How to use it |
| --- | --- | --- |
| [icons/loop.png](icons/loop.png) | 12 × 10 | Repeat playlist on Now Playing and its shortcut |
| [icons/loop_one.png](icons/loop_one.png) | 12 × 10 | Repeat song in the same two locations |
| `icons/song` and `song_selected` | 16 × 20 | Notes between the number and song name |
| `icons/mp3` and `mp3_selected` | 20 × 10 | Include the letters in the image |
| `icons/folder` and `folder_selected` | 32 × 20 | Folder at the left of a directory row |
| `icons/flac`, `wav`, `rate_44100`, `rate_48000` and their `_selected` images | 20 × 10 | Format and rate with lettering |
| `icons/ffmpeg` and `ffmpeg_selected` | 12 × 10 | FFmpeg decoder symbol beside the CPU chip. Classic uses a single zigzag in green on white and white on blue. |
| `icons/ac3` and `ac3_selected` | 20 × 10 | Dolby Digital files. Keep the letters separate from the decoder symbol. |
| `icons/aac` and `aac_selected` | 26 × 10 | Draw AAC-LC on row 110. Older 20-pixel drawings need a wider canvas. |
| `icons/aac_main` and `aac_main_selected` | 32 × 6 | AAC-MAIN uses rows 250–255 in the button and symbol margins. |
| `backgrounds/aac_scl.png` and `aac_scl_selected.png` | 28 × 6 | AAC Scalable. Menu page column 432, rows 24 and 30. |
| `backgrounds/aac_er.png` and `aac_er_selected.png` | 28 × 6 | ER AAC-LC. Menu page column 432, rows 36 and 42. |
| `backgrounds/aac_er_ltp.png` and `aac_er_ltp_selected.png` | 28 × 6 | ER AAC-LTP. Menu page column 432, rows 48 and 54. |
| `backgrounds/aac_ssr.png` and `aac_ssr_selected.png` | 28 × 6 | Draw AAC-SSR and its opaque background for each state. Menu page column 432, rows 12 and 18. |
| `backgrounds/aac_ltp.png` and `aac_ltp_selected.png` | 28 × 6 | Both images are opaque. Draw the letters and their background together. They share the menu page beside the spinner. |
| `icons/he1`, `he2` and their `_selected` images | 30 × 10 | HE-AAC1 and HE-AAC2 use rows 80 and 90. |
| `icons/mono` and `mono_selected` | 20 × 10 | Row 100 marks mono songs. HE-AAC2 now plays in stereo. |
| `icons/opus` and `opus_selected` | 20 × 10 | Independent OPUS drawings on row 70 of the format sheet. |
| `icons/vorbis` and `vorbis_selected` | 26 × 10 | Draw all six letters on each image. Both fit on the separate 64-pixel-wide format sheet. |
| `icons/cpu` and `cpu_selected` | 12 × 10 | Chip warning about software decoding |
| Other [icons](icons/) | 32 × 20 | Keep transparent margins around keys and symbols |
| [Backgrounds](backgrounds/) | [Sizes and positions](../../../specs/theme-design.md#backgrounds-by-tab-and-region) | Opaque images behind the text and controls |

Keep the supplied filenames and dimensions. Use one PNG or BMP per name.
Prefer PNG for transparency. A selected image can have a different shape,
color or lettering. Omit it to reuse the normal drawing exactly. There is
no runtime tint. For a dark theme, check each state against its own row.

## Colors and edges

Edit [theme.ini](theme.ini). Use six hexadecimal digits for ordinary colors, red
first. `browse_ink` controls regular names, `browse_selected` controls the
highlighted lettering, and the [selection image](backgrounds/browse_selection.png)
controls the bar itself. All four tabs share the navigation label colors. The two header PNGs supply selected and inactive halves. Keep each half repeatable.
[Six extra drawings](../../../specs/theme-design.md#editable-details) define the
meter fills, dividers, spinner frames and empty screen. Use `player_empty`
and `progress_light` for recovery when the pictures are unavailable.

Set `menu_dim`, `menu_shadow` and `hold_dim` as RRGGBBAA. For example
`00000080` means black at roughly half opacity. Set `fade` as RRGGBB.
The idle timer supplies its changing opacity. Classic fades through black.

Choose `crisp` for Classic's narrow softened edges, `sharp` for on/off
opacity or `smooth` for all 16 opacity levels. Relaunch after editing the installed INI.

The player owns geometry, alignment, input and playback. Keep the
`.def` files unchanged when designing a theme. The [packing map](icons.def)
and [renderer](../../../specs/functions/framebuffer.md#framebuffer_icon)
use the same coordinates. Classic is the default. [Dark Mode](../dark_mode/README.md) uses the same map.

For ER AAC Scalable use `backgrounds/aac_er_scl.png` and
`backgrounds/aac_er_scl_selected.png`. Each 28 × 6 drawing fills its
own slot in the menu sheet, starting at (432, 84) and (432, 90).

Use `backgrounds/xhe.png` and `backgrounds/xhe_selected.png` for xHE-AAC.
Their 28 × 6 slots start at (432, 96) and (432, 102) on that same page.
