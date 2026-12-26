/**
 * @file
 * @brief Single-stream decoder interface for the audio worker.
 *
 * Open once, consume each borrowed block before the next read, then close.
 * Only the audio worker calls this API. No SDK handles cross this boundary.
 */
#pragma once

#include <stdint.h>

/**
 * @brief Open a resolved track path and prepare stereo PCM output.
 * @param path Borrowed, terminated PSP device path, needed only during open.
 * @return Sample rate in stereo frames per second, or -1 on failure.
 *
 * A failed setup releases everything it acquired. An attempt to open a
 * second stream fails without changing the existing one.
 */
int decoder_open(const char *path);

/**
 * @brief Read one block of interleaved signed 16-bit left and right samples.
 * @param[out] samples Receives a borrowed block, or NULL on end or failure.
 *        Leave the data unchanged. Its lifetime ends at the next read or close.
 * @return Positive stereo frame count, zero at end of stream, -1 on failure.
 */
int decoder_read(int16_t **samples);

/** @brief Release the worker's decoder and file after draining audio output. */
void decoder_close(void);
