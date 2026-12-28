/**
 * @file flac_format.c
 * @brief Keep the FLAC badges in Browse consistent with the playback module.
 *
 * The player and flac.prx each link this small check. It compares only
 * numbers, so scanning a folder never loads libFLAC or opens the speaker.
 * A supported rate alone is insufficient. For example, a six-channel
 * 48 kHz soundtrack would need an explicit mix down to two speakers.
 */
#include "flac_format.h"

/**
 * @brief Check the speaker rates, available sample conversions and frame space.
 *
 * STREAMINFO uses a minimum of 16 samples even though the final frame
 * may be shorter. Check these limits only on the declared sizes. The
 * decoder checks the actual length of every frame before copying it.
 *
 * @param rate Playback frequency in Hz, the same as the recorded rate.
 * @param channels One for mono or two for stereo.
 * @param bits Source precision before conversion to signed 16-bit output.
 * @param minimum Declared lower bound in samples per channel.
 * @param maximum Declared upper bound in samples per channel.
 * @return One when all settings fit the current reader, zero on any mismatch.
 */
int flac_format_supported(unsigned int rate, unsigned int channels, unsigned int bits,
                          unsigned int minimum, unsigned int maximum) {
    /* Every line must hold. The last comparison protects the fixed
     * frame buffer even if the file advertises a much larger block. */
    return (rate == 44100 || rate == 48000) &&
           (channels == 1 || channels == 2) &&
           (bits == 16 || bits == 24) &&
           minimum >= 16 && minimum <= maximum && maximum <= FLAC_MAX_PAIRS;
}
