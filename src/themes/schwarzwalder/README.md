# Schwarzwalder

Schwarzwalder uses near-black cocoa for the body, dark chocolate
panels and cherry-red controls. [Schwarzwalder Black](../schwarzwalder_black/README.md)
uses black panels and a brighter red selection. Both leave the background
plain behind titles and album details.

Open **Settings → Theme → Schwarzwalder** and confirm to switch while
music plays. Normal exit saves your choice. To edit it manually, close
YAPMP and set the following entry in `store/settings.ini`.

```ini
[theme]
active=schwarzwalder
```

Compare the [player background](backgrounds/now_playing_body.png),
[folder strip](backgrounds/browse_folder.png) and
[menu header](backgrounds/menu_header.png). These opaque drawings
control the balance of chocolate and black on different screens. Keep
the [original dimensions](../../../specs/theme-design.md#editable-details).

The [text palette](theme.ini) uses warm ivory against red. The
[unselected](icons/song.png) and [selected](icons/song_selected.png)
notes are independent, as are the badge pairs. Keep the complete packed
folder and Classic installed. You can edit PNGs on the card, then force
a cache rebuild or restart. The player writes changes only to its cache.
