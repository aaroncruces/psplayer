/**
 * @file pcm_reader.h
 * @brief Play stereo WAV, FLAC, AAC, ATRAC and WMA through the same output as MP3.
 *
 * The audio worker opens one song, passes each returned block to the
 * PSP and closes after the last sound drains. For a 48 kHz song, each
 * second takes 48,000 left/right pairs. The worker never needs to know
 * whether those pairs came from disk, libFLAC or the Media Engine.
 * Main first calls pcm_init() to remember the application folder.
 * ATRAC, AAC and WMA unload on close. M4A uses two file positions and ADTS
 * needs only one. Closing a FLAC leaves
 * that code available until pcm_release() or the next change of format.
 */
#pragma once

#include "audio_format.h"
#include <stdint.h>

/**
 * @brief Remember the paths to the optional decoders at startup.
 *
 * Call once from main while it knows the game folder. If the path cannot
 * be saved, ATRAC, AAC, FLAC and WMA fail to open. MP3 and WAV still work.
 */
void pcm_init(void);

/**
 * @brief Give the PSP back an unused ATRAC, AAC, FLAC or WMA module.
 *
 * Call between songs on the audio worker before switching formats, or
 * from main after collecting the last worker. Never unload during a
 * read. If the PSP refuses cleanup, the next call can retry it.
 */
void pcm_release(void);

/**
 * @brief Return session resources when the player sleeps or exits.
 *
 * Call from main only after the worker has ended. This includes the
 * ordinary decoder cleanup and the two standalone WMA services. For a
 * track change use pcm_release instead so the next WMA can reuse them.
 */
void pcm_shutdown(void);

/**
 * @brief Start one 16-bit stereo recording at 44.1 or 48 kHz.
 *
 * Open only on the audio thread after closing the previous reader. A
 * bookmark of two seconds skips 96,000 pairs in a 48 kHz song. An invalid
 * position fails so the caller can apply its normal recovery policy.
 *
 * @param path Borrowed PSP filename, needed only during setup.
 * @param format AUDIO_FLAC, AUDIO_AAC, AUDIO_ADTS, AUDIO_AT1, AUDIO_AT3, AUDIO_WMA or AUDIO_WAV from the filename.
 * @param second Whole seconds to skip.
 * @return Frames per second, or -1 with no file open on failure.
 */
int pcm_open(const char *path, AudioFormat format, unsigned int second);

/**
 * @brief Borrow one block for the PSP stereo channel.
 *
 * Submit each positive result before asking for another block. The two
 * WMA rows alternate after each packet. Two blocks can share one row.
 * ATRAC returns one row of 512, 1,024 or 2,048 pairs per packet.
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
 * Keep the FLAC code available for the next track until pcm_release().
 */
void pcm_close(void);
