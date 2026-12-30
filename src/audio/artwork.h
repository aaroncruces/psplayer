/**
 * @file artwork.h
 * @brief Let the file worker borrow a picture reader for one album.
 *
 * At startup cover.c looks for ready-to-draw colors on
 * disk. Only a miss needs codecs/artwork.prx, the PSP module containing
 * the JPEG and PNG readers. Both sides include this description so they
 * agree on the size of the page and how to pass its address.
 *
 * Give the PSP an ArtworkLink with entry pointing to a local function
 * pointer. After a successful start, call that function with the candidate
 * paths in preference order. For an MP3 pass the byte range returned by
 * mp3_front_cover() alongside its name. The image reader cannot read
 * the title or music after that range. Stop and unload the module even if every
 * picture fails. The page belongs to the player and survives that stop.
 */
#pragma once

#include "cover.h"

/* The player checks the space needed by the module's C allocator
 * before asking the PSP to load it. Both sides count in KiB. */
#define ARTWORK_HEAP_KIB (12 * 1024)
/* Keep the on-disk folder format at 2. The extra range argument needs
 * a new call version so an older reader declines it safely.
 * Three paths leave room for cover.jpg, cover.jpeg and cover.png. */
enum { ARTWORK_VERSION = 2, ARTWORK_API = 3, ARTWORK_SOURCES = 3 };

/** Only the compressed image bytes belong to the reader.
 * @verbatim
 *  MP3 [tag and description][JPEG or PNG][more tags or music]
 *                           ^ start       ^ start + bytes, excluded
 * @endverbatim
 */
typedef struct artwork_slice {
    long start;         /**< Offset of the first picture byte from the start of the MP3. */
    unsigned int bytes; /**< Remaining bytes in this picture frame after its description. */
} ArtworkSlice;

/**
 * @brief Locate a JPEG or PNG front cover inside an MP3.
 *
 * The file worker calls this after a folder miss and a song cache miss.
 * It opens the MP3 briefly and closes it before loading the image module.
 * For a file with just a back cover, leave the theme placeholder in place.
 *
 * @param path Read-only song path, valid for this call.
 * @param size File length in bytes from the worker's directory check.
 * @param cancelled A nonzero value lets a new selection interrupt the search.
 * @param[out] slice Use these byte positions only on success.
 * @return One for an ordinary ID3v2.3 or v2.4 front cover, zero otherwise.
 */
int mp3_front_cover(const char *path, unsigned long long size,
                    const atomic_uint *cancelled, ArtworkSlice *slice);

/**
 * @brief Fill the player's page from the first complete picture.
 *
 * Only the file worker may call this while the module is running. Empty
 * paths mean missing files. The reader keeps no borrowed address on return.
 *
 * @param slice NULL for folder files, otherwise the range inside the first path.
 * @param paths Three strings valid during the call, in album search order.
 * @param cancelled A nonzero value asks the reader to abandon partial rows.
 * @param[out] page Space for 256 rows of 256 RGB565 colors each.
 * @return One for a complete 168-pixel square, zero for failure or cancellation.
 */
typedef int (*ArtworkEntry)(const char *const *paths, const ArtworkSlice *slice,
                            const atomic_uint *cancelled,
                            unsigned short *page);

/** The PSP copies this small message. Both copies point to the same slot.
 * @verbatim
 *  worker's local entry <--- link.entry <--- module writes its function address
 *  player's 128 KiB page <------------------ function writes the picture
 * @endverbatim
 */
typedef struct artwork_link {
    unsigned int version; /**< Check compatibility before using the address. */
    ArtworkEntry *entry;  /**< Writable only during module startup. */
} ArtworkLink;
