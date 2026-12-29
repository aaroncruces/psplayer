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
 * paths in preference order. Stop and unload the module even if every
 * picture fails. The page belongs to the player and survives that stop.
 */
#pragma once

#include "cover.h"

/* Change the version when either the call or the picture layout changes.
 * Three paths leave room for cover.jpg, cover.jpeg and cover.png. */
/* The player checks the space needed by the module's C allocator
 * before asking the PSP to load it. Both sides count in KiB. */
#define ARTWORK_HEAP_KIB (12 * 1024)
enum { ARTWORK_VERSION = 2, ARTWORK_SOURCES = 3 };

/**
 * @brief Fill the player's page from the first complete picture.
 *
 * Only the file worker may call this while the module is running. Empty
 * paths mean missing files. The reader keeps no borrowed address on return.
 *
 * @param paths Three strings valid during the call, in album search order.
 * @param cancelled A nonzero value asks the reader to abandon partial rows.
 * @param[out] page Space for 256 rows of 256 RGB565 colors each.
 * @return One for a complete 168-pixel square, zero for failure or cancellation.
 */
typedef int (*ArtworkEntry)(const char *const *paths, const atomic_uint *cancelled,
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
