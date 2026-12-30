/**
 * @file song_badges.c
 * @brief Give the same recording the same symbols on both tabs.
 *
 * Unsupported uses the same dictionary and two theme text colors as
 * the short FFmpeg names. The listener can still see the extension.
 * A highlighted FLAC at 48 kHz draws a warning chip, 48k and FLAC.
 * Browse passes a different selection flag as the listener scrolls.
 * Now Playing uses the ordinary artwork with the same small warning chip.
 * Each call borrows the theme until the current frame finishes drawing.
 * Two files ending in .ogg can use different audio codecs. The file
 * worker identifies both the speed and codec before drawing. An Opus
 * recording gets OPUS even when its neighbor is Vorbis in another .ogg.
 * ATRAC3 uses the menu sheet already visible to every tab. LP4 and
 * LP2 can appear side by side without switching textures on disk.
 */
#include "state/language.h"
#include "song_badges.h"
#include <string.h>
#include "lib/graphics/framebuffer.h"

/**
 * @brief Keep the CPU warning and both screens' spacing in agreement.
 *
 * The software decoders do their music reconstruction on the main
 * processor. A WAV file needs only sample conversion, so it can show
 * MONO without the chip. Neither screen has to query a running decoder.
 *
 * @param format Codec from the song header or the pending filename.
 * @return One when the row needs a chip, zero for the other formats.
 */
int song_uses_cpu(AudioFormat format) {
    /* Every FFmpeg route needs the chip. Other software decoders
     * keep their own libraries and get the chip alone. */
    return audio_uses_ffmpeg(format) || format == AUDIO_OPUS || format == AUDIO_VORBIS ||
           format == AUDIO_FLAC || format == AUDIO_AT1 || format == AUDIO_HE2 || format == AUDIO_XHE ||
           format == AUDIO_AAC_LD || format == AUDIO_AAC_ELD ||
           format == AUDIO_AAC_LD_480 || format == AUDIO_AAC_ELD_480 ||
           format == AUDIO_AAC_ELD_SBR || format == AUDIO_AAC_ELD_SBR_480 ||
           format == AUDIO_AAC_MAIN || format == AUDIO_AAC_LTP ||
           format == AUDIO_AAC_ER_LTP || format == AUDIO_AAC_ER_LTP_VCB ||
           format == AUDIO_AAC_SSR;
}

/**
 * @brief Choose independent theme pictures for the song and its selection.
 *
 * Align each format by its left edge. VORBIS has six letters, so
 * its artwork extends six pixels farther to the right than FLAC.
 * Moving only its center keeps the chip and rate in the same columns.
 *
 * @param format Song type, refined by the header for ATRAC.
 * @param rate Source Hz read from the file, zero when unspecified.
 * @param mono One when the listener hears a single channel in both ears.
 * @param selected Nonzero for the highlighted row.
 * @param x Reference column. MONO shifts the chip left by 22, FFmpeg by 14.
 * @param y Center line, occupying rows from y minus 5 up to y plus 5 excluded.
 */
void song_badges(AudioFormat format, unsigned int rate, int mono, int selected, int x, int y) {
    /* Horizontal pixels relative to x, right edges excluded.
     * [0,12) chip    [14,34) speed    [36,56) short label
     *    +6               +24         [36,62) VORBIS or AAC-LC
     * [-22,-10) chip when mono
     * [-8,12) MONO                   [36,66) HE-AAC1 or HE-AAC2
     *                                 [36,68) AAC-MAIN
     * FFmpeg stereo in Browse, x = 412
     * [398,410) chip   [412,424) FFmpeg   [426,446) 48k   [448,468) AC3
     * A cleared track must not inherit the last song's format. */
    if (format == AUDIO_UNKNOWN || format == AUDIO_CONTAINER) return;
    /* This is a verdict, so there is no decoder picture to look up.
     * Right-align up to 13 letters at column 470 in Browse. Selected
     * rows borrow the same contrasting color as their song title. */
    if (format == AUDIO_UNSUPPORTED) {
        framebuffer_text(x + 58 - 7 * (int)strlen(ui.unsupported), y - 4, ui.unsupported,
                         theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* Stop before indexing the atlas table with a non-codec value. */
        return;
    }
    /* The original truncated AC-3 test must stay blank until verified. */
    if (format == AUDIO_AC3 && !rate) return;
    /* An Opus row is already verified when AUDIO_CONTAINER is replaced.
     * Its optional source rate may be zero. Keep OPUS and the chip visible.
     * For WAV, a floating-point file still ends in .wav. Wait for the
     * header check to confirm usable samples before advertising it. */
    if ((format == AUDIO_WAV || format == AUDIO_FLAC || format == AUDIO_AAC ||
         format == AUDIO_ADTS || format == AUDIO_VORBIS ||
         format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) && !rate) return;
    /* A software decoder keeps its warning even when MONO occupies
     * the usual chip slot. Move the center by 20 pixels plus a gap
     * of two. At x = 412 the shifted chip spans [390,402). */
    if (song_uses_cpu(format)) {
        int chip = x + 6 - (mono ? 22 : 0);
        /* Make room before the rate or MONO. From the new chip center
         * move past its right half (6), a gap (2) and half the FFmpeg
         * symbol (6). Each center is 14 pixels from the next. */
        if (audio_uses_ffmpeg(format)) {
            chip -= FFMPEG_BADGE_SPACE;
            framebuffer_icon(selected ? ICON_FFMPEG_SELECTED : ICON_FFMPEG, chip + FFMPEG_BADGE_SPACE, y);
        }
        framebuffer_icon(selected ? ICON_CPU_SELECTED : ICON_CPU, chip, y);
    }
    /* A mono v1 song still gets MONO. A v2 song has stereo output
     * and the chip above shows that the CPU reconstructs it. */
    if (mono) {
        framebuffer_icon(selected ? ICON_MONO_SELECTED : ICON_MONO, x + 2, y);
    }
    /* An unreadable header or a different rate leaves these pixels clear. */
    if (rate == 44100) {
        framebuffer_icon(selected ? ICON_RATE_44100_SELECTED : ICON_RATE_44100, x + 24, y);
    } else if (rate == 48000) {
        /* Only a file reporting 48,000 Hz earns this drawing. */
        framebuffer_icon(selected ? ICON_RATE_48000_SELECTED : ICON_RATE_48000, x + 24, y);
    }
    /* Keep the chip and zigzag drawn above, then use the theme's WAV
     * icon. This separate route has no slot in the text array below. */
    if (format == AUDIO_WAV_FFMPEG) format = AUDIO_WAV;
    /* The dictionary limits these codec names to four seven-pixel letters. Keep the
     * same left edge as AC3. The chip and FFmpeg symbol above still
     * have independent selected artwork for every format. */
    if (audio_uses_ffmpeg(format) && format != AUDIO_AC3) {
        static const char *const names[] = {
            ui.codec_eac3, ui.codec_dts, ui.codec_alac, ui.codec_tta, ui.codec_wv, ui.codec_mpc, ui.codec_ape, ui.codec_wmap,
            ui.codec_wmav, ui.codec_wma1, ui.codec_mp1, ui.codec_mp2, ui.codec_mlp, ui.codec_thd
        };
        framebuffer_text(x + 36, y - 4, names[format - AUDIO_EAC3],
                         theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* The icon table contains only formats with their own drawings. */
        return;
    }
    /* These opaque labels fit beside the spinner on the permanent
     * menu sheet. Both tabs can sample it without another VRAM page.
     * At x = 412 the 28 pixels occupy columns 448 through 475. */
    /* The short versions share both theme drawings with their parent
     * profile. Change this local copy only. The decoder still needs
     * the original ID to start at the correct packet. */
    if (format == AUDIO_AAC_LD_480) format = AUDIO_AAC_LD;
    /* ELD keeps its own picture even when it uses the same duration. */
    if (format == AUDIO_AAC_ELD_480 || format == AUDIO_AAC_ELD_SBR ||
        format == AUDIO_AAC_ELD_SBR_480) format = AUDIO_AAC_ELD;
    /* These profiles use the theme sheet instead of the icon table. */
    if ((format >= AUDIO_AAC_LTP && format <= AUDIO_AAC_ELD) ||
        format == AUDIO_AAC_ER_SCL || format == AUDIO_XHE) {
        /* Each profile has two drawings. The highlighted version must
         * remain legible even when a theme reverses its colors. */
        /* Each ER profile keeps one pair of drawings. The chosen
         * icon describes the file even when firmware receives LC packets. */
        static const ThemeBackground images[][2] = {
            {BACKGROUND_AAC_LTP, BACKGROUND_AAC_LTP_SELECTED},
            {BACKGROUND_AAC_SSR, BACKGROUND_AAC_SSR_SELECTED},
            {BACKGROUND_AAC_SCL, BACKGROUND_AAC_SCL_SELECTED},
            {BACKGROUND_AAC_ER, BACKGROUND_AAC_ER_SELECTED},
            {BACKGROUND_AAC_ER_LTP, BACKGROUND_AAC_ER_LTP_SELECTED},
            {BACKGROUND_AAC_LD, BACKGROUND_AAC_LD_SELECTED},
            {BACKGROUND_AAC_ELD, BACKGROUND_AAC_ELD_SELECTED},
            {BACKGROUND_AAC_ER_SCL, BACKGROUND_AAC_ER_SCL_SELECTED},
            {BACKGROUND_XHE, BACKGROUND_XHE_SELECTED}
        };
        const char *labels[] = {ui.codec_ltp, ui.codec_ssr, ui.codec_scl, ui.codec_er, ui.codec_er_ltp, ui.codec_ld, ui.codec_eld, ui.codec_er_scl, ui.codec_xhe};
        /* Only the two ER profiles have a second ID for the same
         * artwork. Skip one duplicate on reaching each alternative.
         * LD starts at offset 7 and ELD at 8. Subtracting the two
         * duplicates gives separate pictures in slots 5 and 6. */
        unsigned int profile = format - AUDIO_AAC_LTP;
        /* Each comparison counts one extra ID already encountered. */
        profile -= (format >= AUDIO_AAC_ER_VCB) + (format >= AUDIO_AAC_ER_LTP_VCB);
        /* ER Scalable was added after the short packet and WAV IDs.
         * Its pair occupies slot seven, just after the ELD artwork. */
        if (format == AUDIO_AAC_ER_SCL) profile = 7;
        /* xHE has its own drawing beside the CPU warning. */
        if (format == AUDIO_XHE) profile = 8;
        ThemeBackground image = images[profile][!!selected];
        /* During a theme load the sheet may be unavailable. Keep a
         * short dictionary label in the same space until it returns. */
        if (!framebuffer_background(image, x + 36, y - 3))
            framebuffer_text(x + 36, y - 4, labels[profile],
                             theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* The regular icon table has no entry for this sheet. */
        return;
    }
    /* A verified ATRAC3 song uses one 28 × 6 strip, columns 448 to
     * 475 in Browse. No additional badge pushes the rate to the left. */
    if (format >= AUDIO_AT3_LP4 && format <= AUDIO_AT3_LP2) {
        /* Each pair follows the packet-size order in audio_format.h.
         * The second picture is the designer's highlighted version. */
        static const ThemeBackground images[][2] = {
            {BACKGROUND_AT3_LP4, BACKGROUND_AT3_LP4_SELECTED},
            {BACKGROUND_AT3_105, BACKGROUND_AT3_105_SELECTED},
            {BACKGROUND_AT3_LP2, BACKGROUND_AT3_LP2_SELECTED}
        };
        static const char *const labels[] = {ui.codec_lp4, ui.codec_at3_105, ui.codec_lp2};
        unsigned int index = format - AUDIO_AT3_LP4; /* LP4 → 0, 105 → 1, LP2 → 2. */
        /* During a theme change the new sheet may not be available.
         * Use a short translated label until its picture is ready. */
        if (!framebuffer_background(images[index][selected != 0], x + 36, y - 3))
            framebuffer_text(x + 36, y - 4, labels[index],
                             theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* Stop here because the ordinary icon table has no such rows. */
        return;
    }
    /* Keep the two states in separate drawings even for a light theme. */
    static const ThemeIcon badges[][2] = {
        [AUDIO_AC3] = {ICON_AC3, ICON_AC3_SELECTED},
        [AUDIO_MP3] = {ICON_MP3, ICON_MP3_SELECTED},
        [AUDIO_OPUS] = {ICON_OPUS, ICON_OPUS_SELECTED},
        [AUDIO_VORBIS] = {ICON_VORBIS, ICON_VORBIS_SELECTED},
        [AUDIO_FLAC] = {ICON_FLAC, ICON_FLAC_SELECTED},
        [AUDIO_WAV] = {ICON_WAV, ICON_WAV_SELECTED},
        [AUDIO_ADTS] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AAC_MAIN] = {ICON_AAC_MAIN, ICON_AAC_MAIN_SELECTED},
        [AUDIO_HE1] = {ICON_HE1, ICON_HE1_SELECTED},
        [AUDIO_HE2] = {ICON_HE2, ICON_HE2_SELECTED},
        [AUDIO_AAC] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AT1] = {ICON_AT1, ICON_AT1_SELECTED},
        [AUDIO_AT3] = {ICON_AT3, ICON_AT3_SELECTED},
        [AUDIO_AT3PLUS] = {ICON_AT3PLUS, ICON_AT3PLUS_SELECTED},
        [AUDIO_WMA] = {ICON_WMA, ICON_WMA_SELECTED}
    };
    /* The renderer takes a center. In Browse the left edge is
     * 412 + 36 = 448. Add half the artwork width to get 461 for
     * VORBIS or AAC-LC, 463 for HE or 458 for a shorter label. */
    int wide = format == AUDIO_VORBIS || format == AUDIO_AAC || format == AUDIO_ADTS;
    int half_width = wide ? 13 : 10;
    /* Both HE drawings fit the final 30 pixels before the right margin. */
    if (format == AUDIO_HE1 || format == AUDIO_HE2) half_width = 15;
    /* The eight-letter profile fills the last 32 columns on Browse.
     * Center it at 464 so the last pixel is 479, still on screen. */
    if (format == AUDIO_AAC_MAIN) half_width = 16;
    framebuffer_icon(badges[format][selected != 0], x + 36 + half_width, y);
}
