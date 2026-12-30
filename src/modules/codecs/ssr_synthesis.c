/**
 * @file ssr_synthesis.c
 * @brief Put the bass and three higher bands of an AAC-SSR song back together.
 *
 * For Bouto, the private SSR worker asks FAAD2 to unpack a packet. Its
 * channel reader calls ssr_decode once per speaker with 1024 frequency
 * values. Each group of 256 makes half a window of new sound. We undo
 * the recording's temporary volume changes, blend adjacent windows and
 * combine the four bands into 1024 samples at the song's original rate.
 *
 * This implementation follows ISO/IEC 13818-7 sections 15 and 16 for long
 * windows. The SSR-only parser rejects other window lengths before here.
 * Each channel owns its history until FAAD2 closes the song. Only the
 * filter weights are shared, inside the on-demand module. One worker
 * calls this code serially, so the speakers never race to build them.
 * Code from FAAD2 is copyright (c) Nero AG, www.nero.com.
 */
#include "common.h"
#include "structs.h"
#include "syntax.h"
#include "mdct.h"
#include "ssr.h"
#include <math.h>
#include <string.h>

/* FAAD2 supplies the symmetric prototype table in ssr_ipqf.c. This
 * function fills all 96 positions of our temporary array in one call. */
extern void gc_set_protopqf(real_t *prototype);

/* Every four output samples consume one value per band. A 96-tap filter
 * therefore reaches back over 24 such values, including the newest one. */
enum { BAND_SIZE = 256, DELAYS = PQFTAPS / SSR_BANDS };

/**
 * @brief Calculate the inverse volume for the second half of one window.
 *
 * A recorded level of 5 means the encoder doubled the signal. We start
 * at half volume and slide to the next level over eight band samples.
 * The last change always leads back to unity. With no changes every
 * entry is one, including the whole bass band.
 * @param gain Borrowed channel instructions from this packet.
 * @param band Frequency group, zero for bass through three for treble.
 * @param curve Caller storage for 256 inverse multipliers.
 * @return Initial multiplier to apply to the preceding half too.
 */
static real_t inverse_gain(const ssr_info *gain, unsigned band, real_t *curve) {
    /* Long packets use window zero. The parser clears unused band counts. */
    unsigned count = gain->adjust_num[band][0];
    int level = count ? 4 - gain->alevcode[band][0][0] : 0;
    real_t initial = ldexpf(1.0f, level);
    unsigned pos = 0; /* First sample that still needs its multiplier. */

    /* Each instruction gives a starting level and a location in slots
     * of eight samples. The five-bit location ends at 31, or sample 248. */
    for (unsigned i = 0; i < count; ++i) {
        unsigned start = 8 * gain->aloccode[band][0][i];
        int next = i + 1 < count ? 4 - gain->alevcode[band][0][i + 1] : 0;
        real_t value = ldexpf(1.0f, level);
        /* Fill the flat part up to the first sample of the transition. */
        while (pos < start) curve[pos++] = value;
        /* Equal steps in log volume give a constant ratio. Multiplying
         * eight times reaches the next level without eight exp2f calls. */
        real_t ratio = exp2f((next - level) * 0.125f);
        /* The last possible transition fills samples 248 through 255. */
        while (pos < start + 8) {
            curve[pos++] = value;
            value *= ratio;
        }
        level = next;
    }
    /* All remaining samples have the recording's normal level. */
    while (pos < BAND_SIZE) curve[pos++] = 1.0f;
    /* The prior window has its own curve, scaled by this starting level. */
    return initial;
}

/**
 * @brief Combine four quarter-rate signals into one full-rate speaker.
 *
 * Each group of four samples is a weighted sum of the last 24 values
 * from every band. For example the newest bass sample contributes with
 * weights 0 through 3 and the previous one uses 4 through 7. This skips
 * the zeros that a literal fourfold expansion would insert.
 * @param bands Four consecutive rows of 256 reconstructed samples.
 * @param history Per-speaker delay lines retained across packet boundaries.
 * @param output Space for 1024 full-rate samples, borrowed from FAAD2.
 */
static void combine_bands(const real_t *bands, real_t history[SSR_BANDS][DELAYS],
                          real_t *output) {
    static real_t weights[SSR_BANDS][PQFTAPS]; /* 1536 bytes in ssr.prx. */
    static int ready; /* Initially zero for a newly loaded module. */
    /* The filters depend only on band number. Build them once per load. */
    if (!ready) {
        real_t prototype[PQFTAPS]; /* FAAD2 stores one eighth of Table 66. */
        gc_set_protopqf(prototype);
        /* Shift the prototype to the center of each successive band. */
        for (int band = 0; band < SSR_BANDS; ++band) {
            /* Use signed arithmetic because the first two angles are negative. */
            for (int tap = 0; tap < PQFTAPS; ++tap) {
                double angle = (2 * band + 1) * (2 * tap - 3) * (M_PI / 16.0);
                weights[band][tap] = (real_t)(8 * prototype[tap] * cos(angle));
            }
        }
        ready = 1;
    }
    /* Each step emits four adjacent samples, filling the entire packet. */
    for (unsigned i = 0; i < BAND_SIZE; ++i) {
        real_t a = 0, b = 0, c = 0, d = 0; /* Start each sum in silence. */
        /* All four bands contribute to the same four output positions. */
        for (unsigned band = 0; band < SSR_BANDS; ++band) {
            real_t *line = history[band]; /* Position zero is the newest. */
            const real_t *tap = weights[band];
            /* The ranges overlap, so move the 23 survivors with memmove. */
            memmove(line + 1, line, (DELAYS - 1) * sizeof(*line));
            line[0] = bands[band * BAND_SIZE + i];
            /* Consume four weights per delay until all 96 are accounted for. */
            for (unsigned j = 0; j < DELAYS; ++j, tap += 4) {
                a += line[j] * tap[0];
                b += line[j] * tap[1];
                c += line[j] * tap[2];
                d += line[j] * tap[3];
            }
        }
        *output++ = a;
        *output++ = b;
        *output++ = c;
        *output++ = d;
    }
}

/**
 * @brief Turn a long SSR packet into one speaker's next 1024 samples.
 *
 * The inverse transform returns 512 samples for each band. Its first
 * half meets the tail saved from the preceding packet. Save the second
 * half for the next call. Reversing alternate spectra first keeps the
 * notes in those bands at the pitch where the encoder found them.
 * @param gain Current channel's volume instructions.
 * @param fb FAAD2's transform and window tables for this song.
 * @param sequence Only long windows reach this callback.
 * @param shape Current right window, sine or Kaiser-Bessel.
 * @param previous_shape Left window inherited from the preceding packet.
 * @param frequency Four rows of 256 unpacked frequency values.
 * @param output FAAD2's destination for one speaker, valid for this call.
 * @param overlap Saved tails, initially zero, one row per band.
 * @param history Four delay lines for this speaker, initially silent.
 * @param previous Saved inverse gains, initially one.
 * @param length Always 1024, checked by the parser before synthesis.
 */
void ssr_decode(ssr_info *gain, fb_info *fb, uint8_t sequence, uint8_t shape,
                uint8_t previous_shape, real_t *frequency, real_t *output,
                real_t *overlap, real_t history[SSR_BANDS][DELAYS],
                real_t *previous, uint16_t length) {
    /* Keep the upstream callback signature. All scratch space lives on
     * the private decoder stack and expires when this channel is done. */
    (void)sequence;
    (void)length;
    real_t bands[SSR_BANDS * BAND_SIZE];
    real_t ordered[BAND_SIZE], window[2 * BAND_SIZE], curve[BAND_SIZE];
    /* Each row starts at 0, 256, 512 or 768 in all four channel arrays. */
    for (unsigned band = 0; band < SSR_BANDS; ++band) {
        unsigned base = band * BAND_SIZE;
        real_t first = inverse_gain(gain, band, curve);
        /* Read bands 1 and 3 backwards. Leave FAAD2's source untouched. */
        for (unsigned i = 0; i < BAND_SIZE; ++i) {
            ordered[i] = frequency[base + ((band & 1) ? BAND_SIZE - 1 - i : i)];
        }
        /* FAAD2 calls its long transform mdct2048 even when this profile
         * configures it for just 512 samples. It supplies the 1/256 scale. */
        faad_imdct(fb->mdct2048, ordered, window);
        /* Consume each saved value before replacing it. The right edge
         * fades out using the same window table read in reverse. */
        for (unsigned i = 0; i < BAND_SIZE; ++i) {
            real_t left = window[i] * fb->long_window[previous_shape][i];
            real_t right = window[BAND_SIZE + i] * fb->long_window[shape][BAND_SIZE - 1 - i];
            bands[base + i] = overlap[base + i] + left * first * previous[base + i];
            overlap[base + i] = right * curve[i];
            previous[base + i] = curve[i];
        }
    }
    combine_bands(bands, history, output);
}
