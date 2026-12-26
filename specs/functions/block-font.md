# How the fallback letters are drawn

[Function index](README.md)

The Home fallback draws [four fixed letters](#block_font_draw_home) with
[clipped rectangles](framebuffer.md#framebuffer_fill_rect) when its image
is missing.

## `src/lib/graphics/block_font.c`

### [`draw_block_e`](../../src/lib/graphics/block_font.c#L24)

The middle bar begins half a stroke above the vertical midpoint. Its center
therefore lines up with the center of the letter.

<details>
<summary>Read the full function</summary>

```c
static void draw_block_e(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}
```

</details>

### [`draw_block_h`](../../src/lib/graphics/block_font.c#L37)

Subtracting the stroke width from the right edge keeps the last vertical bar
inside the letter's 54-pixel slot.

<details>
<summary>Read the full function</summary>

```c
static void draw_block_h(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x, y + (BLOCK_FONT_LETTER_HEIGHT / 2) - (BLOCK_FONT_STROKE / 2), BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
}
```

</details>

### [`draw_block_m`](../../src/lib/graphics/block_font.c#L49)

Three short rectangles step down and back up between the uprights. They
approximate the inner diagonals using the same fill operation as the other
letters.

<details>
<summary>Read the full function</summary>

```c
static void draw_block_m(int x, int y, unsigned int color) {
	/* Divide the middle strokes into chunky steps instead of drawing diagonals. */
	int step_height = BLOCK_FONT_LETTER_HEIGHT / 4;

	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, step_height, color);
	framebuffer_fill_rect(x + (BLOCK_FONT_LETTER_WIDTH / 2) - (BLOCK_FONT_STROKE / 2), y + step_height, BLOCK_FONT_STROKE, step_height, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - (BLOCK_FONT_STROKE * 2), y, BLOCK_FONT_STROKE, step_height, color);
}
```

</details>

### [`draw_block_o`](../../src/lib/graphics/block_font.c#L66)

Only the edges are painted. The center retains the previous framebuffer pixels, so
the letter needs no background color parameter.

<details>
<summary>Read the full function</summary>

```c
static void draw_block_o(int x, int y, unsigned int color) {
	framebuffer_fill_rect(x, y, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y + BLOCK_FONT_LETTER_HEIGHT - BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_WIDTH, BLOCK_FONT_STROKE, color);
	framebuffer_fill_rect(x, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
	framebuffer_fill_rect(x + BLOCK_FONT_LETTER_WIDTH - BLOCK_FONT_STROKE, y, BLOCK_FONT_STROKE, BLOCK_FONT_LETTER_HEIGHT, color);
}
```

</details>

### [`block_font_draw_home`](../../src/lib/graphics/block_font.c#L77)

Four cells need three gaps. The stride between letters is the cell width
plus a gap. Drawing H, O, M and E directly keeps the original fallback
geometry without a string parser.

<details>
<summary>Read the full function</summary>

```c
void block_font_draw_home(unsigned int color) {
	/* Four letters have three gaps. A step spans one cell and the
	 * following gap. The final E ends at the edge of the fourth cell. */
	int step = BLOCK_FONT_LETTER_WIDTH + BLOCK_FONT_GAP;
	int width = 3 * step + BLOCK_FONT_LETTER_WIDTH;
	int x = (PSP_SCREEN_WIDTH - width) / 2;
	int y = (PSP_SCREEN_HEIGHT - BLOCK_FONT_LETTER_HEIGHT) / 2;

	/* Only HOME uses this fallback. No string scan or glyph lookup is needed. */
	draw_block_h(x, y, color);
	draw_block_o(x + step, y, color);
	draw_block_m(x + 2 * step, y, color);
	draw_block_e(x + 3 * step, y, color);
}
```

</details>
