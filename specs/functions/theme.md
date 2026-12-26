# From a theme name to pixels

[Function index](README.md)

Two files share the name `theme.c`. Think of the question each answers.

- [state/theme.c](#initthemestate) decides which pictures to try. If the
  chosen theme has no Home picture, it tries the generic background.
- [lib/theme.c](#themeloadtexture) reads the colors of one picture into
  memory. Its caller tells it the dimensions because the file contains
  just the colors.

Open Files and return to Home. The background is already in memory.
The [drawing helper](../playback-review.md#draw_home_image) draws its
first 256 rows, then the last 16. The graphics chip can use both heights
directly because each is a power of two. Using one page for 272 rows
used to mean keeping 512 rows in RAM. See the [measured difference](../004-mvp-alignment.md#home-texture-memory).

## `src/lib/theme.c`

### [`themeLoadTexture`](../../src/lib/theme.c#L37)

Suppose only 480 columns are shown but the file has 512 in each row. Each
color uses two bytes, so a complete row takes 1,024 bytes. Reading only 960
bytes per row would make the second row begin in the unused end of the first
one.

Try a file with 511 rows. It contains every visible row but is shorter
than the theme format promises. Seeking to the end tells us that before
we allocate any pixel storage. The caller can try the next file.

For a valid background, read 272 whole rows in one call. Adding
256 × 1,024 to the starting byte address locates the first pixel of
the lower page. Both addresses point into one block. If the read fails,
the loader discards only the unfinished replacement.

<details>
<summary>Read the full function</summary>

```c
int themeLoadTexture(const char *path, ThemeImage *image) {
	/* A missing name or layout leaves us with no file to try. */
	if (!path || !image) return 0;

	/* Stride counts stored colors per row, including the right margin.
	 * The two heights count rows in RAM. The original file height is
	 * twice the first height, so the first page can have at most 256 rows. */
	unsigned int stride = image->top.stride;
	unsigned int top = image->top.height;
	unsigned int bottom = image->bottom.height;
	/* Each page needs power-of-two dimensions. For example, 16 and 15
	 * have no set bits in common, so 16 & 15 gives zero. Check zero
	 * separately. A row must span whole 64-byte cache lines so the
	 * second page starts on the same alignment as the first. */
	if (stride < 32 || stride > 512 || (stride & (stride - 1)) ||
	    !top || top > 256 || (top & (top - 1)) ||
	    !bottom || bottom > top || (bottom & (bottom - 1))) {
		return 0;
	}
	/* The top is drawn in full. The last visible row must belong to the
	 * bottom page. Check before subtracting heights in the screen code. */
	if (!image->width || image->width > stride ||
	    image->height <= top || image->height > top + bottom) {
		return 0;
	}

	/* Each color takes two bytes in either theme format. A 512-column
	 * row takes 1,024 bytes. Keep the full file length separate from the
	 * smaller amount that will stay in memory. */
	size_t row_bytes = stride * 2;
	long file_bytes = 2 * top * row_bytes;
	size_t kept_bytes = (top + bottom) * row_bytes;
	FILE *file = fopen(path, "rb");
	/* A missing picture lets the caller try its next filename. */
	if (!file) return 0;

	/* Seeking to the end lets ftell measure the file without reading the
	 * unused tail. A failed ftell returns -1, also shorter than expected.
	 * Return to the beginning before reading the first pixel. */
	if (fseek(file, 0, SEEK_END) || ftell(file) < file_bytes || fseek(file, 0, SEEK_SET)) {
		fclose(file);
		return 0;
	}

	/* Request a 64-byte aligned start. Using a byte pointer below lets
	 * us add the exact byte count of the first page to reach the second. */
	unsigned char *pixels = memalign(64, kept_bytes);
	/* Close the stream even if memory is tight. The old image still works. */
	if (!pixels) {
		fclose(file);
		return 0;
	}

	size_t bytes_read = fread(pixels, 1, kept_bytes, file);
	fclose(file);
	/* A read can fail even after a successful length check. Discard the
	 * incomplete replacement before the graphics chip can see it. */
	if (bytes_read != kept_bytes) {
		free(pixels);
		return 0;
	}

	/* Flush both pages together so the graphics chip sees the new colors.
	 * For the background, the second address is 256 × 1,024 bytes past
	 * the first. Both pages use the same row length and color format. */
	sceKernelDcacheWritebackRange(pixels, kept_bytes);
	themeFreeTexture(image);
	image->top.pixels = pixels;
	image->bottom = (TexturePage){pixels + top * row_bytes, stride, bottom, image->top.format};
	/* The caller may now draw both pages without reopening the file. */
	return 1;
}
```

</details>

### [`themeFreeTexture`](../../src/lib/theme.c#L119)

Only the top address came from the memory allocator. Freeing that one
address gives back all 272 rows, including the last 16. Clear both
addresses so neither can lead a later draw into memory that now belongs
to something else. The dimensions stay available for a future load.

<details>
<summary>Read the full function</summary>

```c
void themeFreeTexture(ThemeImage *image) {
	/* No record means there are no addresses to clear. */
	if (!image) return;

	/* free(NULL) is safe, including after an earlier cleanup. */
	free(image->top.pixels);
	image->top.pixels = NULL;
	image->bottom.pixels = NULL;
}
```

</details>

## `src/state/theme.c`

### [`load_home_texture`](../../src/state/theme.c#L59)

There are three pieces to the path. For the default theme the root might be
themes/, the folder name default, and the rest images/backgrounds/... .
Joining them gives the file to open. Only the picture needs to live beyond
this call, so the path can be a local array.

<details>
<summary>Read the full function</summary>

```c
static int load_home_texture(
	const char *root,
	const char *theme,
	const char *asset,
	ThemeImage *texture
) {
	/* This 256-byte path is needed only while opening the file.
	 * snprintf excludes the terminator, so equality means truncation. */
	char path[256];
	int length = snprintf(path, sizeof(path), "%s%s/%s", root, theme, asset);
	/* A negative count signals a formatting failure. A count reaching the
	 * capacity indicates a truncated path. Neither identifies the intended
	 * file. */
	if (length < 0 || (size_t)length >= sizeof(path)) return 0;

	/* Only the text of the path is temporary. themeLoadTexture reads the
	 * useful rows once and keeps both page addresses in the image. */
	return themeLoadTexture(path, texture);
}
```

</details>

### [`initThemeState`](../../src/state/theme.c#L93)

Try the installed location before the two development locations. At each
location try Home first. The && operator only evaluates its right side when
the left side is true, so the generic file is opened only if the Home file
failed. If both failed, continue moves on to the next location.

Once a background works, stick to that location for the panel too. A missing
panel should never bring in pieces of a different copy of the theme.

<details>
<summary>Read the full function</summary>

```c
int initThemeState(void) {
	/* Search the installed folder first, then the two development trees.
	 * The validated theme name stays alive for the entire search. */
	static const char *const roots[] = {"themes/", "release/themes/", "src/themes/"};
	const char *theme = getActiveThemeName();
	freeThemeState();

	/* Prefer the Home image. Try the generic background in the same
	 * directory before moving on to the next root.
	 * sizeof counts bytes here. Dividing by the size of one pointer gives
	 * the number of roots. Increment i only when this root lacks both
	 * backgrounds. */
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
		/* The second half of && runs only if the first load failed. Two
		 * failures mean the next root gets a turn. */
		if (!load_home_texture(roots[i], theme, HOME_BACKGROUND_PATH, &background) &&
		    !load_home_texture(roots[i], theme, GENERAL_BACKGROUND_PATH, &background)) {
			continue;
		}

		/* A missing panel is fine. Never mix files from different roots. */
		load_home_texture(roots[i], theme, HOME_MENU_BACKGROUND_PATH, &panel);
		/* Keep this background even if its optional overlay was absent.
		 * End the search before a later root can replace it. */
		return 1;
	}

	/* No background loaded. Home can still draw the whole menu on white. */
	return 0;
}
```

</details>

### [`getHomeBackgroundTexture`](../../src/state/theme.c#L134)

The background has a width and height even before startup. The test
before the question mark asks whether its first pixel has an address.
If it does, both pages are ready and Home receives the picture. Otherwise
Home receives NULL and clears the screen to white under the menu.

<details>
<summary>Read the full function</summary>

```c
const ThemeImage *getHomeBackgroundTexture(void) {
	/* Only a successful load gives the top page an address. */
	return background.top.pixels ? &background : NULL;
}
```

</details>

### [`getHomeMenuBackgroundTexture`](../../src/state/theme.c#L149)

Try a theme with a background alone. Here the panel's top address stays
NULL. Home skips both panel draws and the background shows around the menu.

<details>
<summary>Read the full function</summary>

```c
const ThemeImage *getHomeMenuBackgroundTexture(void) {
	/* Only a successful load gives the top page an address. */
	return panel.top.pixels ? &panel : NULL;
}
```

</details>

### [`freeThemeState`](../../src/state/theme.c#L161)

Main finishes the last frame before releasing the theme. With the default
theme, four pages disappear in two calls because each picture owns one
block. For a missing panel, the second call safely passes NULL to free.

<details>
<summary>Read the full function</summary>

```c
void freeThemeState(void) {
	/* Either load can fail. Releasing an empty record is safe. */
	themeFreeTexture(&background);
	themeFreeTexture(&panel);
}
```

</details>
