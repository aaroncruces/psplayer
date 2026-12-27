/**
 * @file at1.c
 * @brief Turn an original MiniDisc recording into sound on the PSP CPU.
 *
 * Pressing Cross on an AEA song loads this module. The audio worker
 * fills one packet at a time. A stereo packet contains two independent
 * 212-byte sound units. Each describes 512 samples as low, middle and
 * high frequencies. We rebuild the three waves and join them to recover
 * a single channel. The speakers take alternating left and right values.
 *
 * Only one worker calls the decoder. It can share the math workspace
 * between channels, but each ear needs its own history so left never
 * leaks into right. All storage disappears when the worker drains the
 * last speaker row and unloads the module. No recording-sized allocation.
 *
 * For the packet layout and filter constants see the references and
 * desktop comparison in specs/minidisc.md. No external codec runs here.
 */
#include "audio/codec.h"
#include <math.h>
#include <string.h>
#ifndef AT1_HOST_TEST
#include <pspkernel.h>
PSP_MODULE_INFO("PSPlayerAT1", PSP_MODULE_USER, 1, 0);
#endif

/* Each sound unit has 1,696 bits. The final two bytes repeat header
 * information and must never supply frequency values. */
enum { UNIT = 212, PAIRS = 512, BITS = (UNIT - 2) * 8 };

/* The first 16 values bridge consecutive sound blocks in each band.
 * A 48-tap filter uses the current pair plus the preceding 46 values.
 * The high band takes a shorter path so we delay it by 39 samples. */
typedef struct history {
    float tail[3][16];
    float delay[2][46];
    float high[39];
} History;
static History ear[2]; /* Left and right retain different parts of the last wave. */

/* A rotation treats two numbers as coordinates in a plane. Store
 * the cosine and negative sine together to turn a point clockwise. */
typedef struct point { float x, y; } Point;
static Point roots[64];       /* Half a circle in steps of 2π / 128. */
static Point phase[3][128];   /* One rotation table per transform length. */
static float window[32];      /* Fade one block out as the next fades in. */
static float gains[64];       /* Six bits select a loudness multiplier. */
static float taps[48];        /* Weights for combining two frequency bands. */

/* All ranges below use an excluded right edge. Reuse the workspace
 * after writing each ear so a long song costs the same as a short one.
 *
 * packet [0,212) left  [212,424) optional right
 *           -> band [0,128) low [128,256) middle [256,512) high
 *           -> merged [0,256) plus delayed high -> wave [0,512)
 *           -> speaker row [0,1024) signed shorts, L R L R ...
 */
static unsigned char packet[UNIT * 2];
static float band[PAIRS], merged[256], wave[PAIRS];
static float work[46 + PAIRS]; /* Filter memory then at most 512 fresh values. */
static Point bins[128]; /* Half as many complex points as real values. */
static int16_t output[2][PAIRS * 2] __attribute__((aligned(64)));
static unsigned bank, channels; /* Next free row and one or two input ears. */

/**
 * @brief Calculate the recurring weights just once per song.
 *
 * A 512-sample packet lasts under 12 ms. Save the trigonometry for
 * startup. Three sizes cover a sharp attack, a long low or middle
 * sound and a long high sound. The last half of the standard MiniDisc
 * synthesis filter mirrors its first half.
 */
static void prepare(void) {
    const float pi = 3.14159265358979323846f;
    /* These are the 24 distinct weights of the ATRAC 48-tap filter.
     * Doubling compensates for inserting a second output per input. */
    static const float half[24] = {
        -1.461907e-5f, -9.205479e-5f, -5.6157569e-5f, 3.0117269e-4f,
        2.422519e-4f, -8.5293897e-4f, -5.205574e-4f, 2.0340169e-3f,
        7.8333891e-4f, -4.2153862e-3f, -7.5614988e-4f, 7.8402944e-3f,
        -6.1169922e-5f, -1.344162e-2f, 2.4626821e-3f, 2.1736089e-2f,
        -7.801671e-3f, -3.4090221e-2f, 1.880949e-2f, 5.4326009e-2f,
        -4.3596379e-2f, -9.9384367e-2f, 1.3207909e-1f, 4.6424159e-1f
    };
    /* Each step fills the same distance in from either end of the filter. */
    for (int i = 0; i < 24; ++i) taps[i] = taps[47 - i] = 2 * half[i];
    /* Sample at the center of each fade step to avoid an abrupt edge. */
    for (int i = 0; i < 32; ++i) window[i] = sinf(pi * (i + 0.5f) / 64);
    /* Fill all six-bit choices. Gain index 15 gives one and 18 gives two.
     * The largest Fourier step also needs exactly 64 distinct rotations. */
    for (int i = 0; i < 64; ++i) {
        gains[i] = exp2f((i - 15) / 3.0f);
        roots[i] = (Point){cosf(pi * i / 64), -sinf(pi * i / 64)};
    }
    /* Each pass sets up one of the three legal block sizes. */
    for (int mode = 0; mode < 3; ++mode) {
        const int sizes[] = {32, 128, 256};
        int size = sizes[mode];
        /* Two real inputs share each point. One eighth of a step before
         * and after the Fourier sum gives the cosine transform its offset. */
        for (int i = 0; i < size / 2; ++i) {
            float angle = pi * (i + 0.125f) / size;
            phase[mode][i] = (Point){cosf(angle), -sinf(angle)};
        }
    }
    memset(ear, 0, sizeof(ear)); /* Begin with silence in both ears. */
    bank = 0;
}

/**
 * @brief Turn one pair of values by a precomputed angle.
 *
 * The two coordinates represent the cosine and sine parts of the same
 * wave. For example a quarter turn with (0,-1) maps (1,0) to (0,-1).
 *
 * @param a Input point, copied by value.
 * @param b Cosine and negative sine of the angle.
 * @return Rotated point, leaving both inputs available to the caller.
 */
static inline Point rotate(Point a, Point b) {
    return (Point){a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x};
}

/**
 * @brief Recover a block of samples and blend it with its predecessor.
 *
 * A direct sum compares every frequency with every sample. Instead pair
 * even positions with odd ones from the opposite end, rotate them and
 * use a fast Fourier transform. At size 256 that takes seven rounds
 * of combining pairs. The last rotation gives the middle half of the
 * inverse modified cosine transform used by MiniDisc.
 *
 * @param data One block of frequency values, replaced by its sound.
 * @param size Number of values, always 32, 128 or 256.
 * @param reverse Middle and high bands store frequencies in reverse order.
 * @param tail Sixteen values saved for this ear and band, updated in place.
 */
static void synthesize(float *data, int size, int reverse, float *tail) {
    int count = size / 2; /* Two real values fit in each complex point. */
    const Point *angles = phase[size == 32 ? 0 : size == 128 ? 1 : 2];
    /* Insert each successive point at its bit-reversed index. For eight
     * points the first four destinations are 0, 4, 2, 6. This lets the
     * first round combine the most distant inputs side by side. */
    for (int i = 0, target = 0; i < count; ++i) {
        int a = 2 * i, b = size - 1 - a;
        Point pair = reverse ? (Point){data[b], data[a]} : (Point){data[a], data[b]};
        bins[target] = rotate(pair, angles[i]);
        int bit = count / 2; /* Add one starting at the most significant bit. */
        /* Clear consecutive ones from the left until the first zero.
         * At the final point bit becomes zero and no more writes follow. */
        while (target & bit) {
            target ^= bit;
            bit >>= 1;
        }
        target |= bit;
    }
    /* Double the length of each partial sum until it covers every point. */
    for (int half = 1; half < count; half *= 2) {
        /* Move one complete group at a time, joining its two halves. */
        for (int base = 0; base < count; base += 2 * half) {
            /* Each pair gets one angle. A smaller group takes larger
             * steps through the same half-circle of 64 rotations. */
            for (int j = 0; j < half; ++j) {
                int i = base + j;
                Point a = bins[i], b = rotate(bins[i + half], roots[j * (64 / half)]);
                bins[i] = (Point){a.x + b.x, a.y + b.y};
                bins[i + half] = (Point){a.x - b.x, a.y - b.y};
            }
        }
    }
    /* The last rotation unpacks the two real answers in mirrored order.
     * All the input is now in bins, so data can hold the result. */
    for (int i = 0; i < count; ++i) {
        Point p = rotate(bins[i], angles[i]);
        data[2 * i] = p.y;
        data[size - 1 - 2 * i] = -p.x;
    }
    /* Save the end before shifting the body 16 places to the right.
     * A 32-value attack has no middle. It is all overlap and history. */
    float next[16];
    memcpy(next, data + size - 16, sizeof(next));
    memmove(data + 32, data + 16, (size - 32) * sizeof(float));
    /* Read the first 16 values in reverse into a copy. Otherwise writing
     * sample zero would overwrite the value needed for sample fifteen. */
    float head[16];
    memcpy(head, data, sizeof(head));
    /* Each iteration fills both ends of the 32-sample crossfade. */
    for (int i = 0; i < 16; ++i) {
        data[i] = tail[i] * window[31-i] - head[15-i] * window[i];
        data[31-i] = tail[i] * window[i] + head[15-i] * window[31-i];
    }
    memcpy(tail, next, sizeof(next));
}

/**
 * @brief Join two adjacent frequency ranges and double the sample rate.
 *
 * The first call joins 128 low and 128 middle samples into 256 values.
 * The second joins these with 256 high samples to make the final 512.
 * Each output pair depends on its neighbors across packet boundaries.
 *
 * @param low Lower input band, borrowed for count samples.
 * @param high Higher input band of the same length.
 * @param count Number of values in either input.
 * @param delay The previous 46 filter inputs, replaced for the next call.
 * @param out Destination for twice count samples, separate from both inputs.
 */
static void join_bands(const float *low, const float *high, int count, float *delay, float *out) {
    memcpy(work, delay, 46 * sizeof(float));
    /* Append one sum and one difference per input time. This splits the
     * work into the alternating phases of the two-times output clock. */
    for (int i = 0; i < count; ++i) {
        work[46 + 2*i] = low[i] + high[i];
        work[47 + 2*i] = low[i] - high[i];
    }
    /* Advance two positions at a time to produce exactly count pairs. */
    for (int i = 0; i < 2 * count; i += 2) {
        float even = 0, odd = 0;
        /* Each pass adds two neighbors. Stop after all 48 filter weights.
         * The two results are consecutive times in the same ear. */
        for (int k = 0; k < 48; k += 2) {
            even += work[i+k+1] * taps[k+1];
            odd += work[i+k] * taps[k];
        }
        out[i] = even;
        out[i+1] = odd;
    }
    memcpy(delay, work + 2 * count, 46 * sizeof(float));
}

/**
 * @brief Read a field that can straddle a byte boundary.
 *
 * At bit seven a four-bit field takes one bit from the first byte and
 * three from the next. A three-byte window covers even a 16-bit value
 * at that position. The caller checks the whole group before reading.
 *
 * @param unit Borrowed 212-byte channel including two trailing header bytes.
 * @param bit Current bit offset, advanced by width.
 * @param width Bits to keep, from 2 through 16.
 * @return Unsigned field, with the earliest bit worth the most.
 */
static inline unsigned bits(const unsigned char *unit, int *bit, int width) {
    const unsigned char *p = unit + *bit / 8;
    unsigned value = p[0] << 16 | p[1] << 8 | p[2];
    int shift = 24 - (*bit % 8) - width;
    *bit += width;
    /* Discard bits after the field, then mask away the earlier ones. */
    return (value >> shift) & ((1u << width) - 1);
}

/**
 * @brief Rebuild the 512 frequency values of one ear.
 *
 * The recorder groups nearby frequencies so they can share a bit width
 * and volume. It sends all widths first and all volume choices next.
 * For an attack the same frequencies are spread across short blocks.
 * Place them directly into those blocks to avoid a second rearrangement.
 *
 * @param unit One borrowed 212-byte input.
 * @param history Overlap samples for this ear only.
 * @return One with three waves in band, zero if a field would cross the unit.
 */
static int unpack(const unsigned char *unit, History *history) {
    static const unsigned char groups[8] = {20,28,32,36,40,44,48,52};
    /* Number of frequencies in a group. The first nine widths repeat
     * four times each, and the final two repeat eight times each. */
    static const unsigned char widths[] = {8,4,8,6,6,6,7,9,10,12,20};
    int mode[3] = {unit[0] >> 6, unit[0] >> 4 & 3, unit[0] >> 2 & 3};
    /* Zero means short blocks. The only long codes are 2, 2 and 3. */
    if ((mode[0] & 1) || (mode[1] & 1) || (mode[2] && mode[2] != 3)) return 0;
    int count = groups[unit[1] >> 5]; /* First three bits of byte one. */
    int bit = 16, length[52], gain[52]; /* Skip both header bytes. */
    /* Even 52 groups use just 520 header bits, safely inside one unit. */
    for (int i = 0; i < count; ++i) length[i] = bits(unit, &bit, 4);
    /* The second pass pairs each six-bit volume with its existing width. */
    for (int i = 0; i < count; ++i) gain[i] = bits(unit, &bit, 6);
    memset(band, 0, sizeof(band)); /* Omitted high frequencies stay silent. */
    int position = 0; /* Next position in the long layout. */
    /* Every group covers the next run of frequencies. Stop after the
     * declared groups, even when some widths cost zero bits. */
    for (int i = 0; i < count; ++i) {
        int region = i < 20 ? 0 : i < 36 ? 1 : 2;
        int n = widths[i < 36 ? i / 4 : 9 + (i - 36) / 8];
        int start = position;
        /* Short blocks interleave four or eight sets. For example group
         * one in the low band starts at 32 instead of directly after 8. */
        if (!mode[region]) {
            int sets = region == 2 ? 8 : 4;
            int origin = region == 2 ? 256 : region * 128;
            int block = (i - (region == 2 ? 36 : 0)) % sets;
            start = origin + block * 32 + (position - origin - block * n) / sets;
        }
        position += n;
        /* A zero width means the pre-cleared values are already right. */
        if (!length[i]) continue;
        int width = length[i] + 1; /* Code one uses two signed bits. */
        /* Reject an impossible group before a read can reach the next ear. */
        if (bit + n * width > BITS) return 0;
        int sign = 1 << (width - 1);
        float scale = gains[gain[i]] / (sign - 1);
        /* Flip the sign bit and subtract its weight to read signed values.
         * In three bits 111 becomes 011 minus four, or minus one. */
        for (int j = 0; j < n; ++j) {
            int raw = bits(unit, &bit, width);
            band[start + j] = ((raw ^ sign) - sign) * scale;
        }
    }
    /* Rebuild each band in turn. A long block takes the entire band. */
    for (int i = 0; i < 3; ++i) {
        int total = i == 2 ? 256 : 128;
        int size = mode[i] ? total : 32;
        /* Move by the exact transform length until every sample is ready. */
        for (int j = 0; j < total; j += size)
            synthesize(band + i * 128 + j, size, i != 0, history->tail[i]);
    }
    /* The caller can now combine the three time-domain waves. */
    return 1;
}

/**
 * @brief Write one speaker row and remember both ears for the next packet.
 *
 * Filtering the lower bands takes extra time. Move the high band back
 * by 39 positions using the previous packet's ending so the three
 * waves reach the same instant together.
 *
 * @param samples Receives a borrowed interleaved row on success only.
 * @return 512 stereo pairs or -1 without publishing a damaged row.
 */
static int render(int16_t **samples) {
    /* Stereo has two independent 212-byte units. Mono only needs one
     * pass and we copy its values into both speaker positions below. */
    for (unsigned ch = 0; ch < channels; ++ch) {
        History *h = &ear[ch];
        /* Failure in either ear discards the entire stereo row. */
        if (!unpack(packet + ch * UNIT, h)) return -1;
        join_bands(band, band + 128, 128, h->delay[0], merged);
        float high[39 + 256]; /* Last 39 followed by all current high samples. */
        memcpy(high, h->high, sizeof(h->high));
        memcpy(high + 39, band + 256, 256 * sizeof(float));
        memcpy(h->high, high + 256, sizeof(h->high));
        join_bands(merged, high, 256, h->delay[1], wave);
        /* Clamp before rounding. Casting an over-loud value straight to
         * a short would turn a loud positive peak into a negative click. */
        for (int i = 0; i < PAIRS; ++i) {
            float v = wave[i];
            int value = v > 32767 ? 32767 : v < -32768 ? -32768 : (int)(v + (v < 0 ? -0.5f : 0.5f));
            output[bank][2*i + ch] = value;
            /* With only one input no right unit will follow this one. */
            if (channels == 1) output[bank][2*i + 1] = value;
        }
    }
    *samples = output[bank];
    bank ^= 1; /* Keep this row intact until its successor reaches the PSP. */
    return PAIRS;
}

#ifndef AT1_HOST_TEST
/**
 * @brief Enter the on-demand module for one packet.
 *
 * The main program and this module have different base addresses for
 * global data. Save the caller's register before touching our scratch
 * rows. Restore it even when the packet is bad.
 *
 * @param samples Receives the next borrowed speaker row until the next submission.
 * @return 512 stereo pairs, or -1 to keep the failed song selected.
 */
static int at1_decode(int16_t **samples) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = render(samples);
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* Only a positive result gives the caller a speaker address. */
    return result;
}

/**
 * @brief Prepare a fresh sound history for the selected recording.
 *
 * One 212-byte unit describes a single ear. A stereo packet contains
 * two such units. Refuse any other size before the worker can fill
 * packet. The player owns the open file through the last read.
 *
 * @param args Bytes copied by the kernel for this startup.
 * @param argp Borrowed AtracLink with the player's reply address.
 * @return Zero to remain loaded or one without publishing any addresses.
 */
int module_start(SceSize args, void *argp) {
    AtracLink *link = argp;
    /* A stale player or an ATRAC3 request cannot safely use these rows. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION ||
        !link->decoder || link->pairs != PAIRS ||
        (link->bytes != UNIT && link->bytes != 2 * UNIT)) return 1;
    channels = link->bytes / UNIT;
    prepare();
    *link->decoder = (AtracDecoder){packet, at1_decode};
    /* Both borrowed addresses remain valid until the worker stops us. */
    return 0;
}

/**
 * @brief Let the loader reclaim the decoder's code and sound rows.
 *
 * The player drains its channel first. All history belongs to this
 * module. There is no heap allocation or firmware reservation to return.
 *
 * @param args Unused size of the stop message.
 * @param argp No message is needed after the last speaker submission.
 * @return Zero so the system may unload the module.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No audio worker can still be writing into the module. */
    return 0;
}
#endif
