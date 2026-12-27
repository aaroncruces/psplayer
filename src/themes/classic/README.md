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
3. Install the seven files from `release/themes/classic/` together with
   the matching player. The PSPLink build uses `tmp/themes/classic/`.
   Restart the player and move the highlight down one song. Only the
   highlighted row uses your new drawing.

## What you can replace

| Asset | Canvas in pixels | How to use it |
| --- | --- | --- |
| `icons/song` and `song_selected` | 16 × 20 | Notes between the number and song name |
| `icons/mp3` and `mp3_selected` | 20 × 10 | Include the letters in the image |
| `icons/folder` and `folder_selected` | 32 × 20 | Folder at the left of a directory row |
| `icons/flac`, `wav`, `rate_44100`, `rate_48000` and their `_selected` images | 20 × 10 | Format and rate with lettering |
| `icons/cpu` and `cpu_selected` | 12 × 10 | Chip warning about software decoding |
| Other [icons](icons/) | 32 × 20 | Keep transparent margins around keys and symbols |
| [Backgrounds](backgrounds/) | [Sizes and positions](../../../specs/theme-design.md#backgrounds-by-tab-and-region) | Opaque images behind the text and controls |

Keep the supplied filenames and dimensions. Use one PNG or BMP per name.
Prefer PNG for transparency. A selected image can have a different shape,
color or lettering. Omit it to reuse the normal drawing exactly. There is
no runtime tint. For a dark theme, check each state against its own row.

## Colors and edges

Edit [theme.ini](theme.ini). Use six hexadecimal digits per color, red
first. `browse_ink` controls regular names, `browse_selected` controls the
highlighted lettering, and the [selection image](backgrounds/browse_selection.png)
controls the bar itself. Both tabs share the navigation label colors.
`player_empty` fills the area behind “No song selected”.

Choose `crisp` for Classic's narrow softened edges, `sharp` for on/off
opacity or `smooth` for all 16 opacity levels. Repack after an edit.

The player owns geometry, alignment, input and playback. Keep the
`.def` files unchanged when designing a theme. The [packing map](icons.def)
and [renderer](../../../specs/functions/framebuffer.md#framebuffer_icon)
use the same coordinates. The current player loads Classic at startup.
