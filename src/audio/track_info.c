/**
 * @file
 * @brief Prepare one song's text and folder thumbnail during selection.
 *
 * The file worker owns the tag scratch and writes the unreferenced thumbnail. The
 * audio thread opens its own file handle, so reading tags here cannot move
 * the decoder's read position. See specs/003-now-playing.md.
 */
#include "track_info.h"
#include "files/music_folder.h"
#include "mp3_player.h"

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Enable just the two folder cover formats in stb_image. */
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
/* Skip HDR, floating-point output and SIMD paths on the PSP. */
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
/* Limit each input axis before scaling. A 512 by 512 RGBA result takes
 * 1 MiB in addition to temporary decoder storage. */
#define STBI_MAX_DIMENSIONS 512
/* Emit the decoder bodies here. Other files must avoid defining this macro
 * again or the linker would see duplicate definitions. */
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

/* A nonempty folder key means the last cover conversion succeeded and
 * the shared track record can borrow these pixels again. */
static char cover_folder[MUSIC_PATH_SIZE];
/* Store one 16-bit RGB565 value per thumbnail pixel in row order. The array
 * has a 64-byte aligned start and survives a return. */
static unsigned short pixels[COVER_TEXTURE_SIZE * COVER_TEXTURE_SIZE] __attribute__((aligned(64)));
/* The page survives track changes. Only its pixels are replaced. Limit
 * the sampled rectangle to the visible thumbnail within that page. */
static const TexturePage cover_page = {pixels, COVER_TEXTURE_SIZE, COVER_TEXTURE_SIZE, TEXTURE_RGB565};
static const TextureRegion cover_region = {&cover_page, 0, 0, COVER_SIZE, COVER_SIZE};

/**
 * @brief Flatten a sampled cover pixel onto white and pack it for the PSP.
 * @param p Borrowed pointer to one pixel in the decoder's byte buffer.
 * @param channels Bytes per pixel, from one (gray) to four (RGBA).
 * @return Opaque RGB565 value ready for the thumbnail.
 */
static unsigned short cover_pixel(const unsigned char *p, int channels) {
    /* Gray images store brightness in byte zero. Repeat it for all three
     * colors. Only RGB and RGBA have separate green and blue bytes. */
    unsigned int red = p[0];
    unsigned int green = channels >= STBI_rgb ? p[1] : red;
    unsigned int blue = channels >= STBI_rgb ? p[2] : red;

    /* Only gray-alpha and RGBA store opacity in the last byte. RGB565 has
     * no alpha bits, so blend with the white Now Playing background once.
     * Alpha 0 gives white and 255 keeps the color. Add 127 to round the
     * division by 255 to the nearest integer. */
    if (channels == STBI_grey_alpha || channels == STBI_rgb_alpha) {
        unsigned int alpha = p[channels - 1];
        red = 255 - ((255 - red) * alpha + 127) / 255;
        green = 255 - ((255 - green) * alpha + 127) / 255;
        blue = 255 - ((255 - blue) * alpha + 127) / 255;
    }

    /* Keep the high bits of each channel. Red occupies bits 0..4,
     * green 5..10 and blue 11..15 in the PSP's RGB565 layout. */
    return (red >> 3) | ((green >> 2) << 5) | ((blue >> 3) << 11);
}

/**
 * @brief Reuse a folder thumbnail or try cover.jpg followed by cover.png.
 * @param folder Nonempty directory path owned by the caller.
 * @return Borrowed RGB565 region, or NULL if neither cover can be loaded.
 *
 * A miss clears the key first so a failed load cannot show the previous
 * album. The key is just the path. In-place edits are invisible on a hit.
 */
static const TextureRegion *load_cover(const char *folder) {
    /* strcmp returns zero on a match. Clear a mismatched key before
     * decoding so failure cannot attach the old pixels to the new folder. */
    if (!strcmp(folder, cover_folder)) return &cover_region;
    cover_folder[0] = 0;
    /* The order preserves existing JPEG covers. The names are constant
     * across calls, while the temporary path belongs to this selection. */
    static const char *const names[] = {"cover.jpg", "cover.png"};
    char path[MP3_PATH_SIZE];
    /* A successful decode sets the dimensions in pixels and channel count.
     * Keep the native byte layout so RGB covers need no extra alpha byte. */
    int width, height, channels;
    unsigned char *image = NULL;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        /* snprintf counts bytes excluding the terminating zero. Skip errors
         * and truncated paths so we never open a partial filename. */
        int length = snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
        if (length < 0 || (size_t)length >= sizeof(path)) continue;

        /* Missing, invalid and oversized files leave image NULL. Stop at
         * the first success so only one decoded image needs storage. */
        image = stbi_load(path, &width, &height, &channels, STBI_default);
        if (image) break;
    }
    /* Leave the key empty and let the screen draw its placeholder. */
    if (!image) return NULL;

    /* Sample a centered square. A 400 by 300 cover drops 50 columns on
     * each side. Integer division picks one source pixel per output pixel. */
    int side = width < height ? width : height;
    /* y and x count destination pixels. Compute the source row once per
     * output row, then map each column within the same crop. */
    for (int y = 0; y < COVER_SIZE; ++y) {
        int row = (height - side) / 2 + y * side / COVER_SIZE;
        for (int x = 0; x < COVER_SIZE; ++x) {
            int col = (width - side) / 2 + x * side / COVER_SIZE;
            /* Convert the source pixel index to a byte offset using the
             * decoded layout. Only sampled pixels need conversion. */
            const unsigned char *p = image + channels * (row * width + col);
            /* Skip texture padding between adjacent visible rows. */
            pixels[y * COVER_TEXTURE_SIZE + x] = cover_pixel(p, channels);
        }
    }
    /* The static thumbnail now holds every output pixel. Free the temporary
     * image before marking this folder reusable and lending out the pixels. */
    stbi_image_free(image);
    /* The GE reads RAM directly. Write back only the populated rows,
     * once per successful conversion, before publishing the folder key. */
    sceKernelDcacheWritebackRange(pixels, COVER_TEXTURE_SIZE * COVER_SIZE * sizeof(*pixels));
    snprintf(cover_folder, sizeof(cover_folder), "%s", folder);
    return &cover_region;
}

/**
 * @brief Assemble a four-byte ID3 length, most significant group first.
 * @param bytes Pointer to four readable bytes.
 * @param bits Use 7 for tag sizes and v2.4 frames, 8 for v2.3 frames.
 * @return Byte count, or zero for an invalid high bit in a seven-bit group.
 *
 * For example, 00 00 01 00 represents 128 with seven-bit groups and 256
 * with eight. The caller stops scanning on zero in either format.
 */
static unsigned int read_size(const unsigned char *bytes, int bits) {
    /* Append four groups in file order. In seven-bit mode, 128 and above
     * set a forbidden bit, so return the parser's stop value. */
    unsigned int value = 0;
    for (int i = 0; i < 4; ++i) {
        if (bits == 7 && bytes[i] > 127) return 0;
        value = (value << bits) | bytes[i];
    }
    /* The complete value is a byte count. The frame reader treats zero as
     * the end of usable data. */
    return value;
}

/**
 * @brief Read a limited subset of ID3v2.3 and ID3v2.4 into info.
 * @param[in,out] info Selected track whose fallback labels can be replaced.
 * @param file Borrowed stream positioned at byte zero. The caller closes it.
 *
 * A tag frame is a field such as TIT2 (title). This is separate from an
 * MP3 audio frame. Missing or incomplete fields leave their defaults intact.
 */
static void read_tags(TrackInfo *info, FILE *file) {
    /* Only inspect the first 4 KiB. Larger tags still play through stream_start. */
    static unsigned char tag[4096];
    /* Only the bytes returned by fread belong to this track. Require a full
     * header, ID3 signature and supported major version before indexing it. */
    size_t bytes = fread(tag, 1, sizeof(tag), file);
    if (bytes < 10 || memcmp(tag, "ID3", 3) || (tag[3] != 3 && tag[3] != 4)) return;
    /* Unsynchronisation and extended headers require extra parsing.
     * In either case use the filename rather than guessing frame offsets. */
    if (tag[5] & 0xc0) return;
    /* end is the first byte outside the tag. Clamp it to the bytes actually
     * read so a large tag cannot expose stale scratch data. */
    size_t end = 10 + read_size(tag + 6, 7);
    if (end > bytes) end = bytes;
    /* pos skips the tag header. Each iteration needs a complete frame
     * header, then advances by the variable payload length inside the loop. */
    for (size_t pos = 10; pos + 10 <= end;) {
        /* frame points at the four-byte field name. Only version 4 frame
         * sizes use seven bits per byte. Version 3 uses all eight. */
        const unsigned char *frame = tag + pos;
        unsigned int size = read_size(frame + 4, tag[3] == 4 ? 7 : 8);
        pos += 10;
        /* pos now points past the ten-byte frame header. Subtraction
         * lets us check an untrusted size before adding it to pos. */
        if (!size || size > end - pos) break;
        /* Keep a pointer to this payload and advance pos first. A later
         * continue will therefore begin at the next frame. */
        const unsigned char *data = tag + pos;
        pos += size;
        /* Byte zero selects the text encoding. Only printable ASCII
         * bytes survive the Latin-1 and UTF-8 paths. A multibyte character
         * can produce several question marks. Skip flagged formats. */
        if (frame[9] || size < 2 || (data[0] != 0 && data[0] != 3)) continue;
        /* n counts copied bytes. Skip the encoding marker, stop at a zero
         * byte or either buffer limit, and leave room for the final zero. */
        char text[96];
        unsigned int n = 0;
        while (n + 1 < size && n + 1 < sizeof(text) && data[n + 1]) {
            /* Replace a nonprintable byte with one visible question mark. */
            unsigned char ch = data[n + 1];
            text[n++] = ch >= 32 && ch < 127 ? ch : '?';
        }
        /* Reserve the last byte for a terminator. Each destination in
         * TrackInfo has the same 96-byte capacity as this scratch string. */
        text[n] = 0;
        /* Empty fields preserve defaults. Compare exactly four bytes
         * because these frame IDs have no C string terminator. */
        if (!n) continue;
        if (!memcmp(frame, "TIT2", 4)) strcpy(info->title, text);
        else if (!memcmp(frame, "TPE1", 4)) strcpy(info->artist, text);
        else if (!memcmp(frame, "TALB", 4)) strcpy(info->album, text);
        /* TLEN stores milliseconds as decimal text. The demo's 94200
         * becomes 94 whole seconds, displayed as 01:34. */
        else if (!memcmp(frame, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}

/**
 * @brief Establish file-based labels without doing any file I/O.
 * @param[out] info UI record or unpublished worker result, fully reset.
 * @param folder Directory supplying the default album name.
 * @param path Full path supplying the default title.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(info, 0, sizeof(*info));
    /* name and album point at the last slash in each path. If a slash is
     * absent, use the entire input as the fallback label. */
    const char *name = strrchr(path, '/');
    snprintf(info->title, sizeof(info->title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info->album, sizeof(info->album), "%s", album ? album + 1 : folder);
}

/**
 * @brief Read tags and reuse or decode a thumbnail on the file worker.
 * @param[out] info Unpublished worker record, filled even on failure.
 * @param folder Borrowed directory used for the album and cover lookup.
 * @param path Borrowed MP3 path with the filename.
 * @return 1 when the file opened, 0 for fallback text only.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path) {
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    read_tags(info, file);
    fclose(file);
    info->cover = load_cover(folder);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
