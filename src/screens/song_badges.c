/**
 * @file song_badges.c
 * @brief Give the same recording the same symbols on both tabs.
 *
 * A highlighted FLAC at 48 kHz draws a warning chip, 48k and FLAC.
 * Browse passes a different selection flag as the listener scrolls.
 * Now Playing uses the ordinary artwork with the same small warning chip.
 * Each call borrows the theme until the current frame finishes drawing.
 * Unknown information stays blank rather than guessing a speed.
 */
#include "song_badges.h"
#include "lib/graphics/framebuffer.h"

/**
 * @brief Choose independent theme pictures for the song and its selection.
 *
 * Leave each icon in its own place so mixed albums line up even when a
 * speed is unknown. All formats share a
 * 20-pixel slot and a center point. Textures keep their colors.
 *
 * @param format Song type, refined by the header for ATRAC.
 * @param rate Pairs per second read from the header.
 * @param selected Nonzero for the highlighted row.
 * @param x First column of the reserved group.
 * @param y Center line, occupying rows from y minus 5 up to y plus 5 excluded.
 */
void song_badges(AudioFormat format, unsigned int rate, int selected, int x, int y) {
    /* Horizontal pixels relative to x, right edges excluded.
     * [0,12) chip    [14,34) speed    [36,56) type
     *    +6               +24              +46
     * A cleared track must not inherit the last song's format. */
    if (format == AUDIO_UNKNOWN) return;
    /* An M4A may contain Apple Lossless. Only a verified AAC stream
     * earns the AAC badge. Likewise an OMA needs a verified ATRAC header. */
    if ((format == AUDIO_AAC || format == AUDIO_ADTS ||
         format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) && !rate) return;
    /* FLAC and MiniDisc reconstruct sound on the CPU. Plain WAV needs no such step. */
    if (format == AUDIO_FLAC || format == AUDIO_AT1) {
        framebuffer_icon(selected ? ICON_CPU_SELECTED : ICON_CPU, x + 6, y);
    }
    /* An unreadable header or a different rate leaves these pixels clear. */
    if (rate == 44100) {
        framebuffer_icon(selected ? ICON_RATE_44100_SELECTED : ICON_RATE_44100, x + 24, y);
    } else if (rate == 48000) {
        /* 48k means 48,000 stereo pairs per second at the channel. */
        framebuffer_icon(selected ? ICON_RATE_48000_SELECTED : ICON_RATE_48000, x + 24, y);
    }
    /* Keep the two states in separate drawings even for a light theme. */
    static const ThemeIcon badges[][2] = {
        [AUDIO_MP3] = {ICON_MP3, ICON_MP3_SELECTED},
        [AUDIO_FLAC] = {ICON_FLAC, ICON_FLAC_SELECTED},
        [AUDIO_WAV] = {ICON_WAV, ICON_WAV_SELECTED},
        [AUDIO_ADTS] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AAC] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AT1] = {ICON_AT1, ICON_AT1_SELECTED},
        [AUDIO_AT3] = {ICON_AT3, ICON_AT3_SELECTED},
        [AUDIO_AT3PLUS] = {ICON_AT3PLUS, ICON_AT3PLUS_SELECTED},
        [AUDIO_WMA] = {ICON_WMA, ICON_WMA_SELECTED}
    };
    framebuffer_icon(badges[format][selected != 0], x + 46, y);
}
