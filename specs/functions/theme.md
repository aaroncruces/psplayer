# From a theme name to pixels

[Function index](README.md)

Start at [initThemeState](#initthemestate) for the search order or
[themeLoadTexture](#themeloadtexture) for heap ownership. The UI loads the
images once and [Home](../playback-review.md#home_screen_render) borrows them
during drawing.

## `src/lib/theme.c`

### [`themeLoadTexture`](../../src/lib/theme.c#L19)

Both images use two bytes per stored pixel. A row is 512 pixels wide,
including padding. A temporary allocation keeps the old pixels valid until
the entire new image has been read. The renderer chooses the layout by slot.

<details>
<summary>Read the full function</summary>

```c
int themeLoadTexture(const char *path, int stride, int height, ThemeTexture *texture) {
	/* Both packed Home formats use two bytes per stored pixel. The theme
	 * supplies fixed dimensions of at most 512 by 512 pixels. Reject bad
	 * sizes before converting to size_t and allocating a temporary image. */
	if (!path || !texture || stride <= 0 || stride > 512 || height <= 0 || height > 512) {
		return 0;
	}

	/* Include the padded columns. An entire row is 1,024 bytes even if
	 * the renderer copies only the first 480 or 320 pixels. */
	size_t byteCount = (size_t)stride * height * 2;
	unsigned char *pixels = malloc(byteCount);
	/* Allocation failed before opening the file. There is nothing to
	 * release and the previous texture is still usable. */
	if (pixels == NULL) {
		return 0;
	}

	/* Open in binary mode to preserve raw bytes. On open failure we own
	 * only the temporary allocation, so release it before returning. */
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		free(pixels);
		return 0;
	}

	/* Read the whole expected texture and close the file immediately. */
	size_t bytesRead = fread(pixels, 1, byteCount, file);
	fclose(file);

	/* A short file or I/O error leaves some pixels uninitialized. Discard
	 * the temporary image and preserve the previous texture. */
	if (bytesRead != byteCount) {
		free(pixels);
		return 0;
	}

	/* Only a complete read may replace the current image. Transfer
	 * ownership to the record before reporting success. */
	themeFreeTexture(texture);
	texture->pixels = pixels;
	texture->stride = stride;
	return 1;
}
```

</details>

### [`themeFreeTexture`](../../src/lib/theme.c#L68)

The record belongs to the caller and only the pixel array lives on the heap.
Clearing that pointer makes a second cleanup safe for the same record. Copies of
the former pointer would still be invalid.

<details>
<summary>Read the full function</summary>

```c
void themeFreeTexture(ThemeTexture *texture) {
	/* A NULL texture means there is nothing to release. */
	if (texture == NULL) {
		return;
	}

	/* free(NULL) is valid, so this also handles already-empty textures. */
	free(texture->pixels);
	texture->pixels = NULL;
	texture->stride = 0;
}
```

</details>

## `src/state/theme.c`

### [`load_home_texture`](../../src/state/theme.c#L37)

Each root ends with a slash. The local path joins the root, validated name
and filename. A truncated path never reaches the loader. The temporary
path can expire as soon as the pixels have been read.

<details>
<summary>Read the full function</summary>

```c
static int load_home_texture(
	const char *root,
	const char *theme,
	const char *asset,
	int rows,
	ThemeTexture *texture
) {
	/* This 256-byte path is needed only while opening the file.
	 * snprintf excludes the terminator, so equality means truncation. */
	char path[256];
	int length = snprintf(path, sizeof(path), "%s%s/%s", root, theme, asset);
	if (length < 0 || (size_t)length >= sizeof(path)) return 0;

	/* Each slot has a fixed pixel layout. Only the row count varies. */
	return themeLoadTexture(path, HOME_STRIDE, rows, texture);
}
```

</details>

### [`initThemeState`](../../src/state/theme.c#L60)

Initialization first drops the previous images. A complete search failure
therefore leaves Home using its fallback. Both successful images come from the
same root.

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
	 * directory before moving on to the next root. */
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
		if (!load_home_texture(roots[i], theme, HOME_BACKGROUND_PATH, BACKGROUND_HEIGHT, &homeBackgroundTexture) &&
		    !load_home_texture(roots[i], theme, GENERAL_BACKGROUND_PATH, BACKGROUND_HEIGHT, &homeBackgroundTexture)) {
			continue;
		}

		/* A missing panel is fine. Never mix files from different roots. */
		load_home_texture(roots[i], theme, HOME_MENU_BACKGROUND_PATH, MENU_HEIGHT, &homeMenuBackgroundTexture);
		return 1;
	}

	/* Home draws its original block letters when every candidate failed. */
	return 0;
}
```

</details>

### [`getHomeBackgroundTexture`](../../src/state/theme.c#L89)

The address points to a static record owned by theme state. Its pixels are heap
storage, which can disappear even though the record itself remains at the same
address.

<details>
<summary>Read the full function</summary>

```c
const ThemeTexture *getHomeBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return homeBackgroundTexture.pixels ? &homeBackgroundTexture : NULL;
}
```

</details>

### [`getHomeMenuBackgroundTexture`](../../src/state/theme.c#L99)

The optional panel has its own pixel pointer. A missing panel leaves
the background usable and the renderer skips the missing layer.

<details>
<summary>Read the full function</summary>

```c
const ThemeTexture *getHomeMenuBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return homeMenuBackgroundTexture.pixels ? &homeMenuBackgroundTexture : NULL;
}
```

</details>

### [`freeThemeState`](../../src/state/theme.c#L107)

Each texture owns its own allocation. Clearing the pointers on release
also clears the availability information used by the getters.

<details>
<summary>Read the full function</summary>

```c
void freeThemeState(void) {
	/* Either load can fail. Releasing an empty record is safe. */
	themeFreeTexture(&homeBackgroundTexture);
	themeFreeTexture(&homeMenuBackgroundTexture);
}
```

</details>
