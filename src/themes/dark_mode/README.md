# Dark Mode

Dark Mode keeps [Classic's positions and dimensions](../classic/README.md).
It gives the player a charcoal background, a cool blue selection, a thin
line under the current tab and dark keycaps with light outlines.

## Use it

Open **Settings → Theme → Dark Mode** and confirm to switch while
music plays. Normal exit saves your choice. To edit it manually, close
YAPMP and set the following entry in `store/settings.ini`.

```ini
[theme]
active=dark_mode
```

Restart the player. To switch back, set `active=classic`. Classic is the
default and must stay installed. The player still needs its layout and
a working design to open if a required Dark Mode file is missing.

## Change a drawing

For example, edit [the Cross key](icons/cross.png) on its 32 × 20 transparent
canvas. It sits in the first 20 rows of the buttons sheet. The same drawing
appears in a song menu and on the Play button. Test it against both blues.
For a folder, edit [the ordinary drawing](icons/folder.png) and
[the highlighted drawing](icons/folder_selected.png) separately.

There are 67 [icons](icons/), 22 opaque [backgrounds](backgrounds/) and
fourteen text, overlay and fallback colors in [theme.ini](theme.ini). The FFmpeg badge
uses the same [zigzag reference as Classic](../classic/README.md).
For example, fill [volume_fill.png](backgrounds/volume_fill.png) with one
color to change the mint segments into a solid bar. Keep its 60 × 5 size.
[The layout guide](../../../specs/theme-design.md#editable-details)
shows how to edit both spinners, the divider and other effects.

The PSP can refresh changed PNGs on launch. Use **Force rebuild cache**
to rebuild every sheet of the active design. To ship the result, rebuild
on the PC so the first frame also has your new drawings. Keep the PNGs
and all eight packed files together. Never copy the cache as a theme.
