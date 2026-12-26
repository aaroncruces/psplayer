# Theme design

## Current visual baseline

The [first release design](first-release.md#themes) calls for a light
iPod Classic-inspired theme across screens. The current Now Playing screen
draws its silver header, blue controls and side-by-side cover layout directly.
The current Home screen still uses the prototype's background and panel
from `themes/default/`. Without a demo song the player opens that Home
screen first. The word `default` currently selects a folder of Home assets.
It does not mean the full visual design is implemented.

Keep the existing [Home regression checks](004-mvp-alignment.md#startup-cleanup)
separate from visual acceptance of the first release. Review Home, Files
and Now Playing together, including a launch without the demo.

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
stored width (also the stride), stored height and format. Many elements
can borrow that page. Each region selects a rectangle in **texels** from
the top left. A screen places the result in **LCD pixels**. At natural
size the selected width and height are also the drawn width and height.
The right and bottom edges are exclusive.

| Element | Stored page and format | Source (u, v) | Width × height | Destination (x, y) |
| --- | --- | --- | --- | --- |
| Home background, top | 512 × 256 RGB565 | (0, 0) | 480 × 256 | (0, 0) |
| Home background, bottom | 512 × 16 RGB565 | (0, 0) | 480 × 16 | (0, 256) |
| Home panel, top | 512 × 128 RGBA4444 | (0, 0) | 320 × 128 | (144, 76) |
| Home panel, bottom | 512 × 64 RGBA4444 | (0, 0) | 320 × 62 | (144, 204) |
| Current cover | 256 × 256 RGB565 | (0, 0) | 168 × 168 | (19, 47) |
| SDK glyph with byte code n | 128 × 128 RGBA4444 | (8 × (n % 16), 8 × floor(n / 16)) | 8 × 8 | Line origin plus 7 pixels per preceding byte |

The [theme state](../src/state/theme.c) defines the dimensions of both
Home pictures. Each file keeps its original padded size on disk. The
[loader](functions/theme.md#themeloadtexture) checks for all 512 background
rows and 256 panel rows, then reads only 272 and 192 respectively. Each
pair of pages shares one allocation. Row zero of the second panel page
is row 128 of the file. [Home](playback-review.md#draw_home_image) places
it at LCD row 204 and stops after 62 rows to leave the padding hidden.
This split applies only to the two large prototype pictures.

The [cover loader](../src/audio/track_info.c)
keeps the cover page separate so changing songs cannot invalidate theme
elements. [Now Playing](../src/screens/now_playing.c) positions the crop.
The [font atlas](functions/framebuffer.md#prepare_font) is the first shared
page. It packs 256 glyphs into 32 KiB. A line draws as one batch.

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
format remain open. The current installed Home files are unchanged.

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
