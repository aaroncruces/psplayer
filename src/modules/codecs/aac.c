/**
 * @file aac.c
 * @brief Ask the PSP Media Engine to turn one AAC packet into speaker samples.
 *
 * Selecting an AAC song starts this user module. The audio worker strips M4A or ADTS framing and writes
 * one compressed packet into the input row, then calls the function we
 * give it. For HE, this module supplies a seven-byte header identifying
 * the half-rate core and its channel count. The PSP reconstructs
 * treble for both mono and stereo HE v1. The player routes HE v2
 * to he2.prx because this firmware only recovers its mono core. Each decoded block goes straight into
 * one of this module's two rows, which disappear on unload.
 * No second copy of the output or separate decoder thread is necessary.
 * Each ER LC or Scalable build also owns a second compressed row.
 * It moves header bits before asking Sony to decode an ordinary LC
 * packet. Unloading er_lc.prx or scalable.prx frees the row and all its tables.
 *
 * The caller loads Sony's audio library before us. Once the last speaker
 * block drains, stopping this module returns its decoder memory. Only then
 * can the player unload that library and switch formats safely.
 */
#include "audio/codec.h"
#include "audio/audio_format.h"
#include <pspkernel.h>
#include <pspaudiocodec.h>

/* Ordinary application privileges suffice for the SDK audio interface. */
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
#include "scalable.h"
#ifdef YAPMP_ER_LC
PSP_MODULE_INFO("YAPMP_ER_LC", PSP_MODULE_USER, 1, 0);
#else
PSP_MODULE_INFO("YAPMP_Scalable", PSP_MODULE_USER, 1, 0);
#endif
/* Each adapter borrows a second compressed row. The worker
 * fills this one. Sony reads the aligned input row after conversion. */
static unsigned char base_packet[AAC_PACKET_BYTES];
/* The profile fixes where the tool flags or section widths live for
 * every packet of this song. A module unload ends that choice. */
static AudioFormat base_profile;
static unsigned int base_channels; /* One or two, fixed until unload. */
#else
PSP_MODULE_INFO("PSPlayerAAC", PSP_MODULE_USER, 1, 0);
#endif

/* Keep the firmware windows aligned to 64-byte cache lines. A raw LC
 * packet starts at zero. For HE the worker writes after seven reserved
 * bytes. Round 1,543 bytes up to the next whole cache line (1,600).
 *
 * input LC [0,1536)    or HE [0,7) header | [7,1543) payload | zeros
 *       -> context[6] -> Media Engine -> context[8] -> banks[0] or [1]
 * each row [0,4096) LC   | [4096,8192) additional HE samples
 *
 * Keep both rows large even for LC. A mislabeled packet can produce a
 * larger block before we see the output size. No other codec pays for
 * these 16 KiB once the song closes and this module unloads. */
enum { ADTS_BYTES = 7 };
static unsigned long context[65] __attribute__((aligned(64)));
static unsigned char input[AAC_PACKET_BYTES + 64] __attribute__((aligned(64)));
static int16_t banks[2][AAC_HE_PAIRS * 2] __attribute__((aligned(64)));
static unsigned int pairs; /* Fixed at startup, 1,024 for LC or 2,048 for HE. */

/**
 * @brief Decode one prepared packet into the free speaker bank.
 *
 * The two modules have different global pointer registers. Save the
 * caller's value and restore it even if the firmware rejects the packet.
 * A first call can succeed with zero output. The caller then feeds a new
 * packet into the same bank until the decoder has warmed up.
 *
 * @param output Free row of 4,096 signed shorts, lent to the worker.
 * @param bytes Compressed byte count validated by the packet reader.
 * @return 1,024 LC or 2,048 HE pairs, zero during warm-up or -1 on error.
 */
static int aac_decode(int16_t *output, unsigned int bytes) {
    void *previous; /* Saved player global pointer, valid for this call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
#ifdef YAPMP_ER_LC
    bytes = er_lc_packet(base_packet, bytes, base_channels, base_profile, input);
#else
    /* Type 20 puts two flags beside each ear's gain. Type 6 groups
     * all the flags before the left ear. Both yield the same LC layout. */
    bytes = scalable_packet(base_packet, bytes, base_channels,
                            base_profile == AUDIO_AAC_ER_SCL, input);
#endif
    /* A bad boundary or unsupported tool must never replay stale data.
     * Restore the worker's global pointer before returning the error. */
    if (!bytes) {
        __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
        return -1;
    }
#endif
    /* The table gives the raw length. For HE, include the header
     * itself in the 13-bit ADTS length. The longest total is 1,543,
     * so the top two bits in byte 3 always stay zero. For example,
     * 300 + 7 = 307 stores 38 in byte 4 and 3 in the top of byte 5. */
    if (pairs == AAC_HE_PAIRS) {
        bytes += ADTS_BYTES;
        input[4] = bytes >> 3;
        input[5] = ((bytes & 7) << 5) | 31; /* Start of the all-ones fullness field. */
    }
    context[6] = (unsigned long)input;
    context[7] = bytes;
    context[8] = (unsigned long)output;
    context[9] = pairs * 4; /* Available bytes in, actual bytes out. */
    int result = -1;
    /* The console counts bytes. PPSSPP 1.20.4 counts stereo pairs.
     * A 4 KiB core-only result cannot qualify as full HE output. */
    if (sceAudiocodecDecode(context, PSP_CODEC_AAC) >= 0) {
        /* An empty output keeps the same bank available for another try. */
        if (!context[9]) result = 0;
        /* Both units must describe exactly one packet at the expected rate. */
        else if (context[9] == pairs * 4 || context[9] == pairs) result = pairs;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A negative result keeps the failed song selected for inspection. */
    return result;
}

/**
 * @brief Reserve the firmware's AAC workspace for the selected song.
 *
 * A 48 kHz LC file supplies 48,000 in word 10. The same output rate
 * for HE starts at 24,000 and doubles inside the Media Engine. The
 * speaker still receives 48,000 pairs per second. Publish the borrowed
 * addresses only after the firmware accepts the setup.
 * For two HE v1 files at the same rate, the channel field can still
 * differ. Read it from the worker instead of guessing from the profile.
 *
 * @param args Number of bytes in the startup message.
 * @param argp Borrowed copy of AacLink, discarded on return.
 * @return Zero to stay loaded, one if the caller must abandon this open.
 */
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject an incompatible caller before following the result pointer. */
    if (!link || args != sizeof(*link) || link->version != AAC_LINK_VERSION || !link->decoder ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    unsigned int profile = link->profile;
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
#ifdef YAPMP_ER_LC
    /* Refuse any description that does not tell us the ER section width. */
    if (profile != AUDIO_AAC_ER_LC && profile != AUDIO_AAC_ER_VCB) return 1;
#else
    /* An ordinary LC packet would be corrupted by the extra step. */
    if (profile != AUDIO_AAC_SCL && profile != AUDIO_AAC_ER_SCL) return 1;
#endif
    base_profile = profile;
    base_channels = link->channels;
#else
    /* A stale or unknown profile must not select a firmware mode. */
    if (profile != AUDIO_AAC && profile != AUDIO_HE1 && profile != AUDIO_HE2) return 1;
#endif
    unsigned int channels = link->channels; /* One or two in the compressed core. */
    /* Reject a bad startup message before borrowing firmware memory.
     * The stereo information in v2 always accompanies a mono core. */
    if ((channels != 1 && channels != 2) || (profile == AUDIO_HE2 && channels != 1)) return 1;
    /* A repacked base layer uses the same full clock as AAC-LC. */
    int he = profile == AUDIO_HE1 || profile == AUDIO_HE2;
    pairs = he ? AAC_HE_PAIRS : CODEC_PAIRS;
    context[10] = he ? link->rate / 2 : link->rate;
    /* The two bytes at offsets 0x2c and 0x2d request a framed input
     * and a double-length output. Zero keeps LC on its raw path. */
    context[11] = he ? 0x0101 : 0;
    /* Both the PSP and PPSSPP accept HE in ADTS framing. Synthesize
     * the fixed fields once from the verified music description.
     *
     *   ff f1 | LC + rate | channels | length | fullness | one block
     *    0  1       2          3        4..5      5..6        6
     */
    if (he) {
        unsigned int index = link->rate == 44100 ? 7 : 6; /* 22,050 or 24,000 Hz. */
        input[0] = 0xff;
        input[1] = 0xf1; /* End of sync, MPEG-4, layer zero, no checksum. */
        input[2] = 0x40 | (index << 2); /* LC core with the chosen frequency index. */
        input[3] = channels << 6; /* 0x40 for mono or 0x80 for stereo. */
        input[6] = 0xfc; /* End of fullness and zero additional blocks. */
    }
    /* Query the workspace before requesting it. An unavailable decoder
     * leaves both the input row and function address unpublished. */
    if (sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC) < 0 ||
        sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC) < 0) return 1;
    /* Failure after reservation still owes the firmware its memory. */
    if (sceAudiocodecInit(context, PSP_CODEC_AAC) < 0) {
        sceAudiocodecReleaseEDRAM(context);
        return 1;
    }
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
    /* Preserve the original packet until both channel ends are known. */
    link->decoder->packet = base_packet;
#else
    link->decoder->packet = input + (he ? ADTS_BYTES : 0);
#endif
    link->decoder->banks = banks;
    link->decoder->decode = aac_decode;
    /* The module must remain resident while these addresses are in use. */
    return 0;
}

/**
 * @brief Give back the AAC workspace before another decoder needs it.
 *
 * Only successful starts receive a stop call. A failed release requests
 * another cleanup attempt with the context still alive.
 *
 * @param args Unused message length.
 * @param argp Unused stop message.
 * @return Zero to allow unloading, one when the reservation is still live.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* The player checks this result before discarding the module ID. */
    return sceAudiocodecReleaseEDRAM(context) < 0;
}
