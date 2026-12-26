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
the entire new image has been read. The page describes its own layout.
The theme loader aligns the allocation and writes it back once for the GE.

<details>
<summary>Read the full function</summary>

```c
int themeLoadTexture(const char *path, TexturePage *texture) {
	/* Check the page before following the pointer. The two supported
	 * 16-bit layouts use a power-of-two width and height up to 512. */
	if (!path || !texture) {
		return 0;
	}
	/* A nonzero power of two has a single set bit. Subtracting one
	 * clears that bit, so the AND test rejects any additional bits. */
	int stride = texture->stride;
	int height = texture->height;
	if (!stride || stride > 512 || (stride & (stride - 1)) ||
	    !height || height > 512 || (height & (height - 1))) {
		return 0;
	}

	/* Include padding and align the first texel to a PSP cache line.
	 * The allocation belongs to this call until the read succeeds. */
	size_t byte_count = (size_t)stride * height * 2;
	unsigned char *pixels = memalign(64, byte_count);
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
	size_t bytes_read = fread(pixels, 1, byte_count, file);
	fclose(file);

	/* A short file or I/O error leaves some pixels uninitialized. Discard
	 * the temporary image and preserve the previous texture. */
	if (bytes_read != byte_count) {
		free(pixels);
		return 0;
	}

	/* Publish the loaded bytes to the Graphics Engine once per asset. */
	sceKernelDcacheWritebackRange(pixels, byte_count);

	/* Only a complete read may replace the current image. Transfer
	 * ownership to the record before reporting success. */
	themeFreeTexture(texture);
	texture->pixels = pixels;
	return 1;
}
```

</details>

### [`themeFreeTexture`](../../src/lib/theme.c#L77)

The record belongs to the caller and only the pixel array lives on the heap.
Clearing that pointer makes a second cleanup safe for the same record. Copies of
the former pointer would still be invalid. The page retains its dimensions
and format for the next load.

<details>
<summary>Read the full function</summary>

```c
void themeFreeTexture(TexturePage *texture) {
	/* A NULL texture means there is nothing to release. */
	if (texture == NULL) {
		return;
	}

	/* free(NULL) is valid, so this also handles already-empty textures. */
	free(texture->pixels);
	texture->pixels = NULL;
}
```

</details>

## `src/state/theme.c`

### [`load_home_texture`](../../src/state/theme.c#L35)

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
	TexturePage *texture
) {
	/* This 256-byte path is needed only while opening the file.
	 * snprintf excludes the terminator, so equality means truncation. */
	char path[256];
	int length = snprintf(path, sizeof(path), "%s%s/%s", root, theme, asset);
	if (length < 0 || (size_t)length >= sizeof(path)) return 0;

	/* The page supplies the layout missing from the raw file. */
	return themeLoadTexture(path, texture);
}
```

</details>

### [`initThemeState`](../../src/state/theme.c#L57)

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
		if (!load_home_texture(roots[i], theme, HOME_BACKGROUND_PATH, &background_page) &&
		    !load_home_texture(roots[i], theme, GENERAL_BACKGROUND_PATH, &background_page)) {
			continue;
		}

		/* A missing panel is fine. Never mix files from different roots. */
		load_home_texture(roots[i], theme, HOME_MENU_BACKGROUND_PATH, &panel_page);
		return 1;
	}

	/* Home draws its original block letters when every candidate failed. */
	return 0;
}
```

</details>

### [`getHomeBackgroundTexture`](../../src/state/theme.c#L86)

The address points to a static crop owned by theme state. Its page has a
separate lifetime from its allocated pixels. The getter checks that the
page has pixels before returning the crop.

<details>
<summary>Read the full function</summary>

```c
const TextureRegion *getHomeBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return background_page.pixels ? &background : NULL;
}
```

</details>

### [`getHomeMenuBackgroundTexture`](../../src/state/theme.c#L96)

The optional panel has its own pixel pointer. A missing panel leaves
the background usable and the renderer skips the missing layer.

<details>
<summary>Read the full function</summary>

```c
const TextureRegion *getHomeMenuBackgroundTexture(void) {
	/* The renderer skips this image if no complete pixel buffer exists. */
	return panel_page.pixels ? &panel : NULL;
}
```

</details>

### [`freeThemeState`](../../src/state/theme.c#L104)

Each texture owns its own allocation. Clearing the pointers on release
also clears the availability information used by the getters.

<details>
<summary>Read the full function</summary>

```c
void freeThemeState(void) {
	/* Either load can fail. Releasing an empty record is safe. */
	themeFreeTexture(&background_page);
	themeFreeTexture(&panel_page);
}
```

</details>
