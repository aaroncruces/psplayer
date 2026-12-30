/**
 * @file pcm_reader.h
 * @brief Play decoded music through the same output as MP3.
 *
 * The audio worker opens one song, passes each returned block to the
 * PSP and closes after the last sound drains. For a 48 kHz song, each
 * second takes 48,000 left/right pairs. The worker never needs to know
 * whether those pairs came from disk, a software decoder or the Media Engine.
 * A mono WAV supplies the same sample to both ears. A 24-bit WAV
 * supplies its upper 16 bits to each speaker. Neither changes the rate.
 * Main first calls pcm_init() to remember the application folder.
 * ATRAC, AAC and WMA v2 unload on close. M4A uses two file positions and ADTS
 * needs only one. AC-3 and ALAC can reuse ffmpeg.prx. Closing
 * either leaves its code available until pcm_release() or a module change.
 */
#pragma once

#include "audio_format.h"
#include "mp3_codec.h"
#include <stdint.h>

/**
 * @brief Remember the paths to the optional decoders at startup.
 *
 * Call once from main while it knows the game folder. If the path cannot
 * be saved, module-based formats fail to open. WAV still works.
 */
void pcm_init(void);

/**
 * @brief Give the PSP back an unused codec module.
 *
 * Call between songs on the audio worker before switching formats, or
 * from main after collecting the last worker. Never unload during a
 * read. If the PSP refuses cleanup, the next call can retry it.
 * @return One if the decoder and its firmware services have been released.
 */
int pcm_release(void);

/**
 * @brief Borrow the PSP MP3 adapter after releasing the previous reader.
 *
 * On success the worker calls open, read and close through the table.
 * Drain the last sound before close. Even a failed open still needs
 * pcm_release to unload the code. A failed load cleans up by itself.
 *
 * @param decoder Empty table which must live until release.
 * @return One for a usable table, -1 if unavailable or
 *         DECODER_RELEASE_ERROR if the PSP refused cleanup.
 */
int pcm_load_mp3(Mp3Decoder *decoder);

/**
 * @brief Return session resources when the player sleeps or exits.
 *
 * Call from main only after the worker has ended. This includes the
 * ordinary decoder cleanup and the two standalone WMA services. For a
 * track change use pcm_release instead so the next WMA can reuse them.
 * @return One when all owned services are released, zero to skip manual sleep.
 */
int pcm_shutdown(void);

/**
 * @brief Start one recording for 16-bit stereo output at 44.1 or 48 kHz.
 *
 * Open only on the audio thread after closing the previous reader. A
 * bookmark of two seconds skips 96,000 pairs in a 48 kHz song. An invalid
 * position fails so the caller can apply its normal recovery policy.
 * Pass AUDIO_WAV for a WAV filename. The worker checks the sample type,
 * opens ffmpeg.prx for unsigned bytes or floats and keeps ordinary
 * 16- and 24-bit samples on the direct path. Close both with pcm_close().
 *
 * @param path Borrowed PSP filename, needed only during setup.
 * @param format Reader chosen by decoder_open, including the shared FFmpeg group.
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
 * An HE-AAC row contains 2,048 pairs. AAC-LC uses 1,024. Always pass
 * the actual count to the speaker so both play at the proper speed.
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
 * Reusable readers stay loaded until pcm_release(). HE v2 releases its stack here.
 */
void pcm_close(void);
