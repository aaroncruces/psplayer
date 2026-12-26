# Theme design

## Current visual baseline

The [first release design](first-release.md#themes) calls for a light
iPod Classic-inspired theme across screens. The current Now Playing screen
draws its silver header, blue controls and side-by-side cover layout directly.
With no saved song the player opens Browse. The legacy Home screen and
its dedicated texture loader have been removed. The desktop tools and
source artwork remain available for theme work. Review Browse and Now
Playing together when developing the first release theme.

## Classic icons

Press Cross in Browse. The round key below the list tells you what to
press. The word beside it explains what will happen. The same key sits
on a blue button in Now Playing, where the action changes from Pause to
Resume. Silver shoulder keys appear in Browse after choosing a song.
The little blue symbol beside the player heading shows the current state.
The existing layout, colors and controls still belong to the screens.

### Replace an icon

1. Open [the editable images](../src/themes/classic/icons). Keep the
   name and the 32 × 20 canvas, including the transparent margins.
   For example, replace `play.png` with your own PNG or remove it
   and use `play.bmp`. Use PNG for transparency. Supply
   exactly one file per name.
2. Run `./scripts/prepare-theme-assets.sh`. A normal build also runs
   [the packer](functions/asset-tools.md#prepare). It checks the sizes
   and packs the same two sheets for the emulator and PSPLink.
3. Copy `release/themes/classic/icons.rgba4444` to the same relative
   location under the application directory and restart. On this
   prototype only Classic loads. The installed file contains raw color
   bytes. Update the executable and the sheets together. An older
   `icons.rgba8888` file alone leaves text hints on the new build.

The [shared map](../src/themes/classic/icons.def) determines where each
icon goes. Read `ICON(CIRCLE, 0, 1, "O")` as sheet zero, slot one and
the letter O if the file is missing. Slot one starts at y = 20.
Each sheet has room for twelve complete cells. The first has eleven
physical keys and the second has ten playback and hardware symbols.
Unused cells stay transparent.

### Choose icon edges

In [Classic’s theme.ini](../src/themes/classic/theme.ini), set the outline
style once for all 21 icons. Run `./scripts/prepare-theme-assets.sh` and
restart the player with the rebuilt `icons.rgba4444`.

```ini
[icons]
edges = sharp
```

| Setting | What happens to a partly transparent edge |
| --- | --- |
| `sharp` (Classic) | Opacity 0–127 becomes clear. At 128–255 the pixel completely covers the background. |
| `smooth` | Preserve the top four bits of opacity for 16 possible levels. |

With no setting the converter uses `smooth`. Other values stop the build
with a message. This setting changes only transparency. Shading inside
an opaque key comes from the source picture. To change its lettering,
edit the PNG. The PSP samples one stored pixel per screen pixel in
both styles and never reads the INI. The file currently controls only
this choice. Other theme properties below describe planned work.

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

[Startup](functions/framebuffer.md#load_icons) clears both full buffers
and clips subsequent drawing to 480 columns. The GE copies each sheet
from temporary main RAM, advancing 32 pixels in the source and 512 in
the destination per row. Main releases the 32 KiB file copy once the
GE finishes. A swap changes which screen is visible. The pages keep
their original addresses. The font and album cover remain in main RAM.

An absent file, an unexpected byte count or a failed temporary allocation
leaves both pages disabled. [Drawing](functions/framebuffer.md#framebuffer_icon)
then uses the key names from the map. A decorative icon can have an empty
fallback because a label already describes it. A same-size file with
damaged pixels cannot be detected by the size check.

## Requirements

- Prioritize easy creation and sharing. Designers work in a source folder.
  A desktop tool creates a separate folder that users copy to the PSP.
  Replacing one icon should take one image file and no programming.
- In Settings, list installed themes and save the user's selection. Show
  “Restart PSPlayer to apply this theme.” Keep the current session unchanged.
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
   Keep the page size and count limits in the build configuration. Draw
   simple fills and bars from style values. Keep large images separate.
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
| Current cover | 256 × 256 RGB565 | (0, 0) | 168 × 168 | (19, 47) |
| SDK glyph with byte code n | 128 × 128 RGBA4444 | (8 × (n % 16), 8 × floor(n / 16)) | 8 × 8 | Line origin plus 7 pixels per preceding byte |
| Cross in Browse | 32 × 256 RGBA4444, buffer 0 | (0, 0) | 32 × 20 | (5, 245) |
| Circle in Now Playing | 32 × 256 RGBA4444, buffer 0 | (0, 20) | 32 × 20 | (7, 251) |
| Play in the header | 32 × 256 RGBA4444, buffer 1 | (0, 0) | 32 × 20 | (4, 5) |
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

For example, two hypothetical 16 × 16 icons could occupy (0, 0) and (16, 0)
on the same RGBA4444 page. Drawing the second at (40, 200) samples columns
16 through 31 and places them at LCD columns 40 through 55. This example
illustrates the contract. Final icon dimensions and the desktop packing
format remain open. The old Home pictures are unused.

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
  stays unchanged and only the play icon changes after restarting PSPlayer.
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
