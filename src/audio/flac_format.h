/**
 * @file flac_format.h
 * @brief Decide which FLAC recordings can get a badge and play on the PSP.
 *
 * Browse reads numbers directly from the file. When you press Cross,
 * libFLAC independently reads those numbers for the audio thread. Pass
 * both sets through flac_format_supported() so a recording cannot pass
 * one set of format limits and fail another. No decoder is needed to
 * check a folder and neither thread keeps pointers into the other.
 */
#pragma once

/** One frame can describe this many instants of sound per channel.
 * Even mono becomes stereo in the player's 4,608 × 2 × 2 byte buffer. */
enum { FLAC_MAX_PAIRS = 4608 };

/**
 * @brief Check the recording settings before advertising or decoding a song.
 *
 * Pass the actual values from STREAMINFO, the first FLAC metadata block.
 * A mono file with 4,096 samples per block fits. A block of 8,192 would
 * overflow the same buffer. Later frame reads can still uncover damage.
 *
 * @param rate Source samples per second in each channel.
 * @param channels Number of channels in the recording.
 * @param bits Signed source bits per sample.
 * @param minimum Smallest declared block in samples per channel.
 * @param maximum Largest declared block in samples per channel.
 * @return One if the reader supports this layout, zero otherwise.
 */
int flac_format_supported(unsigned int rate, unsigned int channels, unsigned int bits,
                          unsigned int minimum, unsigned int maximum);
