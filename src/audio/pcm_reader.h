/**
 * @file pcm_reader.h
 * @brief Play stereo WAV and FLAC through the same output as MP3.
 *
 * The audio worker opens one song, passes each returned block to the
 * PSP and closes after the last sound drains. For a 48 kHz song, each
 * second takes 48,000 left/right pairs. The worker never needs to know
 * whether those pairs came straight from disk or from a FLAC decoder.
 */
#pragma once

#include "audio_format.h"
#include <stdint.h>

/**
 * @brief Start one 16-bit stereo recording at 44.1 or 48 kHz.
 *
 * Open only on the audio thread after closing the previous reader. A
 * bookmark of two seconds skips 96,000 pairs in a 48 kHz song. An invalid
 * position fails so the caller can apply its normal recovery policy.
 *
 * @param path Borrowed PSP filename, needed only during setup.
 * @param format AUDIO_FLAC or AUDIO_WAV from the filename.
 * @param second Whole seconds to skip.
 * @return Frames per second, or -1 with all resources released on failure.
 */
int pcm_open(const char *path, AudioFormat format, unsigned int second);

/**
 * @brief Borrow one block for the PSP stereo channel.
 *
 * Submit each positive result before asking for another block. The two
 * buffers alternate so the previous submission survives the next read.
 * The final short block can include up to 16 silent pairs for the PSP.
 *
 * @param[out] samples Address receiving alternating left/right values, NULL at end or error.
 * @return Number of pairs to submit, zero on completion, or -1 on error.
 */
int pcm_read(int16_t **samples);

/**
 * @brief Give back the current recording and its temporary memory.
 *
 * Wait for audio_output_close() first. The PSP may still be playing
 * from an address returned by pcm_read(). Closing twice is harmless.
 */
void pcm_close(void);
