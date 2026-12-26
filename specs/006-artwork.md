# 006 · From a folder image to a PSP texture

[Function index](functions/README.md) · [Measured costs](004-mvp-alignment.md#step-6-evidence) · [Playback tests](003-playback-tests.md#folder-artwork)

## When do we decode again?

Follow a song in a folder with a 1200 × 1200 JPEG. The file worker
owns one finished picture and the name of the folder it belongs to.
The GE draws that picture on demand without opening the JPEG.

```mermaid
flowchart TB
    request["Song opens and tags are read"] --> hit{"Finished picture for this folder?"}
    hit -->|Yes| use["Reuse the same picture address"]
    hit -->|No| clear["Forget the previous folder name"]
    clear --> candidate{"Usable cover file?"}
    candidate -->|"JPEG example"| reduce["1200 × 1200 → 300 × 300 during decode"]
    candidate -->|"PNG up to 512 per side"| sample["Sample the center into 168 × 168 pixels"]
    reduce --> sample
    sample --> store["Publish one 256 × 256 RGB565 page in RAM"]
    store --> use
    use --> draw["GE draws at LCD position 19, 47"]
    candidate -->|"All candidates failed"| fallback["Show the placeholder and keep playback running"]
```

The arrows describe a request that stays current. A cancelled request
can finish reading, but main discards its reply. A folder change can
replace the single cached picture. Restarting the player loses the cache.
The planned disk cache belongs under the application directory. No
generated files go into the music folder.

## Read this path first

How can the old cover stay visible while the player starts making a
new one? There are two copies serving different purposes. The finished
screen is already in video memory, where the LCD reads it. The original
picture used to draw that screen lives in ordinary memory. Once the
[graphics chip finishes drawing](functions/framebuffer.md#finish_list),
we can change the original without changing the picture on the LCD.

1. On a skip, [play_track](002-folder-playback.md#play_track) keeps the
   last complete labels and folder picture visible while the file thread
   prepares the next record. On a folder change it calls
   [track_info_defaults](003-now-playing.md#track_info_defaults) to
   release the old picture. A frame drawn while the new folder's picture
   is loading can show the placeholder.
2. [file_thread](005-file-worker.md#file_thread) receives the full song path.
   [track_info_load](003-now-playing.md#track_info_load) reads the text
   from the song and tells [cover_load](#cover_load) which folder to
   search. Reading the title cannot move the audio thread's place in the
   song because the two threads open the file separately.
3. If the complete picture for this folder is still in memory, reuse it.
   Otherwise try `cover.jpg`, `cover.jpeg` and `cover.png` in that order.
   The first byte selects a decoder. Large JPEGs are reduced during
   decoding. PNG keeps its 512-pixel limit on each edge.
4. The image reader gives us one row at a time. We keep the pixels needed
   for the visible square and store each color in two bytes. The
   [two sizes in cover.h](../src/audio/cover.h) are 168 for the square
   the listener sees and 256 for the space reserved along each edge.
5. The processor can keep recent changes in its own fast memory, the
   cache. The worker copies those changes back to the memory the graphics
   chip reads, then tells main it is done. If the listener is still on
   that song, [draw_cover](003-now-playing.md#draw_cover) places the
   picture 19 pixels from the left and 47 from the top of the LCD.

## Large folder JPEGs

For a 1200 × 1200 album cover, follow the divisor in
[decode_jpeg](#decode_jpeg). At 1 the row is too wide. At 2 it still
contains 600 pixels. At 4 it contains 300, so the existing row buffer
fits. Sampling those rows gives the same 168 × 168 display size as before.
The file worker reads the original once for the current album. It opens
files with `rb` and creates nothing in the music folder. Changing albums
can replace the texture. A restart clears it. Future persistent entries
belong under the application’s [cache/artwork/](architecture.md#album-artwork-cache).

Single-pass JPEGs can be up to 4096 pixels per edge. At the largest
supported reduction of eight, a 4097-pixel row would still require 513
pixels. The final dimension check protects the 2048-byte row buffer
even if a decoder returns a different size.

A progressive JPEG builds detail across several scans. Its intermediate
numbers, called coefficients, still describe the original image. We round
each edge up to a multiple of 32 for possible block padding and count
each color channel at full size. For three channels at 1200 × 1200 this
estimates 1216 × 1216 × 3 × 2 = 8,871,936 bytes. The 9 MiB check admits
that image and rejects a three-channel 1600 × 1600 progressive image.
The 10 MiB library hint includes headroom. It neither reserves that memory
on startup nor guarantees a total peak. The 128 KiB texture stays fixed.

## What the pointers mean

The page reserves 256 × 256 × 2 = 131,072 bytes. Its visible region uses
168 × 168 × 2 = 56,448 bytes. Padding remains at the end of every row.
To find output column 10 on row 1, start 256 texels into the page and add
10. The result is index 266, or byte offset 532. The GE needs the page
stride to perform the same calculation.

Three objects have different lifetimes. The row exists only during the
decoder call. The pixel array lives throughout the program, but its
contents can change on a new request. The static region describes where
to look in that array. Copying a region pointer never copies the pixels.
The folder name is a cache key. Editing the image in place requires a
different folder selection or a restart to see the change.

## Functions in reading order
### [`cover_load`](../src/audio/cover.c#L552)

The folder name written in cover_folder is our promise that every visible
pixel belongs to that folder. Suppose we start replacing album A with B and
the read fails halfway. The memory now contains pieces of both. Erasing A's
name before the first write makes sure neither album can claim that
half-written picture.

Try cover.jpg, then cover.jpeg, then cover.png. Only a successful read earns a new folder
name. The next song in that folder can use the same picture immediately.
Replacing the file on disk while staying in that folder will not change the
picture until we load it again.

<details>
<summary>Read the full function</summary>

```c
const TextureRegion *cover_load(const char *folder, const atomic_uint *cancelled) {
    /* If the listener has moved on, even a ready picture would answer the
     * wrong request. We need only the cancellation number itself, so an
     * atomic read with memory_order_relaxed is sufficient. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
    /* A successful decode is the only way to publish a folder name.
     *
     *   Song 2 in A → key A → reuse the finished pixels
     *   Song 1 in B → key A → clear key → try B → publish B on success
     *                                           → leave empty on failure
     *
     * With no key, partial rows from a failed attempt cannot be a hit. */
    if (!strcmp(folder, cover_folder)) return &cover_region;
    cover_folder[0] = 0;
    /* In const char *const, the first const protects the letters, and the
     * second protects the address of each name. The separate writable
     * path array combines the folder and one name at a time. */
    static const char *const names[] = {"cover.jpg", "cover.jpeg", "cover.png"};
    char path[MP3_PATH_SIZE];
    /* Divide the array's byte size by one element's size to count
     * candidates. Try JPEG first. A missing or unusable candidate advances
     * i to the next filename. */
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        /* Reject truncation and skip absent candidates. Avoid opening a
         * second file after cancellation, even if the first read failed. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;
        int length = snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
        /* snprintf reports the length it wanted, excluding the terminator.
         * A result equal to the capacity would lose that terminator or
         * part of the name. */
        if (length < 0 || (size_t)length >= sizeof(path)) continue;
        FILE *file = fopen(path, "rb");
        /* A missing file is ordinary. Continue to the next candidate
         * without trying to read a NULL stream. */
        if (!file) continue;

        /* Read one byte to decide which library to try. Put the byte back
         * with ungetc() because the library expects to start at the
         * beginning. This also allows a PNG mistakenly named cover.jpg to
         * work. */
        int first = fgetc(file);
        int complete = 0;
        /* An empty file or failed pushback leaves no usable signature.
         * Keep complete at zero in either case. */
        if (first != EOF && ungetc(first, file) != EOF) {
            /* These leading bytes select a parser. The parser still
             * validates the full file, so a matching first byte alone
             * cannot approve a cover. */
            if (first == 0xff) complete = decode_jpeg(file, cancelled);
            /* A PNG begins with 0x89. Any other signature keeps complete
             * at zero and takes the fallback path below. */
            else if (first == 0x89) complete = decode_png(file, cancelled);
        }
        fclose(file);
        /* Failure may have written some rows. Keep the key empty and let
         * the next candidate replace them. */
        if (!complete) continue;
        /* A request can be superseded during the final library call. In
         * that case return before advertising the new page. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) return NULL;

        /* The processor may still have the newest colors in its own
         * cache. Write them back to main memory so the graphics chip sees
         * them too. Include the unused end of each row in this byte
         * count, because the next row starts 256 colors later. */
        sceKernelDcacheWritebackRange(pixels, COVER_TEXTURE_SIZE * COVER_SIZE * sizeof(*pixels));
        strcpy(cover_folder, folder);
        /* The caller receives just the description of the visible crop. No
         * texture bytes are copied here. */
        return &cover_region;
    }
    /* All filenames were tried. A NULL region tells draw_cover() to
     * paint its placeholder. */
    return NULL;
}
```

</details>

### [`prepare_crop`](../src/audio/cover.c#L100)

Imagine a 240 by 168 photo. The largest square we can take is 168 pixels
wide. That leaves 72 columns to remove. Taking 36 off each side keeps the
center. Output column 0 reads original column 36, and column 167 reads
column 203.

We only need to calculate these positions once. Store them in x and y so the
row reader can look up a position without repeating the divisions for every
pixel.

<details>
<summary>Read the full function</summary>

```c
static void prepare_crop(Crop *crop, unsigned int width, unsigned int height) {
    /* Here width and height describe what the decoder returns. For
     * 240 × 168 there is no vertical margin. Right edges are exclusive.
     *
     *     0     36                   204    240
     *     ┌──────┬────────────────────┬──────┐
     *     │ skip │  keep 168 columns  │ skip │
     *     │  36  │    36 ... 203      │  36  │
     *     └──────┴────────────────────┴──────┘
     *            ↓                    ↓
     *         output 0          stop before 168
     *
     * A tall cover has the same margins above and below instead. */
    /* Choose the shorter side so the square never reaches past either
     * edge. Integer division drops a fraction. If we need to remove an
     * odd number of columns, the extra one comes off the right. */
    unsigned int side = width < height ? width : height;
    /* Count from output position 0 to 167. First find how far that
     * position lies inside the square. For a 336-pixel square each step
     * advances by two original pixels. Then add the margin we skipped on
     * the left or top. */
    for (unsigned int i = 0; i < COVER_SIZE; ++i) {
        unsigned int offset = i * side / COVER_SIZE;
        crop->x[i] = (width - side) / 2 + offset;
        crop->y[i] = (height - side) / 2 + offset;
    }
    crop->next = 0;
}
```

</details>

### [`sample_row`](../src/audio/cover.c#L185)

Suppose the source is only two pixels tall. To fill 168 rows, the screen
needs the first source row 84 times. A single if would fill only one. The
while loop writes all 84 before the decoder replaces row with the second
source row. When shrinking a large image some source rows are never needed,
and this loop runs zero times.

An interlaced PNG supplies its picture in stages, called passes. Each pass
fills only some positions. For such a file the two continue statements
protect the colors that belong to a different pass.

<details>
<summary>Read the full function</summary>

```c
static void sample_row(Crop *crop, const unsigned char *row, unsigned int y,
                       int channels, int pass) {
    /* next is the first row still missing from the finished square. Check
     * it is below 168 before looking it up. If it wants this source row
     * y, fill it and check again. Once it wants a later y, return to the
     * decoder for more data. */
    while (crop->next < COVER_SIZE && crop->y[crop->next] == y) {
        /* Use next before incrementing it. Row 1 begins at slot 256, even
         * though we draw only 168 colors from row 0. Move next forward
         * here so a continue also makes progress. */
        unsigned short *dest = pixels + crop->next++ * COVER_TEXTURE_SIZE;
        /* A pass of -1 means every position is available. For an
         * interlaced file, skip an entire row when this pass has no
         * colors for it. */
        if (pass >= 0 && !PNG_ROW_IN_INTERLACE_PASS(y, pass)) continue;
        /* Stop at the crop edge. The unused 88 texels at the right of each
         * stored row never appear on screen. */
        for (int i = 0; i < COVER_SIZE; ++i) {
            unsigned int x = crop->x[i];
            /* Adam7 also splits columns. Ignore any byte left over from an
             * earlier row until this pass supplies the requested x. */
            if (pass >= 0 && !PNG_COL_IN_INTERLACE_PASS(x, pass)) continue;
            /* Column x begins x times channels bytes into the source row.
             * For example the third RGB pixel starts at byte 6. Put the
             * converted color in column i of our destination. */
            dest[i] = cover_pixel(row + x * channels, channels);
        }
    }
}
```

</details>

### [`cover_pixel`](../src/audio/cover.c#L145)

A PNG can say how much of the background shows through a pixel. That fourth
value is called alpha. Our final picture has room for only red, green and
blue, so we work out how the pixel would look on white first.
Half-transparent red becomes pink.

The PSP format here is RGB565. The digits tell us how the 16 available bits
are shared. Red gets five, green gets six and blue gets five. Each shift
below moves one color into its place in that single number.

<details>
<summary>Read the full function</summary>

```c
static unsigned short cover_pixel(const unsigned char *p, int channels) {
    unsigned int red = p[0], green = p[1], blue = p[2];
    /* The fourth byte exists only when channels is four. Test that first.
     * An alpha of 255 means entirely visible, so those colors stay as
     * they are. */
    if (channels == 4 && p[3] != 255) {
        unsigned int alpha = p[3];
        /* For each color, 255 minus its value is how far it is from
         * white. Keep only the fraction given by alpha, then subtract
         * that distance from white. Adding 127 before dividing by 255
         * rounds to the nearest whole number. */
        red = 255 - ((255 - red) * alpha + 127) / 255;
        green = 255 - ((255 - green) * alpha + 127) / 255;
        blue = 255 - ((255 - blue) * alpha + 127) / 255;
    }
    /* Shifting right drops low precision bits. Shift the remaining green
     * bits left by five and blue by eleven so the three fields occupy
     * disjoint parts of one 16-bit word. */
    return (red >> 3) | ((green >> 2) << 5) | ((blue >> 3) << 11);
}
```

</details>

### [`jpeg_progress`](../src/audio/cover.c#L252)

Suppose you switch albums while the file worker is still reading the
first picture. A progressive JPEG may need several passes before the
first output row arrives. During these passes libjpeg calls this function.
It checks the same cancellation flag that the normal row loop checks.
If the listener has moved on, [jpeg_error](#jpeg_error) jumps to cleanup.
The worker discards the partial result and can move to the newer album.

<details>
<summary>Read the full function</summary>

```c
static void jpeg_progress(j_common_ptr codec) {
    const atomic_uint *cancelled = codec->client_data;
    /* A value of one means the worker has a newer request or is exiting.
     * Otherwise return normally and let the decoder continue this pass. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) jpeg_error(codec);
}
```

</details>

### [`decode_jpeg`](../src/audio/cover.c#L312)

Check the original dimensions, estimate the extra storage for multi-scan
images and select the smallest reduction that fits the row buffer.
For a [1200-pixel cover](#large-folder-jpegs) this is one quarter size.
The [progress callback](#jpeg_progress) lets a new album interrupt a
long first pass. On an error the decoder releases its memory and the
caller can try another file. A truncated JPEG can yield convincing colors,
so finish the stream and check for warnings before publishing the result.

<details>
<summary>Read the full function</summary>

```c
static int decode_jpeg(FILE *file, const atomic_uint *cancelled) {
    /* Start with the library's usual error handling, then replace just
     * the function it calls for fatal errors. errors must stay in scope
     * while the decoder might use it. */
    struct jpeg_error_mgr errors;
    jpeg.err = jpeg_std_error(&errors);
    errors.error_exit = jpeg_error;
    /* On the first visit setjmp returns zero. A fatal library error
     * returns here a second time with a nonzero value, bypassing the
     * unfinished read. */
    if (setjmp(jpeg_failure)) {
        jpeg_destroy_decompress(&jpeg);
        /* The caller still owns the file. Report failure so it can close
         * the stream and consider a PNG in the same folder. */
        return 0;
    }
    jpeg_create_decompress(&jpeg);
    jpeg.mem->max_memory_to_use = JPEG_MEMORY_LIMIT;
    jpeg_stdio_src(&jpeg, file);
    /* A JPEG larger than 4096 on either edge would exceed our row limit
     * even at one eighth size. Reject it before allocating image data. */
    if (jpeg_read_header(&jpeg, TRUE) != JPEG_HEADER_OK ||
        jpeg.image_width > JPEG_SOURCE_LIMIT || jpeg.image_height > JPEG_SOURCE_LIMIT ||
        atomic_load_explicit(cancelled, memory_order_relaxed)) goto failed;

    /* Multiple scans build a picture in stages. The decoder keeps blocks
     * of numbers called coefficients until it has all the stages. A normal
     * single-pass JPEG can be read row by row without that extra storage. */
    if (jpeg_has_multiple_scans(&jpeg)) {
        /* Count every color channel at full resolution to be conservative.
         * JPEG groups at most four 8-pixel blocks along each edge, so round
         * both edges up to 32. A 1200-pixel side becomes 1216. The earlier
         * 4096 limit keeps this multiplication within a PSP integer. */
        size_t width = (jpeg.image_width + 31) & ~31u;
        size_t height = (jpeg.image_height + 31) & ~31u;
        size_t bytes = width * height * jpeg.num_components * sizeof(JCOEF);
        /* Leave memory for the playing song. A rejected picture can still
         * fall back to another file in the folder. */
        if (bytes > JPEG_COEFFICIENT_LIMIT) goto failed;
    }

    /* Start with a scale of 1/1 so smaller files keep their original rows. */
    jpeg.scale_num = 1;
    jpeg.scale_denom = 1;
    /* Trace a 1200 × 1200 cover through the row decoder.
     *
     *   divisor 1      2       4
     *   width 1200 → 600 → 300     fits the 512-pixel limit
     *                        ↓
     *                  one row at a time
     *                        ↓
     *                  168 × 168 crop → 256 × 256 page in RAM
     *
     * These are candidate widths. Only the chosen size is decoded.
     * Reducing the output does not remove the separate working space
     * a progressive image needed in the check above. */
    /* Double the divisor until both edges fit. For 1200, dividing by
     * two still gives 600. Four gives 300. Compare before division so
     * a 513-pixel edge never rounds down to the allowed 512. */
    while (jpeg.image_width > DECODE_LIMIT * jpeg.scale_denom ||
           jpeg.image_height > DECODE_LIMIT * jpeg.scale_denom) {
        jpeg.scale_denom *= 2;
    }
    /* libjpeg calls this local monitor during long reads. Its generic
     * data pointer carries the worker's flag, which we only read. Both
     * stay valid until jpeg_destroy_decompress releases this decoder. */
    struct jpeg_progress_mgr progress = {.progress_monitor = jpeg_progress};
    jpeg.client_data = (void *)cancelled;
    jpeg.progress = &progress;

    /* A gray JPEG can repeat the brightness in all three colors. CMYK and
     * YCCK are two ways to store printer colors. Ask for the four ink
     * values in both cases and convert them below. */
    int cmyk = jpeg.jpeg_color_space == JCS_CMYK || jpeg.jpeg_color_space == JCS_YCCK;
    jpeg.out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
    /* Check the actual output before allowing the first row write. This
     * also protects the fixed buffer if a decoder cannot honor the scale. */
    if (!jpeg_start_decompress(&jpeg) || jpeg.output_width > DECODE_LIMIT ||
        jpeg.output_height > DECODE_LIMIT || jpeg.output_components != (cmyk ? 4 : 3)) goto failed;
    Crop crop;
    prepare_crop(&crop, jpeg.output_width, jpeg.output_height);
    /* unsigned char row holds the actual bytes. line points to its first
     * byte. libjpeg expects an array of pointers, one per line requested.
     * Giving it &line for a single line satisfies that interface with no
     * second copy. */
    unsigned char row[ROW_BYTES];
    JSAMPROW line = row;
    /* Each successful read advances output_scanline by one. Stop at the
     * declared height even if no later row contributes to the crop. */
    while (jpeg.output_scanline < jpeg.output_height) {
        /* The read advances output_scanline, so save its old index. */
        unsigned int y = jpeg.output_scanline;
        /* The left side of || runs first. A cancellation skips the read
         * altogether. A short read also leaves the texture incomplete.
         * Both paths release the decoder below. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed) ||
            jpeg_read_scanlines(&jpeg, &line, 1) != 1) goto failed;
        /* Only four-component input needs conversion. After this point the
         * sampler can always step three bytes per JPEG pixel. */
        if (cmyk) cmyk_to_rgb(row, jpeg.output_width, jpeg.saw_Adobe_marker);
        sample_row(&crop, row, y, 3, -1);
    }
    /* libjpeg can invent data to complete a row when a file is cut short.
     * Even if it returned all rows, reject a warning so a usable PNG can
     * take its place. */
    if (!jpeg_finish_decompress(&jpeg) || errors.num_warnings) goto failed;
    jpeg_destroy_decompress(&jpeg);
    /* The decoder owns no more memory. The completed pixels still live in
     * our separate texture page. */
    return 1;

failed:
    /* Destroy also frees a decoder abandoned before the last scanline. */
    jpeg_destroy_decompress(&jpeg);
    return 0;
}
```

</details>

### [`jpeg_error`](../src/audio/cover.c#L233)

The JPEG library calls this function when it cannot continue. Its usual
response would end the program, stopping the music because of a broken
picture. Instead we go back to the recovery point installed by
decode_jpeg(). That function can clean up and let the caller try a PNG.

<details>
<summary>Read the full function</summary>

```c
static void jpeg_error(j_common_ptr codec) {
    /* The library requires this argument even though we have only one
     * active decoder. Casting to void says we intentionally ignore it.
     * longjmp makes the earlier setjmp call return 1 this time. */
    (void)codec;
    longjmp(jpeg_failure, 1);
}
```

</details>

### [`cmyk_to_rgb`](../src/audio/cover.c#L277)

Some JPEGs describe ink on paper. Their four numbers represent cyan,
magenta, yellow and black (CMYK). Cyan takes away red light, magenta takes
away green and yellow takes away blue. Black darkens all three. We estimate
how much light remains for each screen color.

The old row needs four bytes per pixel and the new row needs three. Reading
from left to right lets us reuse the same array safely. For instance, the
second input begins at byte 4 while its output starts at byte 3.

<details>
<summary>Read the full function</summary>

```c
static void cmyk_to_rgb(unsigned char *row, unsigned int width, int inverted) {
    /* Each turn reads one four-byte pixel. Save its black value before
     * changing any of the row. In an ordinary file we subtract ink from
     * 255 to find the light left over. Adobe files can store that
     * reversed value already. */
    for (unsigned int x = 0; x < width; ++x) {
        const unsigned char *p = row + 4 * x;
        unsigned int light = inverted ? p[3] : 255 - p[3];
        /* Repeat for the three screen colors. Multiplying by light
         * darkens each by the same amount of black. Dividing by 255
         * brings the answer back into the 0 to 255 range. */
        for (int i = 0; i < 3; ++i) {
            unsigned int color = inverted ? p[i] : 255 - p[i];
            row[3 * x + i] = (color * light + 127) / 255;
        }
    }
}
```

</details>

### [`decode_png`](../src/audio/cover.c#L447)

A black and white PNG might store just a brightness. Another might store a
number that means "look up this color in a table". We ask libpng to turn
both into red, green, blue and opacity. That gives every pixel a predictable
address, four bytes after its neighbor.

For an ordinary image we visit the rows once. Some files store a rough
picture first and fill gaps in later passes. This scheme is called Adam7.
Its outer loop makes seven passes. The inner loop visits the rows for one
pass. Only the positions supplied in that pass can be copied.

<details>
<summary>Read the full function</summary>

```c
static int decode_png(FILE *file, const atomic_uint *cancelled) {
    /* png keeps track of the reading process and info describes the
     * picture. Create both before saving the error recovery point so a
     * jump back still leaves us the two addresses we need to release. */
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    /* No handle exists yet. This is the only allocation failure that needs
     * no cleanup. */
    if (!png) return 0;
    png_infop info = png_create_info_struct(png);
    /* The decoder exists even if allocating its metadata failed. Let the
     * failure label release whichever objects were created. */
    if (!info) goto failed;
    /* Install the recovery point before parsing any file data. A fatal PNG
     * error jumps here and follows the same cleanup path. */
    if (setjmp(png_jmpbuf(png))) goto failed;
    png_init_io(png, file);
    /* Set the size limit before reading the header. Ignore extra
     * information such as written comments or color profiles. Keep what
     * determines the pixels, including the color table and transparency. */
    png_set_user_limits(png, DECODE_LIMIT, DECODE_LIMIT);
    png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_NEVER, NULL, -1);
    png_read_info(png, info);
    unsigned int width = png_get_image_width(png, info);
    unsigned int height = png_get_image_height(png, info);
    int type = png_get_color_type(png, info);

    /* Ask for one byte per color. Expand table entries to their colors,
     * tiny gray values to the full brightness range, and one gray value
     * to three equal red, green and blue values. */
    png_set_strip_16(png);
    png_set_expand(png);
    png_set_gray_to_rgb(png);
    /* An image may have an alpha byte for every pixel or name a special
     * color that should be transparent (tRNS). When it has neither, ask
     * libpng to add a fourth byte of 255. That means fully visible. */
    if (!(type & PNG_COLOR_MASK_ALPHA) && !png_get_valid(png, info, PNG_INFO_tRNS)) {
        png_set_add_alpha(png, 255, PNG_FILLER_AFTER);
    }
    int passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);
    /* Check the transformed layout before letting libpng write to a fixed
     * array. A single unexpectedly wide row could overwrite the worker
     * stack. */
    if (png_get_rowbytes(png, info) != width * 4 || width > DECODE_LIMIT ||
        height > DECODE_LIMIT) goto failed;

    Crop crop;
    prepare_crop(&crop, width, height);
    /* Start the scratch row at zero because an interlaced read may leave
     * some positions unchanged. Only columns from the current pass are
     * sampled. */
    unsigned char row[ROW_BYTES] = {0};
    /* Start at the top of the output for each pass because even the first
     * row can be missing colors until a later pass. passes is one for an
     * ordinary picture and seven for Adam7. */
    for (int pass = 0; pass < passes; ++pass) {
        crop.next = 0;
        /* libpng needs one call for every source row in each pass, even
         * for rows outside the crop. y resets to zero at the beginning of
         * each pass. */
        for (unsigned int y = 0; y < height; ++y) {
            /* A new request makes the partial pixels obsolete. Leave both
             * loops through one cleanup path instead of finishing another
             * pass. */
            if (atomic_load_explicit(cancelled, memory_order_relaxed)) goto failed;
            png_read_row(png, row, NULL);
            sample_row(&crop, row, y, 4, passes == 1 ? -1 : pass);
        }
    }
    /* Read through the end marker before making the page available. */
    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &info, NULL);
    /* Only a complete stream reaches this return. All requested samples
     * now belong to this image. */
    return 1;

failed:
    /* Cancellation and decoder errors leave the page unlabelled. Free the
     * library state before cover_load considers another file. */
    png_destroy_read_struct(&png, &info, NULL);
    return 0;
}
```

</details>
