/**
 * @file mp3_codec.h
 * @brief Borrow the hardware MP3 controls for one song.
 *
 * The audio worker hands pcm_load_mp3 an empty Mp3Decoder. If that
 * succeeds, open the file and read blocks until Stop or the end.
 * A positive read lends the speaker a row inside mp3.prx. Drain output
 * before close, then call pcm_release to return the module's memory.
 * A failed open has closed the file already but still needs pcm_release.
 * All three addresses expire on unload. Never save them in a bookmark.
 */
#pragma once

#include "decoder.h"

/* Keep the same results as decoder.h, including its retry and cleanup
 * failures. Each read counts left/right pairs, never individual bytes. */
typedef struct {
    int (*open)(const char *path, unsigned int second, DecoderRunning running);
    int (*read)(int16_t **samples);
    int (*close)(void);
} Mp3Decoder;

/* Change this value if the calling convention or table layout changes.
 * Only the message is copied by the PSP. The table stays in player RAM. */
enum { MP3_LINK_VERSION = 1 };
typedef struct {
    unsigned int version; /* Reject mismatched modules before writing. */
    Mp3Decoder *decoder;  /* Caller-owned table to fill during startup. */
} Mp3Link;
