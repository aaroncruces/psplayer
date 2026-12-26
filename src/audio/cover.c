/**
 * @file cover.c
 * @brief Turn a folder picture into the square cover you see on Now Playing.
 *
 * Imagine opening an album with a 1200 by 1200 JPEG. Ask the decoder for
 * a quarter of the width and height. That gives us 300 colors per row.
 * We sample the 168 colors we need from each useful row and then reuse
 * the same small buffer. Progressive JPEGs need extra working memory
 * inside the decoder even when we ask for a smaller picture.
 *
 * Start at cover_load(). It looks for a file, then decode_jpeg() or
 * decode_png() reads it. Both use prepare_crop() to work out where to look
 * in the photo and sample_row() to copy the useful pixels. The PSP graphics
 * chip later draws from that finished copy, called a texture. Opening a file
 * is never part of drawing the screen.
 *
 * Album files are read-only. We keep one finished cover in RAM and never
 * write a thumbnail beside the songs. Switching songs in the same folder can
 * reuse it. Switching folders can replace its contents. The old frame must
 * finish drawing and the screen must let go of the old cover before this
 * file thread can start changing those pixels.
 */
#include "cover.h"
#include "files/music_folder.h"
#include "mp3_player.h"

#include <pspkernel.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <jpeglib.h>
#include <png.h>

/* This is the largest row or column we sample. PNG supplies original
 * rows. JPEG can reduce each edge by up to eight before returning rows. */
#define DECODE_LIMIT 512
#define JPEG_SOURCE_LIMIT (8 * DECODE_LIMIT)
/* A row can contain four channels with one byte per channel. The decoder
 * may write at most 2,048 bytes into it. */
#define ROW_BYTES (DECODE_LIMIT * 4)
/* Multi-scan files keep intermediate numbers for the full image. Allow
 * up to 9 MiB for those numbers. Give libjpeg another MiB of headroom
 * for its allocation decisions. This setting is guidance, not a fixed
 * allocation or a hard cap on all of the library's internal memory. */
#define JPEG_COEFFICIENT_LIMIT (9L * 1024 * 1024)
#define JPEG_MEMORY_LIMIT (JPEG_COEFFICIENT_LIMIT + 1024 * 1024)

/* Reject a build that could place visible texels beyond the end of their
 * storage. The graphics chip requires power-of-two dimensions. */
_Static_assert(COVER_SIZE <= COVER_TEXTURE_SIZE, "The crop must fit the GE page.");

/* An empty cover_folder means we have no complete picture to show. The
 * worker checks the folder name fits before calling us. Its last byte
 * must have room for the zero that ends a C string. */
static char cover_folder[MUSIC_PATH_SIZE];
/* A row has 256 colors, each two bytes. With 256 rows this takes 128 KiB.
 * Start the array on a 64-byte boundary, the size of one group of bytes
 * the PSP processor keeps together in its fast local memory (the cache). */
static unsigned short pixels[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE] __attribute__((aligned(64)));
/* cover_page tells the graphics chip where the whole array lives.
 * cover_region picks the square at its top left. The drawing code
 * separately chooses where that square appears on the LCD.
 *
 *   pixels[]      |<────── 256 stored colors per row ──────>|
 *   row 0         [168 sampled colors       ][88 unused     ]
 *   row 1         [168 sampled colors       ][88 unused     ]
 *   ...           ...
 *   row 167       [168 sampled colors       ][88 unused     ]
 *
 * Row 1 begins at pixels[256], byte 512. Using pixels[168] there
 * would make the second row start in the blank end of the first. */
static const TexturePage cover_page = {
    pixels, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, TEXTURE_RGB565
};
static const TextureRegion cover_region = {&cover_page, 0, 0, COVER_SIZE, COVER_SIZE};

/** Source coordinates for the square crop. Several texels can share a row. */
typedef struct crop {
    unsigned short x[COVER_SIZE]; /**< Source column for each output column. */
    unsigned short y[COVER_SIZE]; /**< Source row for each output row. */
    unsigned int next;            /**< First destination row still needed. */
} Crop;

/**
 * @brief Work out which original pixels will fill the square on screen.
 *
 * Imagine a 240 by 168 photo. The largest square we can take is 168 pixels
 * wide. That leaves 72 columns to remove. Taking 36 off each side keeps the
 * center. Output column 0 reads original column 36, and column 167 reads
 * column 203.
 *
 * We only need to calculate these positions once. Store them in x and y so
 * the row reader can look up a position without repeating the divisions for
 * every pixel.
 *
 * @param[out] crop Arrays in which to record the original row and column numbers.
 * @param width Validated source width in pixels.
 * @param height Validated source height in pixels.
 */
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

/**
 * @brief Make one color the PSP can store in two bytes.
 *
 * A PNG can say how much of the background shows through a pixel. That
 * fourth value is called alpha. Our final picture has room for only red,
 * green and blue, so we work out how the pixel would look on white first.
 * Half-transparent red becomes pink.
 *
 * The PSP format here is RGB565. The digits tell us how the 16 available
 * bits are shared. Red gets five, green gets six and blue gets five. Each
 * shift below moves one color into its place in that single number.
 *
 * @param p Three color bytes with an optional fourth alpha byte.
 * @param channels Three for opaque JPEG, four for normalized PNG.
 * @return PSP RGB565 with red in the low five bits.
 */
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

/**
 * @brief Copy the parts of this row that the finished cover needs.
 *
 * Suppose the source is only two pixels tall. To fill 168 rows, the screen
 * needs the first source row 84 times. A single if would fill only one. The
 * while loop writes all 84 before the decoder replaces row with the second
 * source row. When shrinking a large image some source rows are never
 * needed, and this loop runs zero times.
 *
 * An interlaced PNG supplies its picture in stages, called passes. Each pass
 * fills only some positions. For such a file the two continue statements
 * protect the colors that belong to a different pass.
 *
 * @param[in,out] crop Row cursor and immutable source coordinates.
 * @param row Colors for this line. The decoder reuses this space on its next read.
 * @param y Zero-based source row.
 * @param channels Bytes per source pixel, three or four.
 * @param pass Adam7 pass from zero to six, or -1 for a complete row.
 */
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

/* setjmp saves a place in decode_jpeg() to return to if the library
 * fails. The decoder record must still be usable when we get back there.
 * Both variables live outside the function and survive that jump. This
 * works because just one file thread decodes a picture at a time. */
static struct jpeg_decompress_struct jpeg;
static jmp_buf jpeg_failure;

/**
 * @brief Bring a failed JPEG read back to our own cleanup code.
 *
 * The JPEG library calls this function when it cannot continue. Its usual
 * response would end the program, stopping the music because of a broken
 * picture. Instead we go back to the recovery point installed by
 * decode_jpeg(). That function can clean up and let the caller try a PNG.
 *
 * @param codec JPEG library data. This handler uses the saved jump location
 *        instead.
 */
static void jpeg_error(j_common_ptr codec) {
    /* The library requires this argument even though we have only one
     * active decoder. Casting to void says we intentionally ignore it.
     * longjmp makes the earlier setjmp call return 1 this time. */
    (void)codec;
    longjmp(jpeg_failure, 1);
}

/**
 * @brief Stop work on an old cover while a progressive JPEG is opening.
 *
 * Switching albums can happen before libjpeg returns even the first row.
 * Its progress callback gives us a chance to leave during those early
 * passes. Use the same cleanup path as a failed read so no unfinished
 * picture becomes the next song's cover.
 *
 * @param codec Current decoder. Its client_data borrows the worker's
 *        cancellation flag for the lifetime of this decode.
 */
static void jpeg_progress(j_common_ptr codec) {
    const atomic_uint *cancelled = codec->client_data;
    /* A value of one means the worker has a newer request or is exiting.
     * Otherwise return normally and let the decoder continue this pass. */
    if (atomic_load_explicit(cancelled, memory_order_relaxed)) jpeg_error(codec);
}

/**
 * @brief Convert a row of printer colors into the three colors of the
 *        screen.
 *
 * Some JPEGs describe ink on paper. Their four numbers represent cyan,
 * magenta, yellow and black (CMYK). Cyan takes away red light, magenta takes
 * away green and yellow takes away blue. Black darkens all three. We
 * estimate how much light remains for each screen color.
 *
 * The old row needs four bytes per pixel and the new row needs three.
 * Reading from left to right lets us reuse the same array safely. For
 * instance, the second input begins at byte 4 while its output starts at
 * byte 3.
 *
 * @param row One row of ink values. Its first bytes become the new RGB colors.
 * @param width Number of pixels in the row.
 * @param inverted Nonzero for Adobe's inverted channel convention.
 */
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

/**
 * @brief Read a JPEG one line at a time and keep the colors needed for the
 *        cover.
 *
 * The header at the start of the file tells us the size and type of the
 * image. Once we know it fits, we ask libjpeg for a row, copy the useful
 * pixels and reuse the row for the next read. The final check matters
 * because a damaged file can still produce plausible looking rows.
 *
 * A 1200-pixel JPEG is too wide for the row buffer. Let libjpeg reduce it
 * during decoding. A progressive image still needs room for detail from
 * earlier passes, so check that separately before starting the decoder.
 *
 * @param file Open stream at the first byte, closed by cover_load.
 * @param cancelled Number main changes to 1 to ask us to stop reading the picture.
 * @return 1 for a complete image, 0 after cancellation or decode failure.
 */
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

/**
 * @brief Read a PNG and give the crop code the same four values for every
 *        pixel.
 *
 * A black and white PNG might store just a brightness. Another might store a
 * number that means "look up this color in a table". We ask libpng to turn
 * both into red, green, blue and opacity. That gives every pixel a
 * predictable address, four bytes after its neighbor.
 *
 * For an ordinary image we visit the rows once. Some files store a rough
 * picture first and fill gaps in later passes. This scheme is called Adam7.
 * Its outer loop makes seven passes. The inner loop visits the rows for one
 * pass. Only the positions supplied in that pass can be copied.
 *
 * @param file Open file at its first byte. The calling function closes it.
 * @param cancelled Number checked before each row. A value of 1 asks us to stop.
 * @return 1 for a complete image, 0 for failure or cancellation.
 */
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

/**
 * @brief Find the best available cover or report that the screen needs a
 *        placeholder.
 *
 * The folder name written in cover_folder is our promise that every visible
 * pixel belongs to that folder. Suppose we start replacing album A with B
 * and the read fails halfway. The memory now contains pieces of both.
 * Erasing A's name before the first write makes sure neither album can claim
 * that half-written picture.
 *
 * We try cover.jpg, cover.jpeg and then cover.png. A complete read earns a new
 * folder name. The next song in that folder can use the same picture
 * immediately. Replacing the file on disk while staying in that folder will
 * not change the picture until we load it again.
 *
 * @param folder Nonempty folder path shorter than MUSIC_PATH_SIZE, valid for
 *        the whole call.
 * @param cancelled Address of the number main sets to 1 when a newer song
 *        takes priority or the player exits.
 * @return Address of the finished square, or NULL on cancellation or if
 *        no picture worked.
 */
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
