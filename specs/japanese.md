# Japanese music labels

Open THE BOOK 3 in Browse. The filename includes `07 - アイドル`.
Now Playing uses the title tag, so it can show just `アイドル`. The
same kana appear even though the folder and the tag spell them with
different bytes. START → Song information uses the same drawings for
metadata and wraps across rows.

## Try one letter

The [filename reader](#music_filename) sees `83 41` for ア on the Japanese
PSP. The [tag reader](003-now-playing.md#decode_label) can see `A2 30`
in a little-endian UTF-16 field or `E3 82 A2` in UTF-8. Each route gives
the renderer the Unicode number U+30A2. Only a display copy changes.
Playback, playlist entries and bookmarks keep the original path bytes.

```mermaid
flowchart LR
    A[PSP filename 83 41] --> B[Shift JIS table]
    B --> C[Display label in UTF-8]
    D[UTF-16 title A2 30] --> C
    E[UTF-8 title E3 82 A2] --> C
    C --> F[Look up ア]
    F --> G[Expand fourteen rows once]
    G --> H[GPU draws the cached cell in the theme color]
```

Each small letter advances seven pixels. Kana and kanji take fourteen.
Try `A勇B` with room for two small letters. Only A fits. Allow one more
step and the screen shows A勇. In [Song information](song-information.md),
the next line starts at B. Latin text keeps its existing size. A mixed
title uses a single pass to keep fine strokes apart.

## Memory and limits

The [font packer](../scripts/pack-japanese.py) reads the 14-dot Gothic
font from [Shinonome](../src/fonts/README.md). Thanks to /efont/ and
the original designers for making the drawings reusable. The [build](functions/asset-tools.md#build)
copies the same files beside the standalone and development players.

```text
language/
├── dictionary/
│   ├── en.ini
│   └── es.ini
└── fonts/
    └── shinonome14.bin
```

Menu wording and song lettering are independent. A Spanish menu can show
a Japanese title. The menu loader reads the selected INI and keeps built-in
wording as a fallback. The font file contains both the character lookup
and the drawings, so copying one file keeps the two tables together.

At startup an album named 音楽 in the library index already needs the
pack. THE BOOK 3 can wait until a song name such as 勇者 comes into view.
A folder request checks the names on the entire returned list, including
rows below the screen. If a file is called 01.mp3, a Japanese title tag
can still trigger loading when playing the song or opening its details.

```mermaid
flowchart TD
    A[File worker reads a name or tag] --> B{Might use JIS letters?}
    B -->|No| C[Continue without opening the pack]
    B -->|Yes, first time| D[Read two tables and check the last four bytes]
    D -->|Valid| E[Main accepts the tables when the job finishes]
    D -->|Missing or damaged| F[Use question marks until next launch]
    E --> G[Draw only the needed letters into the shared texture]
```

The [installation check](integrity.md#music_font_check) streams small
batches on first launch and on a forced rebuild, without retaining them.
An unchanged launch can use the 12-byte stamp in the application cache.
Separately, the [file worker](005-file-worker.md) makes one attempt per run
to load the drawings for actual titles. The
233,890-byte file ends with a four-byte checksum. Only the first two
rows of the table below depend on that read. They use 233,886 bytes
of the existing heap together, about 228.4 KiB. Once accepted the pack
stays until exit, so skipping between albums needs no more font reads.
A failed allocation or bad checksum leaves playback available and the
heap space free. The shared texture still exists for Latin text.

The GPU reads a single 256 × 256 RGBA4444 texture directly from main
RAM. Each quadrant below uses 32 KiB. The first 勇 goes into the top
right corner at x = 128, y = 0. The CPU expands its fourteen rows and
makes the changed pixels visible to the GPU. The GPU draws that rectangle
into the back framebuffer in VRAM. Another 勇 uses the same rectangle.

```text
             x = 0            x = 128
             +----------------+----------------+
       y = 0 | SDK letters    | 81 wide glyphs |
             | 16 × 16 cells  | 9 × 9 cells    |
             +----------------+----------------+
     y = 128 | 81 wide glyphs | 81 wide glyphs |
             | 9 × 9 cells    | 9 × 9 cells    |
             +----------------+----------------+
```

| Main RAM | Bytes | How it is used |
| --- | ---: | --- |
| Shift JIS lookup | 27,516 | 6,879 pairs of 16-bit numbers |
| Drawings and their Unicode numbers | 206,370 | 6,879 records of 30 bytes |
| Larger shared font texture | 98,304 extra | 256 × 256 × 2 replaces 128 × 128 × 2 |
| Japanese slot keys | 486 | Three quadrants of 81 two-byte keys |
| Song information lines | 6,656 extra | 128 rows grow from 32 to 84 bytes |

These figures exclude code, alignment and temporary strings. No extra
VRAM is reserved. [music_region](#music_region) reuses the same cell
until the renderer needs to recycle the atlas. It finishes outstanding
graphics reads first. The title, menu and selection use existing theme
colors. No dictionary keys or controls change.

The first set covers JIS X 0208. Valid UTF-8 wins when a filename could
be read both ways. Half-width katakana, extensions outside the table,
emoji and other unsupported characters can show question marks. This
change targets music labels. It leaves the English and Spanish menu
languages and the playlist naming keyboard unchanged.

## Checks

- [Host checks](../tests/check-japanese.py) exercise eight real song names
  in both encodings, clipping at a character boundary, missing drawings
  and malformed sequences.
- Run `bash scripts/ppsspp-test.sh --japanese release/EBOOT.PBP` for the
  [emulator check](#checkjapanese). The two synthetic MP3s contain silence.
  Compare the highlighted and plain rows, details, title, artist and album
  against the original glyph masks and count audio blocks on both tracks.

### External pack checks

- PPSSPP displayed both tag versions, including Japanese tags under
  Latin filenames. Supplying the pack after opening Album worked.
  Removing it before changing songs preserved the drawings. Missing
  and damaged files produced matching fallback titles with audio flowing.
  English and Spanish Song information checks also passed.
- A clean build, a rebuild with local edits and a migration of an edited
  dictionary passed. Both outputs contain identical language and Classic
  assets. Launch from a new standalone installation remains pending.
- On PSPLink, the test supplied the font after the four Latin album
  names appeared. THE BOOK 3 displayed Japanese filenames. Removing the
  test pack again left 勇者 readable in Song information. Custom English
  and Spanish tab labels confirmed each new dictionary path.
- The same silent MP3 reached 00:03 and paused on the PSP with a valid
  pack, a missing pack and one altered byte. The valid case showed 勇者,
  歌手 and 音楽. Both failure cases showed question marks in all three
  fields while Latin labels remained readable.

### Listener feedback

During the original Japanese text check the listener saw the characters
in Browse and Now Playing. Song information was checked separately by
PSPLink. The listener also approved the external pack on the PSP-3000
with アイドル selected and Spanish menus.

## Function walkthrough

### [`find_letter`](../src/lib/music_text.c#L255)

Start halfway through the 6,879 records. A low guess discards the lower half including the guess. Multiplying by the record size lets the same search read either table.

<details>
<summary>Read the full function</summary>

```c
static const unsigned short *find_letter(const unsigned short *table, int stride, unsigned int code) {
    /* A Shift JIS name can arrive before a font becomes available. */
    if (!table) return NULL;
    int first = 0, end = LETTERS; /* The end itself is outside the table. */
    /* Each turn narrows the remaining interval until it is empty. */
    while (first < end) {
        int middle = (first + end) / 2;
        const unsigned short *row = table + stride * middle;
        /* A match leaves either one translated number or fourteen rows. */
        if (row[0] == code) return row + 1;
        /* Discard the smaller half along with the number we just checked. */
        if (row[0] < code) first = middle + 1;
        /* A larger key rules out the middle and everything after it. */
        else end = middle;
    }
    /* The caller can still use the ordinary question mark. */
    return NULL;
}
```

</details>

### [`music_put`](../src/lib/music_text.c#L302)

With three bytes left there is space for A and a terminator. A three-byte kanji would consume the terminator too, so the caller stops before writing it.

<details>
<summary>Read the full function</summary>

```c
size_t music_put(char *out, size_t space, unsigned int code) {
    /* A lone UTF-16 half, control or character above our font's range
     * needs one visible placeholder rather than an invalid byte string. */
    if (code < 32 || code == 127 || (code >= 0xd800 && code <= 0xdfff) || code > 0xffff) code = '?';
    size_t length = code < 128 ? 1 : code < 2048 ? 2 : 3;
    /* Leave one position for the caller's terminating zero. */
    if (length >= space) return 0;
    /* Fill from the right. The low six bits go into each 10xxxxxx byte.
     * A one-byte letter skips this loop entirely. */
    for (size_t i = length - 1; i > 0; --i) {
        out[i] = 0x80 | (code & 63);
        code >>= 6;
    }
    out[0] = code | (length == 3 ? 0xe0 : length == 2 ? 0xc0 : 0);
    /* The next letter begins immediately after these bytes. */
    return length;
}
```

</details>

### [`music_next`](../src/lib/music_text.c#L332)

Read E3 82 A2 as one letter. The caller advances three positions. Remove A2 and the reader consumes only the broken lead, so it never reads past the buffer.

<details>
<summary>Read the full function</summary>

```c
int music_next(const char *text, size_t size, size_t *pos) {
    unsigned char lead = text[(*pos)++]; /* Always advance past the first byte. */
    /* ASCII carries its entire number in one byte. */
    if (lead < 128) return lead;
    /* Reject stray continuation bytes and impossible starting values. */
    if (lead < 0xc2 || lead > 0xf4) return -1;
    size_t count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
    /* A fixed-size tag read may have stopped inside this letter. */
    if (count > size - *pos) return -1;
    unsigned int code = lead & (63 >> count); /* Five, four or three payload bits. */
    /* Inspect the promised bytes before committing the new position. */
    for (size_t i = 0; i < count; ++i) {
        unsigned char part = text[*pos + i];
        /* A new start byte belongs to the next character. */
        if ((part & 0xc0) != 0x80) return -1;
        code = (code << 6) | (part & 63);
    }
    /* Reject overlong spellings, UTF-16 halves and values beyond Unicode. */
    if ((count == 2 && code < 2048) || (count == 3 && code < 65536) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return -1;
    *pos += count;
    /* Every byte in this character now belongs to the same number. */
    return (int)code;
}
```

</details>

### [`music_filename`](../src/lib/music_text.c#L369)

The two bytes 83 41 belong together in ア. On an emulator the name is already UTF-8. Try both inputs to see why opening the file must use the original name.

<details>
<summary>Read the full function</summary>

```c
void music_filename(char *out, size_t capacity, const char *name, size_t size) {
    size_t pos = 0, used = 0;
    /* Ordinary Latin filenames take the common path. Skip both
     * conversion passes when the entire label is plain ASCII. */
    while (pos < size && (unsigned char)name[pos] < 128) ++pos;
    /* The first byte past this copy is always available for zero. */
    if (pos == size) {
        size_t take = size < capacity ? size : capacity - 1;
        memcpy(out, name, take);
        out[take] = 0;
        return; /* No multi-byte characters to split. */
    }
    int utf8 = 1;
    /* Stop on the first invalid sequence. All bytes must agree on one encoding. */
    while (pos < size) {
        /* Use the PSP table for the entire name on failure. */
        if (music_next(name, size, &pos) < 0) {
            utf8 = 0;
            break;
        }
    }
    pos = 0;
    /* Translate one character per pass until the name or output space ends. */
    while (pos < size) {
        unsigned int code = (unsigned char)name[pos];
        /* UTF-8 was checked above. Ordinary digits need no table lookup. */
        if (utf8) code = music_next(name, size, &pos);
        /* Shift JIS shares ASCII and uses two bytes for full-width letters. */
        else {
            ++pos;
            /* Only legal lead bytes can consume a second filename byte. */
            if ((code >= 0x81 && code <= 0x9f) || (code >= 0xe0 && code <= 0xef)) {
                unsigned int pair = code << 8;
                /* An incomplete last pair will miss the lookup safely. */
                if (pos < size) pair |= (unsigned char)name[pos++];
                const unsigned short *letter = find_letter(music_font, PAIR, pair);
                code = letter ? *letter : '?';
            }
            /* Half-width kana are outside this first font. */
            else if (code >= 128) code = '?';
        }
        size_t added = music_put(out + used, capacity - used, code);
        /* The output must end on the last complete character. */
        if (!added) break;
        used += added;
    }
    out[used] = 0;
}
```

</details>

### [`music_prefix`](../src/lib/music_text.c#L428)

The number of bytes in a label can exceed the number of steps it takes to draw. With three steps A勇 fits, so copy four bytes to the next output line.

<details>
<summary>Read the full function</summary>

```c
size_t music_prefix(const char *text, int cells) {
    size_t size = strlen(text), pos = 0;
    /* Every accepted character consumes at least one step. */
    while (pos < size && cells > 0) {
        size_t start = pos;
        int code = music_next(text, size, &pos);
        int width = code >= 128 && music_bitmap(code) ? 2 : 1;
        /* The next line starts with the whole character that failed to fit. */
        if (width > cells) return start;
        cells -= width;
    }
    /* A short line reaches its terminator without losing any bytes. */
    return pos;
}
```

</details>

### [`music_bitmap`](../src/lib/music_text.c#L283)

Skip 6,879 pairs of numbers to reach the first drawing. A hit returns fourteen rows that the caller may read for the rest of the run.

<details>
<summary>Read the full function</summary>

```c
const unsigned short *music_bitmap(unsigned int code) {
    /* Avoid even forming an offset from NULL when the file is absent. */
    if (!music_font) return NULL;
    /* Skip the translation pairs. Only the second table contains dots. */
    return find_letter(music_font + LETTERS * PAIR, PICTURE, code);
}
```

</details>

### [`music_region`](../src/lib/graphics/framebuffer.c#L1347)

The first loaded character goes to (128, 0). Slot 81 starts the lower left at (0, 128). Both avoid the original small letters at the top left.

<details>
<summary>Read the full function</summary>

```c
static TextureRegion music_region(unsigned int code, const unsigned short *rows) {
	int slot = 0;
	/* A short linear search visits only characters that are already visible
	 * or were used earlier. Reaching occupied gives the next free slot. */
	while (slot < occupied && letters[slot] != code) ++slot;
	int quadrant = 1 + slot / 81; /* Skip the SDK letters in quadrant zero. */
	int x = (quadrant % 2) * 128 + (slot % 9) * MUSIC_SIDE;
	int y = (quadrant / 2) * 128 + (slot % 81 / 9) * MUSIC_SIDE;
	/* A hit already has white dots in RAM and needs no new writes. */
	if (slot == occupied) {
		letters[occupied++] = code;
		/* Step down one atlas row per source word. The first row starts
		 * at y and the fourteenth ends just before y + MUSIC_SIDE. */
		for (int row = 0; row < MUSIC_SIDE; ++row) {
			unsigned short *pixels = font + (y + row) * FONT_SIDE + x;
			/* The leftmost pixel is bit 15. Clear absent dots too because
			 * this slot may still contain an earlier character's strokes. */
			for (int column = 0; column < MUSIC_SIDE; ++column)
				pixels[column] = rows[row] & (0x8000 >> column) ? 0xffff : 0;
		}
		/* Each row begins one page stride later. Publish the touched
		 * span before asking the graphics chip to sample the new dots. */
		sceKernelDcacheWritebackRange(font + y * FONT_SIDE + x,
		                             ((MUSIC_SIDE - 1) * FONT_SIDE + MUSIC_SIDE) * sizeof(*font));
	}
	/* The rectangle borrows the same texture as the Latin letters. */
	return (TextureRegion){&font_page, x, y, MUSIC_SIDE, MUSIC_SIDE};
}
```

</details>

### [`framebuffer_music`](../src/lib/graphics/framebuffer.c#L1391)

At screen x = 60, the five letters in "07 - " take 35 pixels. The first kana starts at x = 95 and the next at x = 109. If the atlas might run out, wait for earlier graphics reads before using slot zero again.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_music(int x, int y, const char *text, int cells, unsigned int color, int bold) {
	int available = (PSP_SCREEN_WIDTH - x - 1 - bold) / GLYPH_STEP;
	/* The last small letter is one pixel wider than its advance. */
	if (cells > available) cells = available;
	size_t length = music_prefix(text, cells);
	/* Empty labels need no space in the GPU command list. */
	if (!length) return;
	size_t latin = 0;
	/* Stop as soon as this line needs the multi-byte reader. */
	while (latin < length && (unsigned char)text[latin] < 128) ++latin;
	/* Keep the existing look and batching for English song titles. */
	if (latin == length) {
		char line[PSP_SCREEN_WIDTH / GLYPH_STEP + 1];
		memcpy(line, text, length);
		line[length] = 0;
		framebuffer_text(x, y, line, color);
		/* Only the main song title requests a heavier stroke. */
		if (bold) framebuffer_text(x + 1, y, line, color);
		return; /* No Japanese slots were needed. */
	}
	/* In the worst case each pair of steps adds a new character. Finish
	 * earlier GPU reads before recycling any rectangle, without swapping. */
	if (occupied + cells / 2 > MUSIC_SLOTS) {
		finish_list();
		framebuffer_begin_frame();
		occupied = 0;
	}
	reserve_draw();
	bind_page(&font_page);
	/* Even all narrow characters need at most two corners per step. */
	SpriteVertex *vertices = sceGuGetMemory(2 * cells * sizeof(SpriteVertex));
	int count = 0, before = occupied;
	size_t pos = 0;
	/* Consume one complete character per sprite, stopping at the measured end. */
	while (pos < length) {
		size_t start = pos;
		int code = music_next(text, length, &pos);
		const unsigned short *rows = code >= 128 ? music_bitmap(code) : NULL;
		TextureRegion glyph;
		/* A fourteen-pixel character extends three pixels above and below
		 * the eight-pixel letters on the same line. */
		if (rows) {
			glyph = music_region(code, rows);
			write_sprite(vertices + count, x, y - 3, &glyph);
			x += MUSIC_SIDE;
		} else {
			/* A lone byte can be an SDK accent from a translated footer.
			 * A valid but unavailable Unicode character gets one question mark. */
			int cell = code < 0 ? (unsigned char)text[start] : code < 128 ? code : '?';
			glyph = (TextureRegion){&font_page, cell % 16 * 8, cell / 16 * 8, 8, 8};
			write_sprite(vertices + count, x, y, &glyph);
			x += GLYPH_STEP;
		}
		count += 2;
	}
	/* Forget old samples only when we published new dots to this page. */
	if (occupied != before) sceGuTexFlush();
	sceGuColor(color);
	sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, count, NULL, vertices);
}
```

</details>

### [`checkJapanese`](../tests/ppsspp-navigation.mjs#L2352)

A screenshot can contain a perfectly visible but incorrect character. Compare each of the 196 dots against the expected drawing, allowing the selected row to reverse the colors.

<details>
<summary>Read the full function</summary>

```js
async function checkJapanese() {
    await request('input.buttons.send', {buttons: {select: false}});
    await press('right');
    const base = process.argv[2];
    const mode = process.argv[3];
    const file = base + '/language/fonts/shinonome14.bin';
    const initial = mode === 'japanese';
    const late = mode === 'japanese-tags';
    if (initial) {
        await capture('jpBrowse', null);
        for (const key of ['start', 'down', 'cross']) await press(key);
        await capture('jpInfo', null);
        await press('start');
    } else if (late) {
        // At this point even the song rows are Latin. A premature font
        // request would already have failed and cannot retry this launch.
        assert.ok(!existsSync(file));
        copyFileSync(base + '/late.bin', file);
    }
    await press('cross');
    await openPlayerFromBrowse();
    const title = mode + '-title';
    await capture(title, null, 'progress');
    const first = outputs().length;
    assert.ok(first > 10);
    if (!initial && !late) {
        // Missing and damaged files give the same two ordinary question
        // marks. The title must differ from the valid Japanese picture.
        const fallback = execFileSync('magick', [base + '/' + title + '.png',
            '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
        const good = execFileSync('magick', [base + '/japanese-tags-title.png',
            '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
        assert.ok(!fallback.equals(good));
        if (mode === 'japanese-broken') {
            const missing = execFileSync('magick', [base + '/japanese-missing-title.png',
                '-crop', '28x14+208+69', '-depth', '8', 'rgb:-']);
            assert.ok(fallback.equals(missing));
        }
        console.log('PASS', mode, 'fallback while playing');
        return;
    }
    // Keep the in-memory table available when switching to another song.
    if (late) unlinkSync(file);
    await press('right');
    await delay(450);
    const next = mode + '-next';
    await capture(next, null, 'progress');
    assert.ok(outputs().length > first);
    const font = readFileSync(new URL('../src/fonts/shinonome14.bin', import.meta.url));
    // Derive expected masks from the actual 14 rows, independent of color.
    for (const [screen, x, y, label] of [
        ['jpBrowse', 95, 54, '勇者'], ['jpBrowse', 95, 74, 'アイドル'],
        ['jpInfo', 209, 81, '勇者'], ['jpInfo', 209, 105, '歌手'],
        [title, 208, 69, '勇者'], [title, 208, 92, '歌手'],
        [title, 208, 111, '音楽'], [next, 208, 69, 'アイドル']
    ]) {
        if (!initial && screen.startsWith('jp')) continue;
        const image = execFileSync('magick', [base + '/' + screen + '.png',
            '-depth', '8', 'rgb:-']);
        const paper = image.readUIntBE((y * 480 + x - 1) * 3, 3);
        for (let i = 0; i < label.length; ++i) {
            let pos = 6879 * 4;
            while (font.readUInt16LE(pos) !== label.charCodeAt(i)) pos += 30;
            for (let row = 0; row < 14; ++row) {
                const dots = font.readUInt16LE(pos + 2 + row * 2);
                for (let col = 0; col < 14; ++col) {
                    const pixel = ((y + row) * 480 + x + 14 * i + col) * 3;
                    assert.equal(image.readUIntBE(pixel, 3) !== paper, !!(dots & (0x8000 >> col)),
                        screen + ' ' + label[i] + ' at ' + col + ',' + row);
                }
            }
        }
    }
    console.log('PASS Japanese titles, artist, album and filenames while playing both tag versions');
}
```

</details>

### [`read_music_font`](../src/lib/music_text.c#L164)

Try shortening the pack by one byte. Both tables still fit but the final four-byte check cannot finish. The worker closes the file and gives the entire allocation back.

<details>
<summary>Read the full function</summary>

```c
static unsigned short *read_music_font(void) {
    FILE *file = fopen(FONT_PATH, "rb");
    /* A listener who only installed the player can still play the music. */
    if (!file) return NULL;
    const size_t bytes = LETTERS * (PAIR + PICTURE) * sizeof(unsigned short);
    unsigned short *table = malloc(bytes); /* One block for both searches. */
    /* A partial table is private until every lookup and checksum has passed. */
    int valid = table && check_tables(file, table);
    fclose(file);
    /* Main may publish both tables together after this job completes. */
    if (valid) return table;
    free(table);
    /* A damaged font is optional. No title or audio request has failed. */
    return NULL;
}
```

</details>

### [`music_font_prepare`](../src/lib/music_text.c#L191)

Try the folder Album, the file 01.mp3 and the title 勇者 in that order. Only the title asks for the pack. If it is missing, checking another title skips the failed open until the player restarts.

<details>
<summary>Read the full function</summary>

```c
int music_font_prepare(const char *name) {
    /* A failed load is retried on the next launch, never on every row. */
    if (attempted) return 1;
    size_t size = strlen(name), pos = 0;
    /* Each UTF-8 read advances by at least one byte. An invalid sequence
     * switches the entire name to the same PSP interpretation as music_filename. */
    while (pos < size) {
        int code = music_next(name, size, &pos);
        /* A malformed UTF-8 name can be perfectly valid Shift JIS.
         * Look for a possible two-byte character, ignoring ordinary ASCII. */
        if (code < 0) {
            /* Recheck from the beginning. Neither byte may cross the end. */
            for (size_t i = 0; i + 1 < size; ++i) {
                unsigned char lead = name[i], trail = name[i + 1];
                /* The seven-bit DEL code is a hole in the trail ranges. */
                if (((lead >= 0x81 && lead <= 0x9f) || (lead >= 0xe0 && lead <= 0xef)) &&
                    trail >= 0x40 && trail <= 0xfc && trail != 0x7f) goto needed;
            }
            /* No pair that the Japanese filename lookup could use. */
            return 0;
        }
        /* These ranges include kana, kanji, Japanese punctuation, full-width
         * symbols and the Greek and Cyrillic letters in JIS X 0208. Skip
         * Latin text and emoji which this pack cannot supply. */
        if ((code >= 0x370 && code <= 0x4ff) || (code >= 0x2100 && code <= 0x30ff) ||
            (code >= 0x4e00 && code <= 0x9fff) || (code >= 0xff01 && code <= 0xffef)) goto needed;
    }
    /* No candidate in this label. A later row can still request the pack. */
    return 0;

needed:
    attempted = 1;
    pending = read_music_font();
    /* Drawing continues with the old table until the job signals DONE. */
    return 1;
}
```

</details>

### [`music_font_publish`](../src/lib/music_text.c#L236)

If the worker finishes while main is measuring a title, the same font must remain available for drawing it. Once the reply arrives, main can safely give both operations the new table together.

<details>
<summary>Read the full function</summary>

```c
void music_font_publish(void) {
    /* Most jobs bring no font. Keep any table already used by the screen. */
    if (!pending) return;
    music_font = pending;
    pending = NULL;
}
```

</details>
